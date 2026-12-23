"""Validate replay inputs and optionally reconstruct patched trees off the live index."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent
BASE = ROOT / "product35"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_tree(repo, revision, steps):
    # Neither source files nor the checkout's own object store or index are updated.
    with tempfile.TemporaryDirectory() as tmp:
        cmd = ["git", "-C", repo]
        objects = subprocess.check_output(cmd + ["rev-parse", "--path-format=absolute",
                                                  "--git-path", "objects"], text=True).strip()
        env = dict(os.environ, GIT_INDEX_FILE=tmp + "/index", GIT_OBJECT_DIRECTORY=tmp,
                   GIT_ALTERNATE_OBJECT_DIRECTORIES=objects, GIT_NO_LAZY_FETCH="1")

        def git(*args):
            return subprocess.check_output(cmd + list(args), env=env, text=True).strip()

        git("read-tree", revision)
        for patch, tree in steps:
            git("apply", "--cached", "--whitespace=nowarn", patch)
            require(git("write-tree") == tree, f"Unexpected tree after {patch}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--aosp", type=Path, help="existing pinned Android source")
    parser.add_argument("--ack", type=Path, help="kernel/common repository with pinned base")
    args = parser.parse_args()
    for entry in (ROOT / "inputs.sha256").read_text().splitlines():
        digest, name = entry.split()
        require(hashlib.sha256((ROOT.parent / name).read_bytes()).hexdigest() == digest, name)
    for entry in (ROOT / "product38/patches.sha256").read_text().splitlines():
        digest, name = entry.split()
        require(hashlib.sha256((ROOT.parent / name).read_bytes()).hexdigest() == digest, name)
    ruby = ROOT.parent / "device/sony/ps4/ruby"
    digest, name = (ruby / "bootanimation.sha256").read_text().split()
    require(hashlib.sha256((ruby / name).read_bytes()).hexdigest() == digest, name)
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([BASE / "manifest.sh", Path(tmp) / "manifest"], check=True)
    wanted = {p.get("path", p.get("name")): p.attrib["revision"]
              for p in ET.parse(BASE / "default.xml").findall("project")
              if "notdefault" not in p.get("groups", "").split(",")}
    require(len(wanted) == 1084, "Unexpected manifest size")
    if args.aosp:
        from product35.apply import check
        check(args.aosp.resolve(strict=True))
    seen = set()
    for line in (BASE / "projects.lock").read_text().splitlines():
        path, rev, tree, sha, name = line.split()
        patch = BASE / "aosp" / name
        require(path not in seen and rev == wanted[path], path)
        require(hashlib.sha256(patch.read_bytes()).hexdigest() == sha, name)
        seen.add(path)
        steps = [(patch, tree)]
        if path == "frameworks/base":
            android = ROOT.parent / "patches/android17"
            steps += [(android / "ruby-36-desktop.patch", "0d577d1144e250347421b261dcbbf29ec694943d"),
                      (android / "ruby-37-launch.patch", "e84cf6721948e840c5a832006cbf0cfb87cbdf76")]
        if args.aosp:
            check_tree(args.aosp / path, rev, steps)
    require(len(seen) == 21 and "frameworks/base" in seen, "Unexpected patch set")
    print("Manifest and 21 patch checksums verified")
    if args.aosp:
        print("Android patch trees verified through the Product 37 candidate")
    if args.ack:
        diag = ROOT.parent / "patches/kernel/diagnostic"
        with tempfile.TemporaryDirectory() as tmp:
            combined = Path(tmp) / "diagnostic.patch"
            combined.write_bytes(b"".join((diag / f"ack-6.18.21-{name}.patch").read_bytes()
                                          for name in ("netconsole-before-amdgpu", "ps4-flip-latch")))
            check_tree(args.ack, "3938c8d97142d5cf31543aa96f864a2cf832dda0", [
                (BASE / "ack-ps4.patch", "83c88e870de662d7077ecf9c09f034b536090c0f"),
                (combined, "49dd109f08197dc6b75d80de6138c10c38f09c6a")])
        print("ACK patch trees verified")


if __name__ == "__main__":
    main()
