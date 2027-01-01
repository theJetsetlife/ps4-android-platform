"""Host tests of the PS4 release guard. All images and loader data are synthetic."""

from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile

RELEASE = Path(__file__).resolve().parents[1] / "release"
sys.path.insert(0, str(RELEASE))
from check_loader_compat import check_loader  # noqa: E402

LOADER = b"\x7fELFbt_bonds.bin\0"
DRIVER = b"/bt_bonds.bin\0ps4-bluetooth\0"


def make_boot(tags):
    vmlinux = b"\x7fELF" + tags
    frame = subprocess.check_output(["zstd", "-qc"], input=vmlinux)
    frame += struct.pack("<I", len(vmlinux))
    setup = bytearray(1024)
    setup[0x1f1] = 1
    setup[0x202:0x206] = b"HdrS"
    struct.pack_into("<II", setup, 0x248, 16, len(frame))
    kernel = setup + bytes(16) + frame
    header = bytearray(4096)
    header[:8] = b"ANDROID!"
    struct.pack_into("<I", header, 8, len(kernel))
    struct.pack_into("<I", header, 40, 4)
    return header + kernel


class LoaderCompatibilityTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.boot = self.root / "boot.img"

    def test_old_loader_and_invalid_inputs(self):
        check_loader(b"\x7fELFlegacy", [])
        with self.assertRaisesRegex(ValueError, "not an ELF"):
            check_loader(b"other", [])
        with self.assertRaisesRegex(ValueError, "missing boot"):
            check_loader(LOADER, [])
        self.boot.write_bytes(b"ANDROID!" + DRIVER)
        with self.assertRaisesRegex(ValueError, "v4"):
            check_loader(LOADER, [self.boot])

    @unittest.skipUnless(shutil.which("zstd"), "zstd needed to build kernel fixtures")
    def test_each_slot_and_only_the_embedded_kernel_count(self):
        self.boot.write_bytes(make_boot(DRIVER))
        check_loader(LOADER, [self.boot])
        old = self.root / "old.img"
        for tags in [b"", b"/bt_bonds.bin\0", b"ps4-bluetooth\0"]:
            with self.subTest(tags=tags):
                old.write_bytes(make_boot(tags) + DRIVER)
                with self.assertRaisesRegex(ValueError, "old.img.*ps4-bt-bonds"):
                    check_loader(LOADER, [self.boot, old])

    @unittest.skipUnless(shutil.which("zstd"), "zstd needed to build kernel fixtures")
    def test_mismatched_or_truncated_kernel(self):
        tf = self.root / "target.zip"
        boot = make_boot(DRIVER)
        with ZipFile(tf, "w") as z:
            z.writestr("IMAGES/boot.img", boot)
            z.writestr("BOOT/kernel", b"wrong")
        with self.assertRaisesRegex(ValueError, "differs"):
            check_loader(LOADER, [tf], target_files=True)
        self.boot.write_bytes(boot[:-1])
        with self.assertRaisesRegex(ValueError, "truncated"):
            check_loader(LOADER, [self.boot])

    @unittest.skipUnless(shutil.which("zstd"), "zstd needed to build kernel fixtures")
    def test_target_and_previous_build_must_both_pass(self):
        target = self.root / "target.zip"
        previous = self.root / "previous.zip"
        for path, tags in [(target, DRIVER), (previous, b"")]:
            boot = make_boot(tags)
            with ZipFile(path, "w") as z:
                z.writestr("IMAGES/boot.img", boot)
                z.writestr("BOOT/kernel", boot[4096:])
        check_loader(LOADER, [target], target_files=True)
        with self.assertRaisesRegex(ValueError, "previous.zip.*ps4-bt-bonds"):
            check_loader(LOADER, [target, previous], target_files=True)

    def test_manifest_only_checks_before_copying_or_signing(self):
        tf = self.root / "target.zip"
        with ZipFile(tf, "w") as z:
            z.writestr("BOOT/kernel", DRIVER)
        elf = self.root / "loader.elf"
        elf.write_bytes(LOADER)
        out = self.root / "out"
        result = subprocess.run([
            sys.executable, "-B", str(RELEASE / "build_release_ota.py"),
            "--aosp-host-bin", str(self.root), "--target-files", str(tf),
            "--out-dir", str(out), "--channel", "dev", "--sequence", "1",
            "--release-version", "test", "--mirror", "https://example.invalid",
            "--manifest-only", "--loader-elf", str(elf),
        ], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("IMAGES/boot.img", result.stderr)
        self.assertFalse((out / elf.name).exists())
        self.assertFalse((out / "manifest-dev.json").exists())


if __name__ == "__main__":
    unittest.main()
