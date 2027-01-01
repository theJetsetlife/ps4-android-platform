#!/usr/bin/env python3
"""Check the PS4 pairing loader against each bootable slot's Android v4 kernel."""

import argparse
from pathlib import Path
import struct
import subprocess
import sys
from zipfile import BadZipFile, ZipFile


def boot_kernel(stream):
    header = stream.read(4096)
    if (len(header) != 4096 or header[:8] != b"ANDROID!" or
            struct.unpack_from("<I", header, 40)[0] != 4):
        raise ValueError("expected a v4 Android boot image")
    size, ramdisk = struct.unpack_from("<II", header, 8)
    if ramdisk or not 0 < size <= 128 * 1024 * 1024 - 4096:
        raise ValueError("unexpected PS4 boot image layout")
    kernel = stream.read(size)
    if len(kernel) != size:
        raise ValueError("truncated boot kernel")
    return kernel


def check_kernel(kernel):
    # The PS4 build uses an x86 bzImage with a zstd-compressed vmlinux.
    # Examine only the declared payload, never the ramdisk, padding or ZIP metadata.
    if len(kernel) < 0x250 or kernel[0x202:0x206] != b"HdrS":
        raise ValueError("expected an x86 bzImage")
    offset, length = struct.unpack_from("<II", kernel, 0x248)
    offset += ((kernel[0x1f1] or 4) + 1) * 512
    if length <= 4 or offset + length > len(kernel):
        raise ValueError("invalid bzImage payload bounds")
    # Linux appends the uncompressed size after the last zstd frame.
    size, = struct.unpack_from("<I", kernel, offset + length - 4)
    if not 0 < size <= 256 * 1024 * 1024:
        raise ValueError("invalid vmlinux size")
    payload = kernel[offset:offset + length - 4]
    result = subprocess.run(["zstd", "-qdc"], input=payload, capture_output=True)
    if result.returncode or len(result.stdout) != size or not result.stdout.startswith(b"\x7fELF"):
        raise ValueError("cannot verify the zstd-compressed PS4 kernel")
    if not all(tag in result.stdout for tag in (b"/bt_bonds.bin\0", b"ps4-bluetooth\0")):
        raise ValueError("pairing loader requires a kernel built with ps4-bt-bonds")


def check_loader(loader, images, *, target_files=False):
    if not loader.startswith(b"\x7fELF"):
        raise ValueError("loader is not an ELF binary")
    # Both stripped and debug builds contain the initramfs file name.
    if b"bt_bonds.bin" not in loader:
        return
    if not images:
        raise ValueError("missing boot image for pairing loader")
    for path in images:
        try:
            if target_files:
                with ZipFile(path) as archive:
                    if archive.namelist().count("IMAGES/boot.img") != 1:
                        raise ValueError("expected exactly one IMAGES/boot.img")
                    with archive.open("IMAGES/boot.img") as stream:
                        kernel = boot_kernel(stream)
                    if "BOOT/kernel" in archive.namelist() and archive.read("BOOT/kernel") != kernel:
                        raise ValueError("BOOT/kernel differs from IMAGES/boot.img")
            else:
                with path.open("rb") as stream:
                    kernel = boot_kernel(stream)
            check_kernel(kernel)
        except (BadZipFile, OSError, ValueError) as error:
            raise ValueError(f"{path}: {error}") from error


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("loader", type=Path)
    parser.add_argument("boot", type=Path, nargs="+", help="boot.img for each bootable slot")
    args = parser.parse_args()
    try:
        check_loader(args.loader.read_bytes(), args.boot)
    except (OSError, ValueError) as error:
        sys.exit(f"Loader compatibility check failed: {error}")
    print("Loader compatibility check passed")
