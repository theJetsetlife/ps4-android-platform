#!/usr/bin/env python3
"""Stage the three PS4 directories into a fresh Android 17 checkout."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
BOARD = Path("device/sony/ps4")
HARDWARE = Path("hardware/ps4")
SERVICES = Path("vendor/sony/ps4/ruby-services")


def stage(top, ruby, host, key):
    # Refuse existing source trees, including symlinks. Never update an in-use build.
    for path in (BOARD, HARDWARE, SERVICES):
        dest = top / path
        if dest.exists() or dest.is_symlink() or not dest.resolve().is_relative_to(top):
            raise ValueError(f"Need a fresh destination for {dest}")
    if key and (key.suffix != ".pub" or b"PRIVATE KEY" in key.read_bytes()
                or len(key.read_text().split()[0]) != 700):
        raise ValueError("Expected a public adbkey.pub")
    with TemporaryDirectory(dir=top, prefix=".ps4-source-") as td:
        tmp = Path(td)
        for path in (BOARD, HARDWARE):
            files = subprocess.check_output(
                ["git", "ls-files", "-z", "--", path], cwd=REPO).decode().split("\0")
            for name in filter(None, files):
                rel = Path(name)
                if rel.is_relative_to(BOARD / "ruby/services") or rel == BOARD / "ruby/bootanimation.sha256":
                    continue
                if rel.is_relative_to(BOARD / "ruby/inputs") and rel.name != ".gitignore":
                    continue
                (tmp / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(REPO / rel, tmp / rel)
        base = tmp / BOARD / "ruby"
        for lock in ("17068098.sha256", "17068098-libraries.sha256"):
            for line in (base / lock).read_text().splitlines():
                expected, name = line.split()
                part, rest = name.split("/", 1)
                source = ruby / (part + "_a") / (name if part == "system" else rest)
                dest = base / "inputs" / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, dest)
                with dest.open("rb") as stream:
                    if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
                        raise ValueError(f"Wrong Ruby build for {name}")
        subprocess.run([sys.executable, "-B", REPO / "tools/stage_ruby_services.py",
                        ruby, host, tmp / SERVICES], check=True)
        if key:
            shutil.copyfile(key, tmp / BOARD / "adbkey.pub")
        for path in (BOARD, HARDWARE, SERVICES):
            (top / path).parent.mkdir(parents=True, exist_ok=True)
            (tmp / path).rename(top / path)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("top", type=Path)
    p.add_argument("ruby", type=Path, help="Ruby 17068098 tree containing system_a, system_ext_a, product_a")
    p.add_argument("--host", type=Path, help="Android host bin with deapexer, debugfs_static and fsck.erofs")
    p.add_argument("--adb-public-key", type=Path)
    args = p.parse_args()
    stage(args.top.resolve(strict=True), args.ruby.resolve(strict=True),
          args.host.resolve(strict=True) if args.host else "-", args.adb_public_key)
