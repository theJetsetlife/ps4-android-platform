#!/usr/bin/env python3
"""Copy the ps4-abl sources the Android reboot path needs into the device tree.

ps4-abl is developed in its own tree (with the payload build and the host
tests). The device build compiles the same files: the boot core, the Linux
platform layer, the unmodified libavb copy (checked against its SHA256SUMS)
and the generated trusted-key table. SOURCE.txt records the ps4-abl commit.

usage: sync_ps4_abl.py ABL_TREE [DEVICE_DIR]
"""
import argparse
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
DEFAULT_DEST = REPO / "device/sony/ps4/ps4-abl"
CORE = ["abl.h", "avb_sysdeps.c", "boot.c", "boot.h", "bootconfig.c", "bootconfig.h",
        "bootimg.c", "bootimg.h", "fastboot.c", "fastboot.h", "gpt.c", "gpt.h",
        "menu.c", "menu.h", "misc.c", "misc.h", "util.c"]
# Files in DEST that this tool does not own.
KEEP = {"Android.bp", "ps4-abl-kexec.rc", "ps4-abl-kexec-recovery.rc", "README.md"}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("abl", type=Path)
    parser.add_argument("dest", type=Path, nargs="?", default=DEFAULT_DEST)
    args = parser.parse_args()
    abl, dest = args.abl.resolve(), args.dest.resolve()

    avb = abl / "third_party/avb"
    sums = [line.split(None, 1) for line in (avb / "SHA256SUMS").read_text().splitlines() if line]
    for digest, name in sums:
        if sha256(avb / name) != digest:
            sys.exit(f"libavb copy modified: {name}")
    keys = abl / "build/keys.c"
    if not keys.exists():
        sys.exit(f"{keys} missing: run make in {abl} first")
    commit = subprocess.run(["git", "-C", abl, "rev-parse", "HEAD"], check=True,
                            capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", abl, "status", "--porcelain", "--", "src",
                            "platform/linux", "third_party"], check=True,
                           capture_output=True, text=True).stdout.strip()
    if dirty:
        sys.exit(f"{abl} has uncommitted changes in the synced files:\n{dirty}")

    files = {f"src/{n}": abl / "src" / n for n in CORE}
    files["platform/linux/abl_linux.c"] = abl / "platform/linux/abl_linux.c"
    files["platform/linux/abl_bootloader.c"] = abl / "platform/linux/abl_bootloader.c"
    files["keys.c"] = keys
    files["third_party/avb/LICENSE"] = avb / "LICENSE"
    files["third_party/avb/SHA256SUMS"] = avb / "SHA256SUMS"
    for _, name in sums:
        files[f"third_party/avb/{Path(name).as_posix().lstrip('./')}"] = avb / name

    for path in dest.rglob("*"):
        rel = path.relative_to(dest).as_posix()
        if path.is_file() and rel not in files and rel not in KEEP and rel != "SOURCE.txt":
            path.unlink()
    for rel, src in files.items():
        out = dest / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, out)
    (dest / "SOURCE.txt").write_text(f"ps4-abl {commit}\n")
    print(f"{dest}: {len(files)} files from ps4-abl {commit[:12]}")


if __name__ == "__main__":
    main()
