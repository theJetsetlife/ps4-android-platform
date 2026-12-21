#!/usr/bin/env python3
"""Check the Android source pins and replay the Product 35 project changes."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
MANIFEST = "0f75e1b6c1a74142563cebbc254004c984893892"


def git(root, *args):
    return subprocess.check_output(["git", "-C", root, *args], text=True).strip()


def check(top):
    manifest = top / ".repo/manifests"
    if git(manifest, "rev-parse", "HEAD") != MANIFEST or (
            manifest / "default.xml").read_bytes() != (HERE / "default.xml").read_bytes():
        raise ValueError("Wrong manifest, use manifest.sh and a new repo client")
    projects = set((top / ".repo/project.list").read_text().splitlines())
    wanted = {}
    for node in ET.parse(HERE / "default.xml").findall("project"):
        if "notdefault" not in node.get("groups", "").split(","):
            wanted[node.get("path", node.get("name"))] = node.attrib["revision"]
    if projects != set(wanted):
        raise ValueError(f"Unexpected project selection: {sorted(projects ^ set(wanted))}")
    for path, revision in wanted.items():
        if git(top / path, "rev-parse", "HEAD") != revision:
            raise ValueError(f"{path}: expected {revision}")
    print(f"Checked {len(wanted)} Android revisions", flush=True)
    return wanted


def replay(top, apply):
    wanted = check(top)
    jobs = []
    for line in (HERE / "projects.lock").read_text().splitlines():
        path, rev, tree, sha, name = line.split()
        patch = HERE / "aosp" / name
        if wanted[path] != rev or hashlib.sha256(patch.read_bytes()).hexdigest() != sha:
            raise ValueError(f"Pin mismatch: {path}")
        project = top / path
        if git(project, "status", "--porcelain", "--untracked-files=normal"):
            raise ValueError(f"{path}: use a clean checkout")
        git(project, "apply", "--index", "--check", "--whitespace=nowarn", str(patch))
        jobs.append((project, tree, patch))
    if apply:
        for project, tree, patch in jobs:
            git(project, "apply", "--index", "--whitespace=nowarn", str(patch))
            if git(project, "write-tree") != tree:
                raise ValueError(f"Tree mismatch: {project}")
    print(f"{'Applied' if apply else 'Checked'} {len(jobs)} Android project patches")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("top", type=Path)
    parser.add_argument("--apply", action="store_true", help="stage patches in clean Android projects")
    options = parser.parse_args()
    replay(options.top.resolve(strict=True), options.apply)
