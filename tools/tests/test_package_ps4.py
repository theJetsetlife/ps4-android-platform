"""Boot media checks independent of AOSP and physical block devices."""

from pathlib import Path
import shutil
import struct
from tempfile import TemporaryDirectory
import unittest

from tools import package_ps4 as pack


class BootMediaTest(unittest.TestCase):
    def setUp(self):
        d = TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.root = Path(d.name)

    def test_rejects_bad_sizes_before_writing(self):
        for size in (pack.IMAGE_BYTES, 250059350017):
            path = self.root / "disk"
            with self.assertRaisesRegex(ValueError, "capacity"):
                pack.table(path, disk_bytes=size, userdata=pack.DATA_TARGET)
            self.assertFalse(path.exists())

    @unittest.skipUnless(shutil.which("sfdisk") and shutil.which("sgdisk"), "GPT tools required")
    def test_layout(self):
        compact = self.root / "compact"
        small = pack.table(compact)
        self.assertLessEqual(compact.stat().st_size, 20_000_000_000)
        self.assertEqual(small[0]["size"] * 512, pack.DATA_SEED)
        full = pack.table(self.root / "target", disk_bytes=250059350016, userdata=pack.DATA_TARGET)
        self.assertEqual(full[0]["size"] * 512, 32 * 1024**3)
        for n, (a, b) in enumerate(zip(small, full)):
            for item in (a, b):
                del item["node"]
                if n == 0:
                    del item["size"]
            self.assertEqual(a, b)
        with self.assertRaises(FileExistsError):
            pack.table(compact)

    @unittest.skipUnless(shutil.which("sfdisk") and shutil.which("sgdisk"), "GPT tools required")
    def test_custom_userdata(self):
        size = 250059350016
        maximum = pack.max_data_gib(size)
        self.assertEqual(maximum, 216)
        self.assertEqual(pack.max_data_gib(20 * 1024 * pack.GIB), 16383)
        for gib in (2, 73, maximum):
            path = self.root / str(gib)
            layout = pack.table(path, disk_bytes=size, userdata=gib * pack.GIB)
            self.assertEqual(layout[0]["size"] * pack.SECTOR, gib * pack.GIB)
            self.assertEqual(path.stat().st_size, size)
        for bad in (0, pack.GIB, 3 * pack.GIB + 512, (maximum + 1) * pack.GIB):
            path = self.root / "invalid"
            with self.assertRaisesRegex(ValueError, "capacity"):
                pack.table(path, disk_bytes=size, userdata=bad)
            self.assertFalse(path.exists())

    def test_loader_arguments(self):
        import hashlib
        from unittest.mock import patch
        boot = self.root / "boot.img"
        vbmeta = self.root / "vbmeta.img"
        header = bytearray(1584)
        header[:8] = b"ANDROID!"
        struct.pack_into("<I", header, 40, 4)
        args = (f"androidboot.boot_part_uuid={pack.BOOT_UUID} androidboot.slot_suffix=_a "
                "androidboot.hardware=android-desktop androidboot.veritymode=enforcing "
                "androidboot.selinux=enforcing").encode()
        vb = bytearray(65536)
        vb[:4] = b"AVB0"
        struct.pack_into(">QQ", vb, 12, 256, 2816)
        vbmeta.write_bytes(vb)
        expected = hashlib.sha256(vb[:3328]).hexdigest()
        for extra in (b"", b" netconsole=test", b" androidboot.selinux=permissive",
                      b" androidboot.vbmeta.digest=stale", b" init=unexpected",
                      b" ip=192.0.2.21::192.0.2.1:255.255.255.0:ps4:eth0:off"):
            boot.write_bytes(header[:44] + (args + extra).ljust(1540, b"\0"))
            with patch.object(pack, "capture", return_value=expected.encode()):
                if extra:
                    with self.assertRaises(ValueError):
                        pack.loader_args(boot, vbmeta, "avbtool")
                else:
                    result = pack.loader_args(boot, vbmeta, "avbtool")
                    self.assertIn("androidboot.vbmeta.size=3328", result)
                    self.assertIn(f"androidboot.vbmeta.digest={expected}", result)
                    self.assertNotIn("netconsole=", result)
        boot.write_bytes(header[:44] + args.ljust(1540, b"\0"))
        with patch.object(pack, "capture", return_value=b"stale"):
            with self.assertRaisesRegex(ValueError, "digest"):
                pack.loader_args(boot, vbmeta, "avbtool")


class StaticIpArgumentTest(unittest.TestCase):
    """The diagnostic volume's kernel ip= argument."""

    GOOD = "192.0.2.21::192.0.2.1:255.255.255.0:ps4:eth0:off"

    def test_accepts_a_static_configuration(self):
        self.assertTrue(pack.STATIC_IP_RE.fullmatch(self.GOOD))
        self.assertTrue(
            pack.STATIC_IP_RE.fullmatch(
                "192.0.2.21::192.0.2.1:255.255.255.0:ps4:eth0:none"
            )
        )

    def test_rejects_autoconf_that_waits_for_a_reply(self):
        # dhcp, bootp, rarp and on all make the kernel block at boot waiting
        # for a server, which would cost a boot rather than buy a shell.
        for autoconf in ("dhcp", "bootp", "rarp", "on", "any"):
            value = self.GOOD.rsplit(":", 1)[0] + ":" + autoconf
            with self.subTest(autoconf=autoconf):
                self.assertIsNone(pack.STATIC_IP_RE.fullmatch(value))

    def test_rejects_a_wrong_interface_or_junk(self):
        for value in (
            "192.0.2.21::192.0.2.1:255.255.255.0:ps4:wlan0:off",
            "192.0.2.21:192.0.2.1:255.255.255.0:ps4:eth0:off",  # server field used
            "not-an-address",
            "",
            "192.0.2.21::192.0.2.1:255.255.255.0:ps4:eth0:off extra=1",
        ):
            with self.subTest(value=value):
                self.assertIsNone(pack.STATIC_IP_RE.fullmatch(value))
