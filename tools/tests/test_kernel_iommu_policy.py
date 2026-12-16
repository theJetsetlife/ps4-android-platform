"""Host smoke test of the candidate ACK IOMMU policy using mocked devices.

Set PS4_ACK_SOURCE to the pinned ACK patch-tree source to run. This executes
only the extracted policy functions, not a kernel or real PS4 hardware.
"""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / "patches/kernel/ack-6.18.21-ps4-iommu-force-isolation.patch"
SOURCE_PATH = Path("drivers/iommu/amd/iommu.c")
SOURCE_SHA256 = "d517c40c6069270a28ba622421f0b1249bb2a4fc552c57c9c87d17ec7688233d"


def extract_function(source: str, name: str) -> str:
    signature = source.index(name + "(")
    start = source.rfind("\nstatic ", 0, signature) + 1
    if not start:
        raise ValueError(f"missing static function: {name}")
    opening = source.index("{", signature)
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
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#define PCI_VENDOR_ID_SONY 0x104d
#define PCI_DEVICE_ID_SONY_BAIKAL_ACPI 0x1000
#define PCI_DEVICE_ID_SONY_BAIKAL_XHCI 0x1010
#define IOMMU_DOMAIN_DMA 1
#define IOMMU_DOMAIN_IDENTITY 2
#define CC_ATTR_MEM_ENCRYPT 1
struct iommu_dev_data { bool pasid; };
struct pci_dev { int vendor, device; bool untrusted; };
struct device { bool pci; struct pci_dev pci_dev; struct iommu_dev_data *data; };
static bool amd_iommu_force_isolation, amd_iommu_snp_en, baikal, ps4, encrypted;
static int ps4sb_status(void) { return ps4 ? 0 : -1; }
static bool ps4_is_baikal(void) { return baikal; }
static bool dev_is_pci(struct device *d) { return d->pci; }
static struct pci_dev *to_pci_dev(struct device *d) { return &d->pci_dev; }
static struct iommu_dev_data *dev_iommu_priv_get(struct device *d) { return d->data; }
static bool pdev_pasid_supported(struct iommu_dev_data *d) { return d->pasid; }
static bool cc_platform_has(int flag) { (void)flag; return encrypted; }
'''

CASES = r'''
int main(void) {
    struct iommu_dev_data data = {false};
    struct device d = {true, {PCI_VENDOR_ID_SONY, PCI_DEVICE_ID_SONY_BAIKAL_ACPI, false}, &data};
    ps4 = true; baikal = false;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    amd_iommu_force_isolation = true;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    d.pci = false;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    d.pci = true;
    baikal = true; amd_iommu_force_isolation = false;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    amd_iommu_force_isolation = true;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    data.pasid = true;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    data.pasid = false; d.pci_dev.untrusted = true;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    amd_iommu_force_isolation = false;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_DMA);
    d.pci_dev.untrusted = false; ps4 = false; baikal = false; data.pasid = true;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    amd_iommu_force_isolation = true;
    assert(amd_iommu_def_domain_type(&d) == IOMMU_DOMAIN_IDENTITY);
    d.data = NULL;
    assert(amd_iommu_def_domain_type(&d) == 0);
    puts("mocked IOMMU policy checks passed");
}
'''


class KernelIommuPolicyTest(unittest.TestCase):
    def test_candidate_patch_with_mocked_devices(self):
        configured = os.environ.get("PS4_ACK_SOURCE")
        if not configured:
            self.skipTest("set PS4_ACK_SOURCE to the pinned ACK patch-tree source")
        source = Path(configured) / SOURCE_PATH
        self.assertTrue(source.is_file(), f"missing source: {source}")
        self.assertEqual(hashlib.sha256(source.read_bytes()).hexdigest(), SOURCE_SHA256,
                         "IOMMU source differs from the pinned candidate tree")
        self.assertIsNotNone(shutil.which("cc"), "host C compiler is required")
        with tempfile.TemporaryDirectory(prefix="ps4-iommu-test-") as temp:
            root = Path(temp)
            local = root / SOURCE_PATH
            local.parent.mkdir(parents=True)
            shutil.copyfile(source, local)
            subprocess.run(["git", "apply", "--check", "--whitespace=error", str(PATCH)],
                           cwd=root, check=True)
            subprocess.run(["git", "apply", str(PATCH)], cwd=root, check=True)
            source_text = local.read_text()
            self.assertIn("(iommu_default_passthrough() || !amd_iommu_force_isolation) &&",
                          source_text)
            program = (MOCKS + extract_function(source_text, "amd_iommu_ps4_baikal_sony_device") +
                       "\n" + extract_function(source_text, "amd_iommu_def_domain_type") + "\n" + CASES)
            cfile = root / "policy.c"
            binary = root / "policy-test"
            cfile.write_text(program)
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(cfile),
                            "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
