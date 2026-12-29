"""Automated A/B OTA lifecycle, rollback, snapshot guard, and OEM lock policy tests."""

import hashlib
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import unittest
import zlib

ABL_DIR = Path(__file__).resolve().parents[2] / "payload/ps4-abl"
PRODUCT_OUT = Path.home() / "Documents/Codex/ps4-native-06a5fc8/out/target/product/ps4"
KEXEC_BIN = ABL_DIR / "build/ps4-abl-kexec"
BOOTLOADER_BIN = ABL_DIR / "build/ps4-abl-bootloader"


def _have_prereqs() -> bool:
    return (
        KEXEC_BIN.is_file()
        and BOOTLOADER_BIN.is_file()
        and (PRODUCT_OUT / "boot.img").is_file()
        and (PRODUCT_OUT / "init_boot.img").is_file()
        and (PRODUCT_OUT / "recovery.img").is_file()
        and (PRODUCT_OUT / "vbmeta.img").is_file()
        and shutil.which("fastboot") is not None
    )


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def _encode_ab_ctrl(active_slot: int, slots: list[tuple[int, int, int]], merge_status: int = 0) -> bytes:
    """Encode AOSP bootloader_control (32 bytes at misc+2048)."""
    buf = bytearray(32)
    sfx = b"_a\x00\x00" if active_slot == 0 else b"_b\x00\x00"
    buf[0:4] = sfx
    struct.pack_into("<I", buf, 4, 0x42414342)  # BCAB
    buf[8] = 1  # version
    bits = (len(slots) & 7) | ((0 & 7) << 3) | ((merge_status & 7) << 6)
    buf[9] = bits & 0xFF
    buf[10] = (bits >> 8) & 1
    for i, (prio, tries, succ) in enumerate(slots):
        buf[12 + 2 * i] = (prio & 0xF) | ((tries & 7) << 4) | ((succ & 1) << 7)
    crc = zlib.crc32(buf[0:28]) & 0xFFFFFFFF
    struct.pack_into("<I", buf, 28, crc)
    return bytes(buf)


def _decode_ab_ctrl(misc_path: Path):
    raw = misc_path.read_bytes()[2048:2080]
    magic = struct.unpack_from("<I", raw, 4)[0]
    assert magic == 0x42414342, f"bad magic {magic:#x}"
    slots = []
    for i in range(2):
        b = raw[12 + 2 * i]
        slots.append((b & 0xF, (b >> 4) & 7, (b >> 7) & 1))
    return raw[0:2].decode("ascii"), slots


def _write_ab_ctrl(misc_path: Path, ctrl_bytes: bytes):
    data = bytearray(misc_path.read_bytes())
    data[2048:2080] = ctrl_bytes
    misc_path.write_bytes(data)


def _write_frp(frp_path: Path, oem_unlock_allowed: bool, corrupt_digest: bool = False):
    size = frp_path.stat().st_size
    body = bytearray(size - 32)
    struct.pack_into(">I", body, 0, 0x19901873)
    body[-1] = 1 if oem_unlock_allowed else 0
    digest = bytearray(hashlib.sha256(body).digest())
    if corrupt_digest:
        digest[0] ^= 0xFF
    frp_path.write_bytes(bytes(digest) + bytes(body))


class OtaAndOemLockLifecycleTest(unittest.TestCase):
    def setUp(self):
        if not _have_prereqs():
            self.skipTest("Compiled ps4-abl binaries or product images not present")
        self.tmp = Path(tempfile.mkdtemp(prefix="ps4-ota-life-"))
        self.by_name = self.tmp / "by-name"
        self.by_name.mkdir()
        (self.by_name / "misc").write_bytes(b"\x00" * (4 * 1024 * 1024))
        (self.by_name / "frp_persist").write_bytes(b"\x00" * (2 * 1024 * 1024))
        (self.by_name / "super").write_bytes(b"\x00" * (4 * 1024 * 1024))
        for slot in ("_a", "_b"):
            for img, name in (
                ("boot.img", f"boot{slot}"),
                ("init_boot.img", f"init_boot{slot}"),
                ("recovery.img", f"recovery{slot}"),
            ):
                shutil.copyfile(PRODUCT_OUT / img, self.by_name / name)
            vb = (PRODUCT_OUT / "vbmeta.img").read_bytes().ljust(8 * 1024 * 1024, b"\x00")
            (self.by_name / f"vbmeta{slot}").write_bytes(vb)

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _run_kexec(self, *args: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [str(KEXEC_BIN), "--by-name", str(self.by_name), *args],
            capture_output=True,
            text=True,
        )

    def test_ota_slot_a_to_b_and_b_to_a_successful_lifecycle(self):
        # Start on successful Slot A
        _write_ab_ctrl(self.by_name / "misc", _encode_ab_ctrl(0, [(15, 1, 1), (14, 7, 0)]))
        r = self._run_kexec("--no-load", "1")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _a vbstate green", r.stdout)

        # Simulate update_engine completing OTA to Slot B (BootControl::setActiveBootSlot(1)):
        # Slot B gets priority=15, tries=7, successful=0; Slot A drops to priority=14, successful=1.
        _write_ab_ctrl(self.by_name / "misc", _encode_ab_ctrl(1, [(14, 1, 1), (15, 7, 0)]))
        r = self._run_kexec("--no-load", "1ota")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _b vbstate green", r.stdout)
        self.assertIn("reason reboot,ota", r.stdout)

        # Bootloader must NOT prematurely mark Slot B successful (tries decremented to 6, succ=0)
        sfx, slots = _decode_ab_ctrl(self.by_name / "misc")
        self.assertEqual(sfx, "_b")
        self.assertEqual(slots[1], (15, 6, 0))

        # Android completes post-boot verification and marks Slot B successful
        r = self._run_kexec("--slot", "_b", "--mark-successful")
        self.assertEqual(r.returncode, 0, r.stderr)
        _, slots = _decode_ab_ctrl(self.by_name / "misc")
        self.assertEqual(slots[1][2], 1)

        # Reverse direction: OTA from Slot B back to Slot A
        _write_ab_ctrl(self.by_name / "misc", _encode_ab_ctrl(0, [(15, 7, 0), (14, 1, 1)]))
        r = self._run_kexec("--no-load", "1ota")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _a vbstate green", r.stdout)
        _, slots = _decode_ab_ctrl(self.by_name / "misc")
        self.assertEqual(slots[0], (15, 6, 0))

    def test_failed_ota_exhausted_tries_rolls_back_to_previous_slot(self):
        # Slot A was previously good (prio 14, ok=1); newly updated Slot B has prio 15, tries 7, ok=0
        _write_ab_ctrl(self.by_name / "misc", _encode_ab_ctrl(1, [(14, 1, 1), (15, 7, 0)]))
        # Simulate 7 failed Android startups on Slot B (never marked successful)
        for attempt in range(7):
            r = self._run_kexec("--no-load", "1")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("target android slot _b vbstate green", r.stdout)
        # 8th boot: Slot B has 0 tries left -> automatic rollback to Slot A!
        r = self._run_kexec("--no-load", "1")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _a vbstate green", r.stdout)

    def test_dry_run_leaves_misc_unchanged(self):
        _write_ab_ctrl(self.by_name / "misc", _encode_ab_ctrl(1, [(14, 1, 1), (15, 6, 0)]))
        before = (self.by_name / "misc").read_bytes()
        r = self._run_kexec("--dry-run", "1ota")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _b vbstate green", r.stdout)
        self.assertEqual((self.by_name / "misc").read_bytes(), before)

    def test_fallback_loads_only_the_proven_other_slot(self):
        misc = self.by_name / "misc"
        for slots, slot, code, message in (
            ([(14, 1, 1), (15, 5, 0)], "_b", 0, "fallback: slot _a stays loaded"),
            ([(15, 1, 1), (14, 1, 1)], "_a", 0, "fallback: slot _a is proven, nothing to load"),
            ([(14, 0, 0), (15, 5, 0)], "_b", 1, "fallback: slot _a is not proven either"),
        ):
            _write_ab_ctrl(misc, _encode_ab_ctrl(0 if slot == "_a" else 1, slots))
            before = misc.read_bytes()
            r = self._run_kexec("--fallback", "--no-load", "--slot", slot)
            self.assertEqual(r.returncode, code, r.stderr)
            self.assertIn(message, r.stderr)
            self.assertEqual(misc.read_bytes(), before)

        # A damaged previous slot is never replaced by the slot that is running.
        _write_ab_ctrl(misc, _encode_ab_ctrl(1, [(14, 1, 1), (15, 5, 0)]))
        with open(self.by_name / "boot_a", "r+b") as boot:
            boot.seek(4096)
            boot.write(b"XXXX")
        before = misc.read_bytes()
        r = self._run_kexec("--fallback", "--no-load", "--slot", "_b")
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertIn("fallback: slot _a does not load", r.stderr)
        self.assertEqual(misc.read_bytes(), before)

    def test_snapshot_merge_blocks_unsafe_fastboot_operations(self):
        # Provision valid FRP + unlocked state + MERGING snapshot status (3)
        _write_frp(self.by_name / "frp_persist", True)
        _write_ab_ctrl(self.by_name / "misc", _encode_ab_ctrl(0, [(15, 1, 1), (14, 1, 1)], merge_status=3))

        port = _free_port()
        proc = subprocess.Popen(
            [str(BOOTLOADER_BIN), "--by-name", str(self.by_name), "--port", str(port),
             "--headless", "--dry-run", "--test-confirm-yes"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        try:
            for _ in range(50):
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                        break
                except OSError:
                    time.sleep(0.05)
            # Attempting flashing unlock while snapshot merge is active must be refused!
            fb = subprocess.run(
                ["fastboot", "-s", f"tcp:127.0.0.1:{port}", "flashing", "unlock"],
                capture_output=True, text=True, timeout=10,
            )
            self.assertNotEqual(fb.returncode, 0)
            self.assertIn("snapshot update is in progress", fb.stderr + fb.stdout)

            # Status variable must accurately report merging
            fb2 = subprocess.run(
                ["fastboot", "-s", f"tcp:127.0.0.1:{port}", "getvar", "snapshot-update-status"],
                capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(fb2.returncode, 0)
            self.assertIn("merging", fb2.stderr + fb2.stdout)

            # Shut down cleanly via powerdown
            subprocess.run(
                ["fastboot", "-s", f"tcp:127.0.0.1:{port}", "oem", "device-info"],
                capture_output=True, text=True, timeout=10,
            )
        finally:
            proc.terminate()
            proc.communicate(timeout=5)

    def test_corrupted_frp_digest_refuses_unlock(self):
        _write_frp(self.by_name / "frp_persist", True, corrupt_digest=True)
        port = _free_port()
        proc = subprocess.Popen(
            [str(BOOTLOADER_BIN), "--by-name", str(self.by_name), "--port", str(port),
             "--headless", "--dry-run", "--test-confirm-yes"],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        try:
            for _ in range(50):
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                        break
                except OSError:
                    time.sleep(0.05)
            fb = subprocess.run(
                ["fastboot", "-s", f"tcp:127.0.0.1:{port}", "flashing", "get_unlock_ability"],
                capture_output=True, text=True, timeout=10,
            )
            self.assertEqual(fb.returncode, 0)
            self.assertIn("get_unlock_ability: 0", fb.stderr + fb.stdout)
        finally:
            proc.terminate()
            proc.communicate(timeout=5)


if __name__ == "__main__":
    unittest.main()
