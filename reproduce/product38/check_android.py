#!/usr/bin/env python3
"""Rebuild every patched Android project from its pinned commit and this repository.

Works on temporary Git indexes: the checkout, its index and its object store
stay untouched. The resulting trees are compared with projects.lock next to
this file. --compare also reports files in the checkout that differ from them.
"""
import argparse
import lzma
from collections import OrderedDict
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
BASE = REPO / "reproduce/product35"
ANDROID = REPO / "patches/android17"
TRANSLATOR = "frameworks/libs/binary_translation"
IMPORT = HERE / "arm64-translator.patch.xz"
LOCK = HERE / "projects.lock"


def series():
    """Project path -> patches, in the order in which build.sh applies them."""
    out = OrderedDict()
    for line in (BASE / "projects.lock").read_text().splitlines():
        path, _, _, _, name = line.split()
        out[path] = [BASE / "aosp" / name]
    out["frameworks/base"].append(ANDROID / "ruby-36-desktop.patch")
    out[TRANSLATOR] = [IMPORT]
    calls = re.findall(r'^apply_patch\s+(\S+)\s+"\$android/([^"]+)"',
                       (HERE / "apply.sh").read_text(), re.M)
    for path, name in calls:
        out.setdefault(path, []).append(ANDROID / name)
    return out


def rebuild(project, revision, patches, tmp):
    common = subprocess.check_output(
        ["git", "-C", project, "rev-parse", "--path-format=absolute", "--git-common-dir"],
        text=True).strip()
    env = dict(os.environ, GIT_INDEX_FILE=f"{tmp}/index", GIT_OBJECT_DIRECTORY=tmp,
               GIT_ALTERNATE_OBJECT_DIRECTORIES=str(Path(common) / "objects"),
               GIT_NO_LAZY_FETCH="1", GIT_OPTIONAL_LOCKS="0")

    def git(*args):
        run = subprocess.run(["git", "-C", project, *args], env=env, text=True,
                             capture_output=True)
        if run.returncode:
            raise ValueError(f"{project}: git {args[0]} {Path(args[-1]).name}: {run.stderr[-600:]}")
        return run.stdout

    git("read-tree", revision)
    for patch in patches:
        if patch.suffix == ".xz":
            plain = Path(tmp) / patch.stem
            plain.write_bytes(lzma.decompress(patch.read_bytes()))
            patch = plain
        git("apply", "--cached", "--whitespace=nowarn", str(patch))
    return git("write-tree").strip(), git


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("aosp", type=Path)
    parser.add_argument("--compare", action="store_true",
                        help="also list files in the checkout that differ from the rebuilt trees")
    parser.add_argument("--write-lock", action="store_true", help="record the trees in projects.lock")
    args = parser.parse_args()
    top = args.aosp.resolve(strict=True)
    pins = {p.get("path", p.get("name")): p.attrib["revision"]
            for p in ET.parse(BASE / "default.xml").findall("project")}
    locked = dict(line.split() for line in LOCK.read_text().splitlines()) if LOCK.exists() else {}
    trees, bad = {}, 0
    for path, patches in sorted(series().items()):
        with tempfile.TemporaryDirectory() as tmp:
            try:
                tree, git = rebuild(top / path, pins[path], patches, tmp)
            except ValueError as error:
                print(f"FAILED {error}")
                bad += 1
                continue
            trees[path] = tree
            if not args.write_lock and locked.get(path) != tree:
                print(f"WRONG TREE {path}: {tree}, expected {locked.get(path)}")
                bad += 1
            if args.compare:
                changed = git("diff", "--name-status").splitlines()
                extra = [name for name in git("ls-files", "--others", "--exclude-standard").splitlines()
                         if "__pycache__/" not in name]
                for line in changed:
                    print(f"DIFFERS {path}: {line}")
                for name in extra:
                    print(f"NOT IN THE REPOSITORY {path}: {name}")
                bad += len(changed) + len(extra)
    if args.write_lock and not bad:
        LOCK.write_text("".join(f"{path} {tree}\n" for path, tree in sorted(trees.items())))
    print(f"{len(trees)} projects rebuilt, {bad} problems")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
