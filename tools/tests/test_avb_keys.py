import struct
import tempfile
import unittest
from pathlib import Path

from tools.release import check_avb_keys as avb

RELEASE = (avb.KEYS / "ps4-release_rsa4096.avbpubkey").read_bytes()
TEST = (avb.KEYS / f"{avb.TEST_KEY}.avbpubkey").read_bytes()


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

    def test_bridge(self):
        both = b"x" + RELEASE + TEST
        self.assertEqual(self.run_check(TEST, [TEST, both]), avb.TEST_KEY)
        self.assertEqual(self.run_check(RELEASE, [both]), "ps4-release_rsa4096")

    def test_loader_without_the_key(self):
        with self.assertRaisesRegex(ValueError, "does not accept"):
            self.run_check(RELEASE, [RELEASE, TEST])

    def test_release_refuses_the_test_key(self):
        self.run_check(RELEASE, [RELEASE], release=True)
        with self.assertRaisesRegex(ValueError, "public test key"):
            self.run_check(TEST, [], release=True)
        with self.assertRaisesRegex(ValueError, "still accepts"):
            self.run_check(RELEASE, [RELEASE + TEST], release=True)

    def test_unknown_or_unsigned(self):
        with self.assertRaisesRegex(ValueError, "unknown key"):
            self.run_check(b"k" * 1032, [])
        with self.assertRaisesRegex(ValueError, "not signed"):
            self.run_check(b"", [])


if __name__ == "__main__":
    unittest.main()
