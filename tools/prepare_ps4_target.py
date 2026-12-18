#!/usr/bin/env python3
"""Prepare a sparse regular file for a 512-byte-sector target. No device I/O."""

import argparse
from pathlib import Path
import tempfile

from package_ps4 import (DATA_TARGET, IMAGE_BYTES, MIB, capture, digest, require, run, table)


def prepare(source, expected, dest, size):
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
        table(partial, disk_bytes=size, userdata=DATA_TARGET)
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
    print(f"{dest} prepared with a 32 GiB userdata partition. Android grows ext4 before mount.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compact", type=Path)
    parser.add_argument("sha256", help="trusted compact image SHA-256")
    parser.add_argument("target_bytes", type=int, help="exact capacity of the intended SSD")
    parser.add_argument("destination", type=Path, help="new local sparse regular file")
    args = parser.parse_args()
    prepare(args.compact, args.sha256, args.destination, args.target_bytes)
