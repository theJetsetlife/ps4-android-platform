"""Host smoke test of the ACK IOMMU policy patches using mocked devices.

Set PS4_ACK_SOURCE to the pinned, unpatched ACK patch-tree source to run (the
files are hash-checked); set PS4_ACK_SOURCE_REQUIRED=1 to fail instead of
skipping when it is absent. This executes only extracted functions
(amd_iommu_detect, init_iommu_one_late and amd_iommu_def_domain_type), not a
kernel, the IOMMU core or real PS4 hardware.

The model gates the domain policy on detection: on a real kernel
amd_iommu_def_domain_type() is unreachable unless amd_iommu_detect() set
amd_iommu_detected and installed amd_iommu_init. The pinned tree bypasses
detection on Baikal, so the built force-isolation patch alone provides no
Baikal isolation; the Baikal detection candidate patch is required. Both
results are asserted below.
"""
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / "patches/kernel/ack-6.18.21-ps4-iommu-force-isolation.patch"
BAIKAL_CANDIDATE = ROOT / "patches/kernel/ack-6.18.21-ps4-baikal-iommu-detect-candidate.patch"
SOURCES = {
    Path("drivers/iommu/amd/iommu.c"):
        "d517c40c6069270a28ba622421f0b1249bb2a4fc552c57c9c87d17ec7688233d",
    Path("drivers/iommu/amd/init.c"):
        "ccc8747c01b0a7b30172f5d9bf2b07aa6338c9a0f5d341ae0d6ef8bcf6b3ec18",
}


def extract_function(source: str, name: str) -> str:
    """Return the top-level definition of NAME (not a call or prototype)."""
    match = re.search(r"^[A-Za-z_][\w \t\*]*\b" + re.escape(name) + r"\([^;{]*\)\s*\n\{",
                      source, re.MULTILINE)
    if not match:
        raise ValueError(f"missing function definition: {name}")
    start = match.start()
    opening = match.end() - 1
    depth = 0
    for pos in range(opening, len(source)):
        if source[pos] == "{":
            depth += 1
        elif source[pos] == "}":
            depth -= 1
            if depth == 0:
                return source[start : pos + 1]
    raise ValueError(f"unterminated function: {name}")


MOCKS = r'''
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#define __init
#define pr_info(...) ((void)0)
#define pr_warn(...) ((void)0)
#define pr_err(...) (pr_err_calls++)
#define PCI_VENDOR_ID_SONY 0x104d
#define PCI_DEVICE_ID_SONY_BAIKAL_ACPI 0x1000
#define PCI_DEVICE_ID_SONY_BAIKAL_XHCI 0x1010
#define IOMMU_DOMAIN_DMA 1
#define IOMMU_DOMAIN_IDENTITY 2
#define NO_IOMMU_TRANSLATION (-1)
#define CC_ATTR_MEM_ENCRYPT 1
#define CC_ATTR_HOST_SEV_SNP 2
#define IOMMU_IVRS_DETECTED 1
struct iommu_dev_data { bool pasid; };
struct pci_dev { int vendor, device; bool untrusted; };
struct device { bool pci; struct pci_dev pci_dev; struct iommu_dev_data *data; };
struct amd_iommu_pci_seg { void *rlookup_table[1]; };
struct amd_iommu { int index; int devid; bool pre; bool disabled; bool int_enabled;
                   struct amd_iommu_pci_seg *pci_seg; };
static struct { struct { int (*iommu_init)(void); } iommu; } x86_init;
static bool amd_iommu_force_isolation, amd_iommu_snp_en, baikal, ps4, encrypted;
static bool amd_iommu_detected, amd_iommu_pre_enabled, amd_iommu_irq_remap;
static bool no_iommu, gart_iommu_aperture;
static int iommu_detected, ivrs_result, pr_err_calls;
static int ps4sb_status(void) { return ps4 ? 0 : -19; }
static bool ps4_is_baikal(void) { return baikal; }
static bool dev_is_pci(struct device *d) { return d->pci; }
static struct pci_dev *to_pci_dev(struct device *d) { return &d->pci_dev; }
static struct iommu_dev_data *dev_iommu_priv_get(struct device *d) { return d->data; }
static bool pdev_pasid_supported(struct iommu_dev_data *d) { return d->pasid; }
static bool cc_platform_has(int flag) { return flag == CC_ATTR_MEM_ENCRYPT && encrypted; }
static void cc_platform_clear(int flag) { (void)flag; }
static bool amd_iommu_sme_check(void) { return true; }
static int iommu_go_to_state(int state) { (void)state; return ivrs_result; }
static int amd_iommu_init(void) { return 0; }
static int alloc_iommu_buffers(struct amd_iommu *i) { (void)i; return 0; }
static void init_translation_status(struct amd_iommu *i) { (void)i; }
static bool translation_pre_enabled(struct amd_iommu *i) { return i->pre; }
static bool is_kdump_kernel(void) { return false; }
static void iommu_disable(struct amd_iommu *i) { i->disabled = true; }
static void clear_translation_pre_enabled(struct amd_iommu *i) { i->pre = false; }
static int amd_iommu_create_irq_domain(struct amd_iommu *i) { (void)i; return 0; }
'''

CASES = r'''
static int failures;
#define CHECK(name, cond) do { if (!(cond)) { printf("FAIL %s\n", name); failures++; } } while (0)

static void boot(bool is_ps4, bool is_baikal, bool isolate) {
    ps4 = is_ps4; baikal = is_baikal; amd_iommu_force_isolation = isolate;
    amd_iommu_detected = false; iommu_detected = 0; x86_init.iommu.iommu_init = NULL;
    no_iommu = false; gart_iommu_aperture = false; ivrs_result = 0; pr_err_calls = 0;
    amd_iommu_detect();
}

/* What the IOMMU core sees: no detection means no domain policy at all. */
static int effective_domain(struct device *d) {
    if (!amd_iommu_detected || x86_init.iommu.iommu_init != amd_iommu_init)
        return NO_IOMMU_TRANSLATION;
    return amd_iommu_def_domain_type(d);
}

static bool preserved_after_late_init(void) {
    struct amd_iommu_pci_seg seg = {{NULL}};
    struct amd_iommu iommu = {0, 0, true, false, false, &seg};
    amd_iommu_pre_enabled = true;
    init_iommu_one_late(&iommu);
    return !iommu.disabled && iommu.pre && amd_iommu_pre_enabled;
}

int main(void) {
    struct iommu_dev_data data = {false};
    struct device d = {true, {PCI_VENDOR_ID_SONY, PCI_DEVICE_ID_SONY_BAIKAL_ACPI, false}, &data};

    /* Function-level policy of amd_iommu_def_domain_type (built patch). */
    ps4 = true; baikal = false; amd_iommu_force_isolation = false;
    CHECK("aeolia-belize-legacy-identity", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    amd_iommu_force_isolation = true;
    CHECK("aeolia-belize-force-dma", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    d.pci = false;
    CHECK("aeolia-belize-nonpci-force-dma", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    d.pci = true;
    baikal = true; amd_iommu_force_isolation = false;
    CHECK("baikal-sony-legacy-identity", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    amd_iommu_force_isolation = true;
    CHECK("baikal-sony-force-dma", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    data.pasid = true;
    CHECK("baikal-pasid-force-dma", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    data.pasid = false; d.pci_dev.untrusted = true;
    CHECK("untrusted-dma", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    amd_iommu_force_isolation = false;
    CHECK("untrusted-dma-no-force", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    d.pci_dev.untrusted = false; ps4 = false; baikal = false; data.pasid = true;
    CHECK("non-ps4-pasid-identity", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    amd_iommu_force_isolation = true;
    CHECK("non-ps4-unchanged-by-force", amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    d.data = NULL;
    CHECK("no-dev-data", amd_iommu_def_domain_type(&d) == 0);
    d.data = &data; data.pasid = false;

    /* Detection-gated model, Aeolia/Belize (one kernel path): detected, policy reachable. */
    boot(true, false, true);
    CHECK("aeolia-belize-detected", amd_iommu_detected && iommu_detected);
    CHECK("aeolia-belize-effective-dma", effective_domain(&d) == IOMMU_DOMAIN_DMA);
    CHECK("aeolia-belize-takes-over-pre-enabled", !preserved_after_late_init());
    boot(true, false, false);
    CHECK("aeolia-belize-legacy-effective-identity", effective_domain(&d) == IOMMU_DOMAIN_IDENTITY);

    /* Baikal without force_isolation keeps the legacy bypass in both trees. */
    boot(true, true, false);
    CHECK("baikal-legacy-bypass", !amd_iommu_detected && effective_domain(&d) == NO_IOMMU_TRANSLATION);
    CHECK("baikal-legacy-no-error", pr_err_calls == 0);
    CHECK("baikal-legacy-preserves-pre-enabled", preserved_after_late_init());

    /* Baikal with force_isolation: requires the detection candidate. */
    boot(true, true, true);
    CHECK("baikal-force-detected", amd_iommu_detected && iommu_detected);
    CHECK("baikal-force-effective-dma", effective_domain(&d) == IOMMU_DOMAIN_DMA);
    CHECK("baikal-force-takes-over-pre-enabled", !preserved_after_late_init());

    /* Requested isolation that cannot be established must be reported. */
    boot(true, false, true);
    CHECK("aeolia-belize-detected-no-error", pr_err_calls == 0);
    ps4 = true; baikal = false; amd_iommu_force_isolation = true;
    amd_iommu_detected = false; ivrs_result = -19; pr_err_calls = 0;
    amd_iommu_detect();
    CHECK("isolation-unavailable-reported", !amd_iommu_detected && pr_err_calls == 1);
    ps4 = false; pr_err_calls = 0;
    amd_iommu_detect();
    CHECK("non-ps4-no-ps4-error", pr_err_calls == 0);

    if (!failures)
        puts("mocked IOMMU policy checks passed");
    return failures ? 1 : 0;
}
'''

# Checks that the built force-isolation patch alone is expected to fail.
CURRENT_PATCH_FAILURES = {
    "baikal-force-detected",
    "baikal-force-effective-dma",
    "baikal-force-takes-over-pre-enabled",
    "isolation-unavailable-reported",
}


class KernelIommuPolicyTest(unittest.TestCase):
    def source_root(self) -> Path:
        configured = os.environ.get("PS4_ACK_SOURCE")
        if not configured:
            if os.environ.get("PS4_ACK_SOURCE_REQUIRED") == "1":
                self.fail("PS4_ACK_SOURCE_REQUIRED=1 but PS4_ACK_SOURCE is unset")
            self.skipTest("set PS4_ACK_SOURCE to the pinned ACK patch-tree source")
        return Path(configured)

    def run_model(self, source_root: Path, patches: list[Path]) -> subprocess.CompletedProcess:
        self.assertIsNotNone(shutil.which("cc"), "host C compiler is required")
        with tempfile.TemporaryDirectory(prefix="ps4-iommu-test-") as temp:
            root = Path(temp)
            for relative, digest in SOURCES.items():
                source = source_root / relative
                self.assertTrue(source.is_file(), f"missing source: {source}")
                self.assertEqual(hashlib.sha256(source.read_bytes()).hexdigest(), digest,
                                 f"{relative} differs from the pinned unpatched tree")
                local = root / relative
                local.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, local)
            for patch in patches:
                subprocess.run(["git", "apply", "--check", "--whitespace=error", str(patch)],
                               cwd=root, check=True)
                subprocess.run(["git", "apply", str(patch)], cwd=root, check=True)
            iommu = (root / "drivers/iommu/amd/iommu.c").read_text()
            init = (root / "drivers/iommu/amd/init.c").read_text()
            self.assertIn("(iommu_default_passthrough() || !amd_iommu_force_isolation) &&",
                          iommu)
            program = (MOCKS +
                       extract_function(iommu, "amd_iommu_ps4_baikal_sony_device") + "\n" +
                       extract_function(iommu, "amd_iommu_def_domain_type") + "\n" +
                       extract_function(init, "init_iommu_one_late") + "\n" +
                       extract_function(init, "amd_iommu_detect") + "\n" + CASES)
            cfile = root / "policy.c"
            binary = root / "policy-test"
            cfile.write_text(program)
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-function", str(cfile), "-o", str(binary)], check=True)
            return subprocess.run([str(binary)], capture_output=True, text=True)

    def test_built_patch_alone_does_not_reach_baikal_isolation(self):
        result = self.run_model(self.source_root(), [PATCH])
        failed = set(re.findall(r"^FAIL (\S+)$", result.stdout, re.MULTILINE))
        self.assertEqual(1, result.returncode, result.stdout)
        self.assertEqual(CURRENT_PATCH_FAILURES, failed)

    def test_baikal_candidate_reaches_isolation_on_all_southbridges(self):
        result = self.run_model(self.source_root(), [PATCH, BAIKAL_CANDIDATE])
        self.assertEqual(0, result.returncode, result.stdout)
        self.assertIn("mocked IOMMU policy checks passed", result.stdout)


if __name__ == "__main__":
    unittest.main()
