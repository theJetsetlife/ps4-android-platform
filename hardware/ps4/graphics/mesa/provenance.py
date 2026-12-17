"""Check the effective repo manifest and the Mesa tree used by the PS4 build."""
import json
import hashlib
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

MANIFEST = "0f75e1b6c1a74142563cebbc254004c984893892"
MESA = "875160ed32cc5bc32777fa04870a0a57ed38c987"
MESA_PS4_PATCH = Path(__file__).resolve().parent / "patches/ps4-mesa-android17-875160.patch"


def output(directory, *args):
    return subprocess.check_output(args, cwd=directory, text=True).strip()


def check_head(directory, expected):
    actual = output(directory, "git", "rev-parse", "HEAD")
    if actual != expected:
        raise SystemExit(f"{directory}: expected {expected}, got {actual}")
    return actual


def sources(top):
    manifest_dir = top / ".repo/manifests"
    manifest = check_head(manifest_dir, MANIFEST)
    if output(manifest_dir, "git", "status", "--porcelain", "--untracked-files=all"):
        raise SystemExit(f"{manifest_dir}: local changes to the pinned manifest")
    # Without -r: check what repo requests, independently of the local HEAD.
    root = ET.fromstring(output(top, "repo", "manifest"))
    projects = root.findall("./project[@path='external/mesa3d']")
    if len(projects) != 1 or projects[0].get("revision") != MESA:
        raise SystemExit(f"Effective manifest must pin external/mesa3d to {MESA}")
    mesa_dir = top / "external/mesa3d"
    mesa = check_head(mesa_dir, MESA)
    expected = MESA_PS4_PATCH.read_bytes()
    status = output(mesa_dir, "git", "status", "--porcelain", "--untracked-files=all")
    if not status:
        subprocess.run(["git", "apply", str(MESA_PS4_PATCH)], cwd=mesa_dir, check=True)
        status = output(mesa_dir, "git", "status", "--porcelain", "--untracked-files=all")
    actual = subprocess.check_output(
        ["git", "diff", "--binary", "HEAD"], cwd=mesa_dir
    )
    if not status or "?? " in status or actual != expected:
        raise SystemExit(f"{mesa_dir}: expected only the pinned PS4 Mesa overlay")
    return {
        "manifest": manifest,
        "mesa": mesa,
        "mesa_ps4_patch_sha256": hashlib.sha256(expected).hexdigest(),
    }


def strict_value(options):
    values = [o["value"] for o in options if o["name"] == "android-strict"]
    if len(values) != 1 or type(values[0]) is not bool:
        raise SystemExit("Expected one boolean android-strict Meson option")
    return values[0]


def check_mapper(commands, top):
    expected = (top / "external/mesa3d/src/util/u_gralloc/u_gralloc_imapper5_api.cpp").resolve()
    for command in commands:
        source = Path(command["file"])
        if source.name == expected.name and (Path(command["directory"]) / source).resolve() == expected:
            return
    raise SystemExit("Missing Mesa mapper 5 compile command. Check Android ui dependency.")


if __name__ == "__main__":
    record = sources(Path(sys.argv[1]))
    if len(sys.argv) > 2:
        record["android-strict"] = strict_value(json.load(sys.stdin))
        if not record["android-strict"]:
            raise SystemExit("Meson reported android-strict=false despite strict setup")
        work = Path(sys.argv[2]).parent
        with (work / "mesa/compile_commands.json").open() as commands:
            check_mapper(json.load(commands), Path(sys.argv[1]))
        record["mapper5_source_configured"] = True
        Path(sys.argv[2]).write_text(json.dumps(record, indent=2) + "\n")
    print(json.dumps(record))
