"""Regressions for PS4 SAMU discovery in single-boot netconsole captures."""

import unittest

from tools.kernel.check_samu_probe import check


def line(ms, text):
    return f"[   33.{ms:03d}000] amdgpu 0000:00:01.0: amdgpu: {text}"


def irq(ms, op):
    return [line(ms, "GPU fault detected: 147 0x003e3401"),
            line(ms + 2, "VM_CONTEXT1_PROTECTION_FAULT_ADDR 0x0001D201"),
            line(ms + 4, "VM_CONTEXT1_PROTECTION_FAULT_STATUS 0x1E034001"),
            line(ms + 6, "VM fault (0x01, vmid 15, pasid 0) at page 119297, "
                 f"{op} from 'SAM' (0x53414d00)")]


READ = irq(100, "read")
WRITE = irq(108, "write")
READY = line(109, "samu: shared buffer at vmid 15 va 0x1d200000")


class SamuTest(unittest.TestCase):
    def test_discovery(self):
        self.assertEqual(check(READ + [READY]), (0x1d200000, ["read"]))
        logged = READ + WRITE[:1] + [READY] + WRITE[1:]
        self.assertEqual(check(logged), (0x1d200000, ["read", "write"]))

    def test_report_unmatched_events(self):
        for log in ([], READ, [READY], READ[1:] + [READY], READ + WRITE[:1] + [READY],
                    READ + [READY] + irq(112, "write"), READ + [READY, line(111, "GPU reset")],
                    READ + [READY.replace("1d20", "1c20")], READ + [READY.replace("109", "301")],
                    READ + [line(108, "samu: probe request timed out"), READY]):
            with self.subTest(log=log), self.assertRaises(ValueError):
                check(log)

    def test_other_faults_do_not_qualify(self):
        for old, new in (("vmid 15", "vmid 3"), ("pasid 0", "pasid 1"), ("SAM", "GFX"),
                         ("119297", "119298"), ("1D201", "1D202"), ("read", "write")):
            with self.subTest(change=old), self.assertRaises(ValueError):
                check([s.replace(old, new) for s in READ] + [READY])
