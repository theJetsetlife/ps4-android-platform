import struct
import tempfile
import unittest
from pathlib import Path

from tools.release import check_avb_keys as avb

STABLE, BETA, TEST = ((avb.KEYS / f"{name}_rsa4096.avbpubkey").read_bytes()
                      for name in ("ps4-stable", "ps4-beta", "aosp-testkey"))


def vbmeta(key):
    header = bytearray(256)
    header[:4] = b"AVB0"
    struct.pack_into(">QQ", header, 12, 576, len(key))
    struct.pack_into(">QQ", header, 64, 0, len(key))
    return bytes(header) + bytes(576) + key


class AvbKeys(unittest.TestCase):
    def run_check(self, key, loaders, **kwargs):
        with tempfile.TemporaryDirectory() as tmp:
            image = Path(tmp) / "vbmeta.img"
            image.write_bytes(vbmeta(key))
            paths = []
            for i, data in enumerate(loaders):
                paths.append(Path(tmp) / f"loader{i}")
                paths[-1].write_bytes(data)
            return avb.check(image, paths, **kwargs)

    def test_known_keys(self):
        every = b"x" + STABLE + BETA + TEST
        self.assertEqual(self.run_check(TEST, [TEST, every]), "aosp-testkey_rsa4096")
        self.assertEqual(self.run_check(STABLE, [every], channel="stable"), "ps4-stable_rsa4096")

    def test_loader_without_the_key(self):
        with self.assertRaisesRegex(ValueError, "does not accept"):
            self.run_check(STABLE, [STABLE, TEST])

    def test_channel(self):
        for key in (BETA, TEST):
            with self.assertRaisesRegex(ValueError, "not by the stable key"):
                self.run_check(key, [], channel="stable")

    def test_unknown_or_unsigned(self):
        with self.assertRaisesRegex(ValueError, "unknown key"):
            self.run_check(b"k" * 1032, [])
        with self.assertRaisesRegex(ValueError, "not signed"):
            self.run_check(b"", [])


if __name__ == "__main__":
    unittest.main()
