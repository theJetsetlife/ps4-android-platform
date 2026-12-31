#!/usr/bin/env python3
"""ps4-bt-bonds: DualShock 4 pairings from the PS4 system software to Android."""
import hashlib
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[2] / "device/sony/ps4/bt-bonds"
CXX = shutil.which("clang++") or shutil.which("g++")
ADDRESS = "0a:1b:2c:3d:4e:5f"
KEY = bytes(range(1, 17))
OTHER_KEY = bytes(range(101, 117))


def record(address=ADDRESS, key=KEY, vendor=0x054C, product=0x09CC, kind=2, flags=0x2000):
    data = bytearray(1000)
    data[0:6] = bytes.fromhex(address.replace(":", ""))[::-1]
    data[0x10:0x20] = key
    struct.pack_into("<I", data, 0x24, flags)
    struct.pack_into("<HH", data, 0x28, vendor, product)
    data[0x2F] = kind
    return bytes(data)


def capture(*records, magic=b"BONDREC1"):
    data = magic + struct.pack("<6I", 1, 1150, 32, 1000, len(records), 0)
    for i in range(32):
        found = i < len(records)
        data += struct.pack("<II", 0x12010100 + i * 0x10000, 0 if found else 0x80020002)
        data += records[i] if found else bytes(1000)
    return data


def parse(text):
    """The rules of the Bluetooth stack's LegacyConfigFile::Read."""
    sections, current = {}, None
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            assert line.endswith("]")
            current = sections.setdefault(line[1:-1], {})
        else:
            key, value = line.split("=", 1)
            current[key.strip()] = value.strip()
    return sections


@unittest.skipUnless(CXX, "needs a C++ compiler")
class BtBondsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.TemporaryDirectory()
        cls.program = Path(cls.build.name) / "ps4-bt-bonds"
        subprocess.run([CXX, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-o", cls.program,
                        SOURCE / "ps4-bt-bonds.cpp", "-lcrypto"], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.build.cleanup()

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.dir = Path(self.temporary.name) / "bluedroid"
        self.dir.mkdir()
        self.config = self.dir / "bt_config.conf"

    def run_import(self, data, status=0):
        source = Path(self.temporary.name) / "bonds"
        source.write_bytes(data)
        result = subprocess.run([self.program, source, self.dir], capture_output=True, text=True)
        self.assertEqual(result.returncode, status, result.stderr)
        for secret in (KEY.hex(), KEY[::-1].hex(), ADDRESS):
            self.assertNotIn(secret, (result.stdout + result.stderr).lower())
        return parse(self.config.read_text()) if self.config.exists() else None

    def test_first_start(self):
        sections = self.run_import(capture(record()))
        self.assertEqual(list(sections), ["Adapter", ADDRESS])
        self.assertTrue(sections["Adapter"])  # an empty section does not exist for the stack
        device = sections[ADDRESS]
        self.assertEqual(next(iter(device)), "LinkKey")
        self.assertEqual(device["LinkKey"], KEY[::-1].hex())
        self.assertEqual(device["HidProductId"], str(0x09CC))
        self.assertEqual(len(bytes.fromhex(device["HidDescriptor"])), 364)
        self.assertEqual(self.config.stat().st_mode & 0o777, 0o660)

    def test_other_devices_stay(self):
        before = "[Info]\nTimeCreated = 2026-12-30 10:00:00\n\n[Adapter]\nName = PS4\n\n" \
                 "[11:22:33:44:55:66]\nName = Headset = 2\nLinkKey = 00ff\n"
        self.config.write_text(before)
        sections = self.run_import(capture(record()))
        old = parse(before)
        self.assertEqual({name: sections[name] for name in old}, old)
        self.assertIn(ADDRESS, sections)

    def test_known_controller_only_gets_the_new_key(self):
        self.config.write_text(f"[Adapter]\nName = PS4\n\n[{ADDRESS.upper()}]\nName = Mine\n"
                               "HidDescriptor = 0102\nHidAttrMask = 7\nLinkKey = 00\n")
        sections = self.run_import(capture(record()))
        device = sections[ADDRESS.upper()]
        self.assertNotIn(ADDRESS, sections)
        self.assertEqual((device["Name"], device["HidDescriptor"], device["HidAttrMask"]),
                         ("Mine", "0102", "7"))
        self.assertEqual(device["LinkKey"], KEY[::-1].hex())

    def test_newer_android_pairing_wins_until_orbis_pairs_again(self):
        self.run_import(capture(record()))
        android = self.config.read_text().replace(KEY[::-1].hex(), "ab" * 16)
        self.config.write_text(android)
        self.run_import(capture(record()))
        self.assertEqual(self.config.read_text(), android)
        sections = self.run_import(capture(record(key=OTHER_KEY)))
        self.assertEqual(sections[ADDRESS]["LinkKey"], OTHER_KEY[::-1].hex())

    def test_controller_removed_in_android_stays_removed(self):
        self.run_import(capture(record()))
        self.config.write_text("[Adapter]\nName = PS4\n")
        self.assertEqual(list(self.run_import(capture(record()))), ["Adapter"])

    def test_state_has_no_key(self):
        self.run_import(capture(record()))
        state = (self.dir / "ps4_orbis_bonds").read_text()
        self.assertEqual(state, f"{ADDRESS} {hashlib.sha256(KEY).hexdigest()}\n")

    def test_only_valid_dualshock_records(self):
        self.assertIsNone(self.run_import(capture(
            record(vendor=0x046D), record(product=0x0CE6), record(kind=1), record(flags=0),
            record(key=bytes(16)), record(address="00:00:00:00:00:00"))))

    def test_two_controllers(self):
        second = "0a:1b:2c:3d:4e:60"
        sections = self.run_import(capture(record(), record(second, OTHER_KEY, product=0x05C4)))
        self.assertEqual(sections[second]["HidProductId"], str(0x05C4))
        self.assertEqual(len(sections), 3)

    def test_bad_input_changes_nothing(self):
        self.config.write_text("[Adapter]\nName = PS4\n")
        for data in (b"", capture(record())[:-1], capture(record(), magic=b"BONDREC2")):
            self.run_import(data, status=1)
            self.assertEqual(self.config.read_text(), "[Adapter]\nName = PS4\n")

    def test_damaged_pairing_file_is_left_alone(self):
        self.config.write_text("[Adapter\nName = PS4\n")
        source = Path(self.temporary.name) / "bonds"
        source.write_bytes(capture(record()))
        result = subprocess.run([self.program, source, self.dir], capture_output=True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.config.read_text(), "[Adapter\nName = PS4\n")


if __name__ == "__main__":
    unittest.main()
