"""Verify that the Marvell modules belong to the selected R5 kernel."""

import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(kernel, folder):
    record = json.loads((folder / "wifi-kernel.json").read_text())
    if digest(kernel) != record["kernel_sha256"]:
        raise ValueError("Wi-Fi modules require their recorded kernel")
    header = kernel.read_bytes()[:65536]
    offset = struct.unpack_from("<H", header, 0x20e)[0] + 0x200
    release = header[offset:].split(b"\0", 1)[0].split(b" ", 1)[0].decode("ascii")
    if release != record["kernel_release"]:
        raise ValueError("Kernel release differs from Wi-Fi module record")
    for name in ("mwifiex.ko", "mwifiex_sdio.ko"):
        module = folder / name
        metadata = record["modules"][name]
        if digest(module) != metadata["sha256"]:
            raise ValueError(f"Wi-Fi module hash mismatch for {name}")
        elf = module.read_bytes()[:20]
        if elf[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<HH", elf, 16) != (1, 62):
            raise ValueError(f"Expected x86-64 relocatable ELF module {name}")
        vermagic = subprocess.check_output(
            ["modinfo", "-F", "vermagic", module], text=True).strip()
        if vermagic != metadata["vermagic"] or vermagic.split()[0] != release:
            raise ValueError(f"Wi-Fi module version mismatch for {name}")
    dependencies = subprocess.check_output(
        ["modinfo", "-F", "depends", folder / "mwifiex_sdio.ko"], text=True).strip().split(",")
    if "mwifiex" not in dependencies:
        raise ValueError("mwifiex_sdio is missing the mwifiex dependency")
    print("Wi-Fi module hashes, architecture and kernel version match")


if __name__ == "__main__":
    try:
        verify(Path(sys.argv[1]), Path(sys.argv[2]))
    except (OSError, ValueError, KeyError, IndexError, subprocess.CalledProcessError) as error:
        sys.exit(f"Wi-Fi kernel verification failed: {error}")
