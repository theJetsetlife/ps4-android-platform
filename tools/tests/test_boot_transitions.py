"""Automated non-destructive boot mode transition & kexec qualification tests.

Exercises the compiled ps4-abl-kexec and ps4-abl-bootloader binaries against
isolated temporary copies of real PS4 Android 17 images (boot, init_boot,
recovery, vbmeta) without touching any physical block device.
"""

import hashlib
import json
from pathlib import Path
import random
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import unittest

REPO = Path(__file__).resolve().parents[2]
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


def _write_bcb(misc_path: Path, command: str, recovery_args: str = ""):
    data = bytearray(misc_path.read_bytes())
    data[0:2048] = b"\x00" * 2048
    cmd_b = command.encode("ascii")[:31]
    data[0:len(cmd_b)] = cmd_b
    if recovery_args:
        arg_b = recovery_args.encode("ascii")[:767]
        data[64:64 + len(arg_b)] = arg_b
    misc_path.write_bytes(data)


def _read_bcb(misc_path: Path) -> tuple[str, str]:
    data = misc_path.read_bytes()
    cmd = data[0:32].split(b"\x00", 1)[0].decode("ascii", errors="replace")
    rec = data[64:832].split(b"\x00", 1)[0].decode("ascii", errors="replace")
    return cmd, rec


def _read_diag(misc_path: Path) -> tuple[int, int, int, int, str]:
    data = misc_path.read_bytes()
    diag = data[8704:8704 + 4096]
    magic, ver, boot_cnt, kexec_cnt, last_tgt, last_slot, last_err = struct.unpack_from(
        "<IIIIIii", diag, 0
    )
    if magic != 0x474C4450 or ver != 1:
        return 0, 0, 0, 0, ""
    reason = diag[32:96].split(b"\x00", 1)[0].decode("ascii", errors="replace")
    return boot_cnt, kexec_cnt, last_tgt, last_slot, reason


class BootTransitionMatrixTest(unittest.TestCase):
    def setUp(self):
        if not _have_prereqs():
            self.skipTest("Compiled ps4-abl binaries or product images not present")
        self.tmp = Path(tempfile.mkdtemp(prefix="ps4-boot-matrix-"))
        self.by_name = self.tmp / "by-name"
        self.by_name.mkdir()
        # Populate symmetric A/B slots (_a and _b) from real Product 38 images
        (self.by_name / "misc").write_bytes(b"\x00" * (4 * 1024 * 1024))
        (self.by_name / "frp_persist").write_bytes(b"\x00" * (2 * 1024 * 1024))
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

    def _run_kexec(self, request: str = "1") -> subprocess.CompletedProcess:
        return subprocess.run(
            [str(KEXEC_BIN), "--by-name", str(self.by_name), "--no-load", request],
            capture_output=True,
            text=True,
        )

    def _run_bootloader_cmd(self, fb_args: list[str], extra_bl_args: list[str] | None = None):
        port = _free_port()
        cmd = [
            str(BOOTLOADER_BIN),
            "--by-name", str(self.by_name),
            "--port", str(port),
            "--headless",
            "--dry-run",
            *(extra_bl_args or []),
        ]
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            for _ in range(50):
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                        break
                except OSError:
                    time.sleep(0.05)
            # Stock `fastboot reboot fastboot` waits for fastbootd to come back
            # up on the same TCP port after receiving OKAY from the bootloader.
            waits_for_reconnect = fb_args == ["reboot", "fastboot"]
            fb = None
            try:
                fb = subprocess.run(
                    ["fastboot", "-s", f"tcp:127.0.0.1:{port}", *fb_args],
                    capture_output=True,
                    text=True,
                    timeout=3 if waits_for_reconnect else 15,
                )
            except subprocess.TimeoutExpired:
                if not waits_for_reconnect:
                    raise
            out, err = proc.communicate(timeout=10)
            return fb, out, err, proc.returncode
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            if proc.stdout:
                proc.stdout.close()
            if proc.stderr:
                proc.stderr.close()

    def test_all_11_modes_and_self_reboots(self):
        # 1. Android System (normal reboot)
        _write_bcb(self.by_name / "misc", "")
        r = self._run_kexec("1userrequested")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _a vbstate green", r.stdout)

        # 2. Safe Mode (preserves bootreason reboot,safemode)
        _write_bcb(self.by_name / "misc", "")
        r = self._run_kexec("1safemode")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _a vbstate green", r.stdout)
        self.assertIn("reason reboot,safemode", r.stdout)

        # 3. Android Bootloader (bootonce-bootloader -> ps4-abl-bootloader, BCB cleared)
        _write_bcb(self.by_name / "misc", "bootonce-bootloader")
        r = self._run_kexec("1bootloader")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target bootloader slot _a vbstate green", r.stdout)
        self.assertEqual(_read_bcb(self.by_name / "misc")[0], "")

        # 4. Android Recovery
        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n")
        r = self._run_kexec("1recovery")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target recovery slot _a vbstate green", r.stdout)
        self.assertEqual(_read_bcb(self.by_name / "misc")[0], "boot-recovery")

        # 5. Userspace FastbootD
        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n--fastboot\n")
        r = self._run_kexec("1fastboot")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target recovery slot _a vbstate green", r.stdout)
        self.assertIn("--fastboot", _read_bcb(self.by_name / "misc")[1])

        # 6. ADB Sideload & sideload-auto-reboot
        for arg in ("--sideload", "--sideload_auto_reboot"):
            _write_bcb(self.by_name / "misc", "boot-recovery", f"recovery\n{arg}\n")
            r = self._run_kexec("1recovery")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("target recovery slot _a vbstate green", r.stdout)
            self.assertIn(arg, _read_bcb(self.by_name / "misc")[1])

        # 7. Rescue Mode (boot-rescue)
        _write_bcb(self.by_name / "misc", "boot-rescue")
        r = self._run_kexec("1rescue")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target recovery slot _a vbstate green", r.stdout)
        self.assertEqual(_read_bcb(self.by_name / "misc")[0], "boot-rescue")

        # 8. OTA Update Recovery
        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n--update_package=/cache/ota.zip\n")
        r = self._run_kexec("1recovery")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target recovery slot _a vbstate green", r.stdout)

        # 9. Factory Reset
        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n--wipe_data\n")
        r = self._run_kexec("1recovery")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target recovery slot _a vbstate green", r.stdout)

        # 10. Power Off (loads nothing)
        r = self._run_kexec("0userrequested")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("power off, nothing to load", r.stderr)

        # 11. Malformed boot request rejected safely
        r = self._run_kexec("9malformed")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("unknown shutdown request", r.stderr)

    def test_multi_hop_transition_chains(self):
        # Sequence A: System -> Bootloader -> FastbootD -> Recovery -> System
        _write_bcb(self.by_name / "misc", "bootonce-bootloader")
        self.assertEqual(self._run_kexec("1bootloader").returncode, 0)  # System -> Bootloader
        fb, out, err, rc = self._run_bootloader_cmd(["reboot", "fastboot"])  # Bootloader -> FastbootD
        self.assertEqual(rc, 0, err)
        self.assertIn("kexec-handoff target=1", out)
        self.assertIn("--fastboot", _read_bcb(self.by_name / "misc")[1])

        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n")
        r = self._run_kexec("1recovery")  # FastbootD -> Recovery
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target recovery", r.stdout)

        _write_bcb(self.by_name / "misc", "")
        r = self._run_kexec("1userrequested")  # Recovery -> System
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android", r.stdout)

        # Sequence B: Recovery -> Bootloader -> Recovery -> FastbootD -> System
        _write_bcb(self.by_name / "misc", "bootonce-bootloader")
        self.assertEqual(self._run_kexec("1bootloader").returncode, 0)
        fb, out, err, rc = self._run_bootloader_cmd(["reboot", "recovery"])
        self.assertEqual(rc, 0, err)
        self.assertEqual(_read_bcb(self.by_name / "misc")[0], "boot-recovery")
        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n--fastboot\n")
        self.assertEqual(self._run_kexec("1fastboot").returncode, 0)
        _write_bcb(self.by_name / "misc", "")
        self.assertEqual(self._run_kexec("1").returncode, 0)

        # Sequence C: FastbootD -> Bootloader -> FastbootD -> Recovery -> Bootloader
        _write_bcb(self.by_name / "misc", "bootonce-bootloader")
        self.assertEqual(self._run_kexec("1bootloader").returncode, 0)
        fb, out, err, rc = self._run_bootloader_cmd(["reboot", "fastboot"])
        self.assertEqual(rc, 0, err)
        _write_bcb(self.by_name / "misc", "boot-recovery", "recovery\n")
        self.assertEqual(self._run_kexec("1recovery").returncode, 0)
        _write_bcb(self.by_name / "misc", "bootonce-bootloader")
        r = self._run_kexec("1bootloader")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target bootloader", r.stdout)

        # Verify persistent kexec counter incremented across all repeated kexec transitions
        boot_cnt, kexec_cnt, _, _, _ = _read_diag(self.by_name / "misc")
        self.assertGreaterEqual(kexec_cnt, 10)
        self.assertGreaterEqual(boot_cnt, 10)

    def test_corrupted_slot_a_falls_back_to_slot_b(self):
        # Corrupt boot_a; locked AVB must condemn slot _a and automatically boot slot _b green!
        boot_a = bytearray((self.by_name / "boot_a").read_bytes())
        boot_a[4096:4100] = b"BAD!"
        (self.by_name / "boot_a").write_bytes(boot_a)
        _write_bcb(self.by_name / "misc", "")
        r = self._run_kexec("1")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("target android slot _b vbstate green", r.stdout)


if __name__ == "__main__":
    unittest.main()
