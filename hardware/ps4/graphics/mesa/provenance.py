"""Check the pinned Android graphics sources used by the PS4 build."""
import argparse
import json
import hashlib
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

MANIFEST = "0f75e1b6c1a74142563cebbc254004c984893892"
MESA = "875160ed32cc5bc32777fa04870a0a57ed38c987"
MESA_PS4_PATCH = Path(__file__).resolve().parent / "patches/ps4-mesa-android17-875160.patch"
MINIGBM = "ce79bbee67b3e2ea7abb110e1415e9ceceaa6471"
MINIGBM_PS4_PATCH = MESA_PS4_PATCH.with_name("ps4-minigbm-android17-ce79bb.patch")


def output(directory, *args):
    return subprocess.check_output(args, cwd=directory, text=True).strip()


def check_head(directory, expected):
    actual = output(directory, "git", "rev-parse", "HEAD")
    if actual != expected:
        raise SystemExit(f"{directory}: expected {expected}, got {actual}")
    return actual


def minigbm_sources(top, root):
    projects = root.findall("./project[@path='external/minigbm']")
    if len(projects) != 1 or projects[0].get("revision") != MINIGBM:
        raise SystemExit(f"Effective manifest must pin external/minigbm to {MINIGBM}")
    directory = top / "external/minigbm"
    check_head(directory, MINIGBM)
    expected = MINIGBM_PS4_PATCH.read_bytes()
    # Apply zero-context hunks only to the exact, untouched base.
    if not output(directory, "git", "status", "--porcelain", "--untracked-files=all"):
        subprocess.run(["git", "apply", "--unidiff-zero", "--whitespace=error",
                        str(MINIGBM_PS4_PATCH)], cwd=directory, check=True)

    # git diff HEAD omits the new source created by git apply. Include it
    # without adding anything to the user's index or changing its staging.
    extra = output(directory, "git", "ls-files", "--others", "--exclude-standard")
    added_file = directory / "dri_gbm.c"
    if extra not in ("", "dri_gbm.c") or added_file.is_symlink() or not added_file.is_file():
        raise SystemExit(f"{directory}: expected only the pinned PS4 minigbm overlay")
    flags = ["git", "diff", "--binary", "--full-index", "--unified=0", "--no-color"]
    tracked = subprocess.check_output(flags + ["HEAD", "--", ".", ":(exclude)dri_gbm.c"],
                                      cwd=directory)
    added = subprocess.run(flags + ["--no-index", "/dev/null", "dri_gbm.c"],
                           cwd=directory, stdout=subprocess.PIPE)
    if added.returncode != 1 or tracked + added.stdout != expected:
        raise SystemExit(f"{directory}: expected only the pinned PS4 minigbm overlay")
    return {"minigbm": MINIGBM, "minigbm_ps4_patch_sha256": hashlib.sha256(expected).hexdigest()}


def sources(top, *, minigbm=False):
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
    allocator = minigbm_sources(top, root) if minigbm else {}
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
        **allocator,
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("top", type=Path)
    parser.add_argument("configuration", nargs="?", type=Path)
    parser.add_argument("--minigbm", action="store_true")
    args = parser.parse_args()
    record = sources(args.top, minigbm=args.minigbm)
    if args.configuration:
        record["android-strict"] = strict_value(json.load(sys.stdin))
        if not record["android-strict"]:
            raise SystemExit("Meson reported android-strict=false despite strict setup")
        work = args.configuration.parent
        with (work / "mesa/compile_commands.json").open() as commands:
            check_mapper(json.load(commands), args.top)
        record["mapper5_source_configured"] = True
        args.configuration.write_text(json.dumps(record, indent=2) + "\n")
    print(json.dumps(record))
