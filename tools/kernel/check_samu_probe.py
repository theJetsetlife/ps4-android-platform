#!/usr/bin/env python3
"""Check one PS4 kernel boot per file. Keep all unrelated GPU faults visible."""

import argparse
from pathlib import Path
import re
import sys


# ps4_samu_vm.c probes VMID 15 at MSG_OFFSET before mapping its 1 MiB buffer.
# gmc_v7_0.c prints the interrupt header and the VM fault detail separately.
HEADER = re.compile(r"GPU fault detected:")
DETAIL = re.compile(r"VM fault \(0x01, vmid 15, pasid 0\) at page (\d+), "
                    r"(read|write) from 'SAM' \(0x53414d00\)")
READY = re.compile(r"samu: shared buffer at vmid 15 va (0x[0-9a-fA-F]+)")
EVENT = re.compile(r"\[\s*(\d+\.\d+)\]\s+amdgpu (\S+): (?:amdgpu: )?(.*)")
FAIL = re.compile(r"GPU reset|ring .*timeout|samu: (?!shared buffer)|GPU page fault", re.I)


def check(lines):
    """Return the correlated base and access types or reject ambiguous evidence."""
    device = start = pending = base = None
    faults = []
    boots = 0
    for n, line in enumerate(lines, 1):
        if re.search(r"\[\s*0\.0+\] Linux version ", line):
            boots += 1
            if boots > 1 or device:
                raise ValueError("split the log into single boots")
        if "amdgpu" not in line:
            continue
        if FAIL.search(line):
            raise ValueError(f"line {n}: GPU or SAMU error")
        if not any(text in line for text in ("GPU fault", "VM fault", "samu: shared buffer",
                                             "PROTECTION_FAULT_ADDR", "PROTECTION_FAULT_STATUS")):
            continue
        event = EVENT.search(line)
        if not event or device not in (None, event[2]):
            raise ValueError(f"line {n}: unknown or different GPU")
        time, device, msg = float(event[1]), event[2], event[3].strip()
        if start is None:
            start = time
        if not 0 <= time - start <= 0.200:
            raise ValueError(f"line {n}: outside the SAMU probe window")
        if HEADER.match(msg) and pending is None and base is None:
            pending = {}
        elif (match := READY.match(msg)) and base is None:
            base = int(match[1], 16)
        elif pending is not None and (match := re.match(
                r"VM_CONTEXT1_PROTECTION_FAULT_(ADDR|STATUS)\s+(0x[0-9a-fA-F]+)", msg)):
            if match[1] in pending:
                raise ValueError(f"line {n}: repeated fault register")
            pending[match[1]] = int(match[2], 16)
        elif pending is not None and (match := DETAIL.match(msg)):
            # A second IRQ can start before readiness and finish printing after it.
            if pending.get("ADDR") != int(match[1]) or "STATUS" not in pending:
                raise ValueError(f"line {n}: inconsistent or missing VM fault registers")
            faults.append((int(match[1]), match[2]))
            pending = None
        else:
            raise ValueError(f"line {n}: unexpected fault or incomplete probe")
    if pending is not None or base is None or base % (1 << 20):
        raise ValueError("missing completion, unaligned SAMU base or incomplete IRQ")
    page = (base + 0x1000) >> 12
    if faults not in ([(page, "read")], [(page, "read"), (page, "write")]):
        raise ValueError("faults do not match the SAMU message page and access sequence")
    return base, [op for _, op in faults]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, nargs="+")
    failed = False
    for path in parser.parse_args().log:
        try:
            with path.open(errors="replace") as stream:
                base, ops = check(stream)
            print(f"{path}: SAMU VMID 15 {','.join(ops)} at {base + 0x1000:#x}, "
                  f"shared buffer {base:#x}")
        except (OSError, ValueError) as exc:
            print(f"{path}: review required: {exc}", file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
