#!/usr/bin/env python3
"""Prepare a sparse regular file for a 512-byte-sector target. No device I/O."""

import argparse
from pathlib import Path
import tempfile

from package_ps4 import (DATA_TARGET, GIB, IMAGE_BYTES, MIB, capture, digest,
                         max_data_gib, require, run, table)


def prepare(source, expected, dest, size, data_gib=DATA_TARGET // GIB):
    maximum = max_data_gib(size)
    require(maximum >= 2, "Target has less than 2 GiB available for userdata")
    require(2 <= data_gib <= maximum, f"Choose a userdata size from 2 to {maximum} GiB")
    require(source.is_file() and source.stat().st_size == IMAGE_BYTES, "Wrong compact image size")
    require(digest(source) == expected, "Compact image SHA-256 mismatch")
    require(not dest.exists() and not dest.is_symlink(), "Destination exists")
    # Validate the complete source GPT and both tables against the product layout.
    with tempfile.TemporaryDirectory(dir=dest.parent) as scratch:
        blank = Path(scratch) / "compact.raw"
        table(blank)
        run("cmp", "-n", str(34 * 512), source, blank)
        run("cmp", "-i", str(IMAGE_BYTES - 33 * 512), source, blank)
        partial = Path(scratch) / "installed.raw"
        table(partial, disk_bytes=size, userdata=data_gib * GIB)
        # Preserve every partition's start and payload. Leave the compact backup
        # GPT behind and place the new backup at the real target's final LBA.
        count = IMAGE_BYTES - 2 * MIB
        run("dd", f"if={source}", f"of={partial}", "bs=4M", f"skip={MIB}",
            f"seek={MIB}", f"count={count}", "iflag=skip_bytes,count_bytes",
            "oflag=seek_bytes", "conv=sparse,notrunc,fsync", "status=none")
        run("cmp", "-i", str(MIB), "-n", str(count), source, partial)
        run("sfdisk", "--verify", partial)
        require("No problems found" in capture("sgdisk", "-v", partial).decode(), "Invalid target GPT")
        require(partial.stat().st_size == size, "Wrong target length")
        dest.hardlink_to(partial)
    print(f"{dest} prepared with a {data_gib} GiB userdata partition. Android grows ext4 before mount.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compact", type=Path)
    parser.add_argument("sha256", help="trusted compact image SHA-256")
    parser.add_argument("target_bytes", type=int, help="exact capacity of the intended SSD")
    parser.add_argument("destination", type=Path, help="new local sparse regular file")
    sizing = parser.add_mutually_exclusive_group()
    sizing.add_argument("--data-gib", type=int, default=DATA_TARGET // GIB,
                        help="whole GiB for /data (default 32)")
    sizing.add_argument("--prompt", action="store_true", help="ask for a custom /data size")
    args = parser.parse_args()
    try:
        limit = max_data_gib(args.target_bytes)
        require(limit >= 2, "Target has less than 2 GiB available for userdata")
        print(f"Maximum /data size on this target is {limit} GiB.")
        if args.prompt:
            args.data_gib = int(input(f"Enter /data size in whole GiB (2 to {limit}): "))
        prepare(args.compact, args.sha256, args.destination, args.target_bytes, args.data_gib)
    except (ValueError, EOFError) as exc:
        parser.error(str(exc) or "No size supplied")
