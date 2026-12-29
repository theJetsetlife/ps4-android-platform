"""Host checks for the eng/userdebug boot log collector (device/sony/ps4/bootlog).

The script runs under mksh, Android's /system/bin/sh. Set PS4_TEST_MKSH to a
host mksh binary (or put mksh on PATH) to run it against fixture paths with
stub Android tools; without one, only the static checks run.
"""

import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

BOARD = Path(__file__).resolve().parents[2] / "device/sony/ps4"
SCRIPT = BOARD / "bootlog/ps4-bootlog.sh"
COLLECT = Path(__file__).resolve().parents[1] / "tester/ps4-collect-logs.fish"
MKSH = os.environ.get("PS4_TEST_MKSH") or shutil.which("mksh")

STUB = "#!/bin/sh\n{}\n"
PCI = (
    # bus/devfn, vendor+device, irq, 7 BAR starts, 7 sizes, optional driver
    "0008\t10029923\t2f" + "\t0" * 14 + "\tamdgpu\n"
    "00a0\t104d908f\t20" + "\t0" * 14 + "\taeolia_pcie\n"
    "00a1\t104d9090\t21" + "\t0" * 14 + "\n"
    "00a3\t104d9092\t23" + "\t0" * 14 + "\tsdhci-pci\n"
)
KERNEL_LOG = (
    "[    0.000000] ps4: x86_ps4_early_setup: southbridge Belize\n"
    "[    1.000000] pci 0000:00:14.0: [104d:908f] type 00 class 0x088000\n"
    "[    2.000000] pci 0000:00:14.1: probe with driver sky2 failed with error -110\n"
    "[    3.000000] amdgpu 0000:00:01.0: unrelated\n"
)


class BootlogStaticTest(unittest.TestCase):
    def test_labels_match_installed_paths(self):
        rc = (BOARD / "bootlog/ps4-bootlog.rc").read_text()
        self.assertIn("service ps4_bootlog /system_ext/bin/ps4-bootlog", rc)
        self.assertIn("start adbd", rc)
        # Not on /data: vold undoes what an unfinished boot wrote there.
        self.assertRegex(rc, r"(?s)on post-fs\n.*mount ext4 /dev/block/by-name/GBLOG /mnt/ps4-bootlog "
                             r".*start ps4_bootlog\n.*on post-fs-data\n")
        self.assertIn("ROOT=/mnt/ps4-bootlog\n", SCRIPT.read_text())
        self.assertIn("pull /mnt/ps4-bootlog ", COLLECT.read_text())
        self.assertIn(" /dev/disk/by-partlabel/GBLOG\n", COLLECT.read_text())
        contexts = (BOARD / "sepolicy_private/file_contexts").read_text()
        self.assertIn("/(system_ext|system/system_ext)/bin/ps4-bootlog u:object_r:ps4_bootlog_exec:s0",
                      contexts)
        self.assertIn("/mnt/ps4-bootlog(/.*)? u:object_r:ps4_bootlog_data_file:s0", contexts)
        genfs = (BOARD / "sepolicy_private/genfs_contexts").read_text()
        self.assertIn("genfscon proc /bus/pci/devices u:object_r:proc_ps4_pci_devices:s0", genfs)

    def test_policy_is_debug_only_and_sends_nothing(self):
        te = (BOARD / "sepolicy_private/ps4_bootlog.te").read_text()
        body = te.split("userdebug_or_eng(`", 1)[1]
        self.assertTrue(body.rstrip().endswith("')"))
        # m4 ends the quoted block at the first apostrophe.
        self.assertNotIn("'", body.rstrip()[:-2])
        self.assertNotRegex(te, r"\btcp_socket\b|allow[^;]*\budp_socket\b")
        self.assertNotIn("net_domain", te)
        self.assertNotRegex(te, r"\bsysfs\b")
        self.assertNotIn("pstorefs", te)
        # The script runs /system/bin/ip in its own domain and adds one routing rule.
        self.assertRegex(te, r"\bsystem_file \}:file rx_file_perms;")
        self.assertRegex(te, r"allowxperm ps4_bootlog self:netlink_route_socket nlmsg \{[^}]*\bRTM_NEWRULE\b")
        script = SCRIPT.read_text()
        for tool in ("nc ", "curl", "wget", "ping "):
            self.assertNotIn(tool, script)

    def test_script_is_shell(self):
        self.assertTrue(SCRIPT.read_text().startswith("#!/system/bin/sh\n"))


class TesterScriptTest(unittest.TestCase):
    def test_second_capture_is_refused(self):
        # If both receivers set SO_REUSEADDR, Linux hands every message to the
        # newer one and the first capture stays empty without any error.
        code = re.search(r"python3 -c '\n(.*?)\n' \$netlog", COLLECT.read_text(), re.S).group(1)
        with tempfile.TemporaryDirectory() as tmp, \
                socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as tx:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
                probe.bind(("", 0))
                port = probe.getsockname()[1]
            log = Path(tmp, "first.log")
            first = subprocess.Popen([sys.executable, "-c", code, str(log), str(port)])
            try:
                deadline = time.time() + 10
                while not log.exists() and time.time() < deadline:
                    time.sleep(0.05)
                second = subprocess.run([sys.executable, "-c", code, str(Path(tmp, "second.log")), str(port)],
                                        capture_output=True, text=True, timeout=10)
                self.assertNotEqual(second.returncode, 0)
                self.assertIn("Address already in use", second.stderr)
                tx.sendto(b"kernel line\n", ("127.0.0.1", port))
                while log.read_bytes() != b"kernel line\n" and time.time() < deadline:
                    time.sleep(0.05)
                self.assertEqual(log.read_bytes(), b"kernel line\n")
            finally:
                first.kill()
                first.wait()


@unittest.skipUnless(MKSH, "mksh is not available")
class BootlogRunTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        fx = self.root / "fx"
        for d in ("bin", "proc/bus/pci", "proc/sys/kernel/random", "tombstones", "data"):
            (fx / d).mkdir(parents=True)
        (fx / "proc/bus/pci/devices").write_text(PCI)
        (fx / "proc/sys/kernel/random/boot_id").write_text("boot-a\n")
        (fx / "proc/uptime").write_text("12.34 5.00\n")
        for name in ("version", "interrupts"):
            (fx / "proc" / name).write_text(name + "\n")
        (fx / "proc/cmdline").write_text(
            "loglevel=8 netconsole=6665@192.0.2.21/eth0,6666@192.0.2.10/02:00:00:00:00:10 "
            "ip=192.0.2.21::0.0.0.0:255.255.255.0::eth0:off bootconfig\n")
        (fx / "proc/bootconfig").write_text('androidboot.ps4.southbridge = "belize"\n')
        (fx / "tombstones/tombstone_00").write_text("crash\n")
        (fx / "kernel.log").write_text(KERNEL_LOG)
        stubs = {
            "dmesg": f'cat {fx}/kernel.log; [ "$1" = -w ] && exec sleep 600',
            "logcat": 'f=; while [ $# -gt 0 ]; do [ "$1" = -f ] && f=$2; shift; done; '
                      'echo logcat-line > "$f"; exec sleep 600',
            "getprop": 'if [ $# -eq 0 ]; then echo "[init.svc.adbd]: [running]"; '
                       'echo "[ro.build.id]: [TEST]"; else echo value-of-$1; fi',
            "ip": 'echo "ip $*"',
            "stat": f'if [ "$1" = -f ]; then echo "${{FREE_MB:-200}} 1048576"; '
                    f'else exec {shutil.which("stat")} "$@"; fi',
            # The real sync flushes every host filesystem.
            "sync": "true",
        }
        for name, body in stubs.items():
            path = fx / "bin" / name
            path.write_text(STUB.format(body))
            path.chmod(0o755)
        script = SCRIPT.read_text()
        for old, new in (("ROOT=/mnt/ps4-bootlog", f"ROOT={fx}/data"),
                         ("/proc/", f"{fx}/proc/"),
                         ("/data/tombstones", f"{fx}/tombstones"),
                         ("SYNC_SECONDS=5", "SYNC_SECONDS=1"),
                         ("SNAPSHOT_EVERY=6", "SNAPSHOT_EVERY=1"),
                         ("KEEP=10", "KEEP=3"),
                         ("KERNEL_MB=24", "KERNEL_MB=1")):
            self.assertIn(old, script)
            script = script.replace(old, new)
        self.script = self.root / "ps4-bootlog"
        self.script.write_text(script)
        self.fx = fx
        self.env = {**os.environ, "PATH": f"{fx}/bin:{os.environ['PATH']}"}

    def run_once(self, seconds=2.5):
        proc = subprocess.Popen([MKSH, str(self.script)], env=self.env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                start_new_session=True)
        time.sleep(seconds)
        os.killpg(proc.pid, 9)
        return proc.communicate()[0].decode()

    def test_collects_one_folder_per_boot(self):
        output = self.run_once()
        boot = self.fx / "data/boot-0001"
        self.assertEqual((boot / "boot_id").read_text(), "boot-a\n", output)
        for name in ("cmdline.txt", "bootconfig.txt", "kernel-version.txt", "build.txt",
                     "interrupts-at-start.txt", "interrupts.txt", "pci-devices.txt",
                     "getprop.txt", "services.txt", "network.txt", "southbridge.txt",
                     "kernel.log", "logcat.txt", "snapshot-time.txt", "collector.txt",
                     "tombstones/tombstone_00"):
            self.assertTrue((boot / name).is_file(), f"{name} missing; output: {output}")
        self.assertFalse(list(boot.glob("*.tmp")))
        self.assertEqual((boot / "services.txt").read_text(), "[init.svc.adbd]: [running]\n")
        self.assertIn("ro.build.id=value-of-ro.build.id", (boot / "build.txt").read_text())

        sb = (boot / "southbridge.txt").read_text()
        self.assertIn('androidboot.ps4.southbridge = "belize"', sb)
        self.assertIn("southbridge Belize", sb)
        self.assertRegex(sb, r"0000:00:14\.0  104d:908f  irq 32 +aeolia_pcie")
        self.assertRegex(sb, r"0000:00:14\.1  104d:9090  irq 33 +NO DRIVER BOUND")
        self.assertRegex(sb, r"0000:00:14\.3  104d:9092  irq 35 +sdhci-pci")
        self.assertIn("probe with driver sky2 failed with error -110", sb)
        self.assertNotIn("1002:9923", sb)

        # ADB must answer on the payload's address without the framework.
        rule = "ip rule add pref 0 from 192.0.2.21 lookup main"
        self.assertEqual((boot / "collector.txt").read_text().splitlines().count(rule), 1)
        (self.fx / "proc/cmdline").write_text("loglevel=8 bootconfig\n")

        # A restart in the same boot keeps the folder; a new boot gets the next
        # one, and only the newest KEEP folders remain.
        self.run_once(1.5)
        self.assertEqual(sorted(p.name for p in (self.fx / "data").iterdir()), ["boot-0001"])
        for boot_id in ("boot-b", "boot-c", "boot-d"):
            self.boot(boot_id)
        self.assertEqual(self.boots(), ["boot-0002", "boot-0003", "boot-0004"])
        self.assertNotIn("ip rule add", (self.fx / "data/boot-0004/collector.txt").read_text())

    def boot(self, boot_id):
        (self.fx / "proc/sys/kernel/random/boot_id").write_text(boot_id + "\n")
        return self.run_once(1.5)

    def boots(self):
        return sorted(p.name for p in (self.fx / "data").iterdir())

    def test_low_space_never_deletes_the_boot_before_this_one(self):
        for boot_id in ("boot-a", "boot-b", "boot-c"):
            self.boot(boot_id)
        self.assertEqual(self.boots(), ["boot-0001", "boot-0002", "boot-0003"])
        self.env["FREE_MB"] = "104"
        self.boot("boot-d")
        self.assertEqual(self.boots(), ["boot-0003", "boot-0004"])

    def test_stuck_network_lock_does_not_stop_the_collector(self):
        # With the RTNL lock stuck, every ip command blocks for good.
        (self.fx / "bin/ip").write_text(STUB.format("exec sleep 600"))
        (self.fx / "bin/sync").write_text(STUB.format(f"echo sync >> {self.fx}/syncs"))
        output = self.run_once(4.5)
        boot = self.fx / "data/boot-0001"
        self.assertTrue((boot / "network-stuck.txt").is_file(), output)
        self.assertGreaterEqual((self.fx / "syncs").read_text().count("sync"), 3)
        for name in ("getprop.txt", "southbridge.txt", "kernel.log", "logcat.txt"):
            self.assertTrue((boot / name).is_file(), f"{name} missing; output: {output}")

    def test_flooded_kernel_log_keeps_its_start_and_stops(self):
        (self.fx / "bin/dmesg").write_text(STUB.format(
            f'cat {self.fx}/kernel.log; [ "$1" = -w ] && exec yes "[  999.000000] flood"'))
        output = self.run_once(4)
        log = (self.fx / "data/boot-0001/kernel.log").read_bytes()
        self.assertEqual(len(log), 1 << 20, output)
        self.assertTrue(log.startswith(KERNEL_LOG.encode()))


if __name__ == "__main__":
    unittest.main()
