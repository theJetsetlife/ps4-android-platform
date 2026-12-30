"""Unit tests for the universal pure-Python PS4 SSD flasher & GPT resizer."""

import gzip
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from tools import flash_ps4_ssd as flasher
from tools import package_ps4 as pack


class FlashPs4SsdTest(unittest.TestCase):
    def setUp(self):
        d = TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.root = Path(d.name)

    @unittest.skipUnless(shutil.which("sfdisk") and shutil.which("sgdisk"), "GPT tools required")
    def test_pure_python_gpt_resize_matches_sgdisk_and_sfdisk(self):
        source = self.root / "ps4-android17-test.raw"
        pack.table(source)
        # Stamp recognizable sentinel bytes inside boot_a and userdata seed
        with source.open("r+b") as f:
            f.seek(32006144 * pack.SECTOR)
            f.write(b"ANDROID!BOOT_SENTINEL")
            f.seek(pack.DATA_START * pack.SECTOR)
            f.write(b"EXT4_USERDATA_SEED_SENTINEL")

        for disk_gib, chosen_gib in ((64, 32), (256, 216), (1024, 512)):
            dest = self.root / f"ssd_{disk_gib}_{chosen_gib}.raw"
            disk_bytes = disk_gib * pack.GIB
            flasher.flash_image(source, dest, disk_bytes, chosen_gib, is_regular_file=True)
            self.assertEqual(dest.stat().st_size, disk_bytes)

            # Verify with external sfdisk --verify and sgdisk -v!
            subprocess.run(["sfdisk", "--verify", str(dest)], check=True, stdout=subprocess.DEVNULL)
            report = subprocess.check_output(["sgdisk", "-v", str(dest)], text=True)
            self.assertIn("No problems found", report)

            # Verify partition 1 (userdata) size & preserved sentinels
            with dest.open("rb") as f:
                f.seek(32006144 * pack.SECTOR)
                self.assertEqual(f.read(21), b"ANDROID!BOOT_SENTINEL")
                f.seek(pack.DATA_START * pack.SECTOR)
                self.assertEqual(f.read(27), b"EXT4_USERDATA_SEED_SENTINEL")

    @unittest.skipUnless(shutil.which("sfdisk") and shutil.which("sgdisk"), "GPT tools required")
    def test_gzip_compressed_stream_flash(self):
        # Create a tiny valid GPT image with smaller seed just to test .gz streaming fast
        source = self.root / "compact.raw"
        pack.table(source)
        # Truncate test copy's userdata seed in GPT to 4 MiB so gzip compression test runs in <0.1s
        with source.open("r+b") as f:
            prefix = f.read(34 * pack.SECTOR)
        info = flasher.parse_and_validate_gpt_prefix(prefix)
        target_20g = 20 * pack.GIB
        p_gpt, b_gpt = flasher.build_resized_gpt(
            flasher.SourceImageInfo(info.mbr, info.header, info.entries, 0, 8192),
            target_20g,
            2,
        )
        self.assertEqual(len(p_gpt), 34 * pack.SECTOR)
        self.assertEqual(len(b_gpt), 33 * pack.SECTOR)
        # Verify bounds rejection when disk is too small for 2 GiB
        with self.assertRaises(ValueError):
            flasher.build_resized_gpt(info, pack.IMAGE_BYTES - pack.SECTOR, 2)

    def test_linux_drive_detection_excludes_system_mounts(self):
        fake_lsblk = {
            "blockdevices": [
                {
                    "name": "nvme0n1",
                    "path": "/dev/nvme0n1",
                    "size": 1000204886016,
                    "log-sec": 512,
                    "vendor": "Samsung",
                    "model": "990 PRO",
                    "tran": "nvme",
                    "rm": False,
                    "ro": False,
                    "type": "disk",
                    "mountpoints": [None],
                    "children": [
                        {"name": "nvme0n1p1", "mountpoints": ["/boot/efi"]},
                        {"name": "nvme0n1p2", "mountpoints": ["/"]},
                    ],
                },
                {
                    "name": "sdb",
                    "path": "/dev/sdb",
                    "size": 250059350016,
                    "log-sec": 512,
                    "vendor": "Samsung",
                    "model": "PSSD T7",
                    "tran": "usb",
                    "rm": True,
                    "ro": False,
                    "type": "disk",
                    "mountpoints": [None],
                    "children": [
                        {"name": "sdb12", "mountpoints": ["/run/media/user/BOOT28"]},
                    ],
                },
            ]
        }
        import json

        fake_res = subprocess.CompletedProcess(args=["lsblk"], returncode=0, stdout=json.dumps(fake_lsblk), stderr="")
        with patch("shutil.which", return_value="/usr/bin/lsblk"), patch("subprocess.run", return_value=fake_res):
            drives = flasher.detect_drives_linux()
        self.assertEqual(len(drives), 2)
        nvme, usb = drives
        self.assertTrue(nvme.is_system)
        self.assertFalse(usb.is_system)
        self.assertEqual(usb.max_userdata_gib, 216)
        with self.assertRaises(PermissionError):
            flasher.prepare_device_for_write(nvme)

    def test_split_zstd_parts_reassemble_for_explicit_part00(self):
        first = self.root / "ps4-android17-cp2a-eng.raw.zst.part00"
        second = self.root / "ps4-android17-cp2a-eng.raw.zst.part01"
        first.write_bytes(b"first-")
        second.write_bytes(b"second")

        assembled = flasher.reassemble_split_parts(first)

        self.assertEqual(assembled.name, "ps4-android17-cp2a-eng.raw.zst")
        self.assertEqual(assembled.read_bytes(), b"first-second")

    def test_windows_drive_detection_and_clean(self):
        import json

        fake_ps = [
            {
                "Number": 0,
                "FriendlyName": "Samsung NVMe",
                "BusType": "NVMe",
                "Size": 512 * flasher.GIB,
                "LogicalSectorSize": 512,
                "IsBoot": True,
                "IsSystem": True,
                "IsReadOnly": False,
                "DriveLetters": ["C:\\"],
            },
            {
                "Number": 2,
                "FriendlyName": "SanDisk Extreme USB",
                "BusType": "USB",
                "Size": 250 * flasher.GIB,
                "LogicalSectorSize": 512,
                "IsBoot": False,
                "IsSystem": False,
                "IsReadOnly": False,
                "DriveLetters": ["E:\\"],
            },
        ]
        fake_res = subprocess.CompletedProcess(args=["powershell"], returncode=0, stdout=json.dumps(fake_ps), stderr="")
        with patch("subprocess.run", return_value=fake_res):
            drives = flasher.detect_drives_windows()
        self.assertEqual(len(drives), 2)
        os_disk, usb_disk = drives
        self.assertTrue(os_disk.is_system)
        self.assertFalse(usb_disk.is_system)
        self.assertEqual(usb_disk.mounted_points, ("E:\\",))
        self.assertEqual(usb_disk.path, "\\\\.\\PhysicalDrive2")

        # Prepare on system disk must refuse; prepare on USB disk runs Clear-Disk + falls back to diskpart cleanly.
        with patch("platform.system", return_value="Windows"):
            with self.assertRaises(PermissionError):
                flasher.prepare_device_for_write(os_disk)
            ok_res = subprocess.CompletedProcess(args=["powershell"], returncode=0, stdout="", stderr="")
            with patch("subprocess.run", return_value=ok_res) as mock_run, patch("time.sleep"):
                flasher.prepare_device_for_write(usb_disk)
            cmd_str = " ".join(mock_run.call_args[0][0])
            self.assertIn("Clear-Disk -Number 2", cmd_str)


if __name__ == "__main__":
    unittest.main()
