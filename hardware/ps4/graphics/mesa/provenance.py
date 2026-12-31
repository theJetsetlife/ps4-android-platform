"""Check the pinned Android graphics sources used by the PS4 build."""
import argparse
import json
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

MANIFEST = "0f75e1b6c1a74142563cebbc254004c984893892"
MESA = "875160ed32cc5bc32777fa04870a0a57ed38c987"
MESA_PS4_PATCH = Path(__file__).resolve().parent / "patches/ps4-mesa-android17-875160.patch"
REPO_ROOT = Path(__file__).resolve().parents[4]
# Product 38 applies these fixes to the same pinned Mesa checkout. Several
# hunks overlap the older PS4 overlay, so replay the stack with Git's
# three-way machinery and compare the resulting merged tree.
MESA_PRODUCT38_PATCHES = (
    MESA_PS4_PATCH,
    REPO_ROOT / "patches/android17/mesa3d-ps4-liverpool-gcn2-fixes.patch",
    REPO_ROOT / "patches/android17/mesa3d-ps4-radv-vram-heap.patch",
    REPO_ROOT / "patches/android17/mesa3d-radeonsi-utrace-fini-null.patch",
    REPO_ROOT / "patches/android17/mesa3d-radv-astc-bc3.patch",
    REPO_ROOT / "patches/android17/mesa3d-radv-android-imports.patch",
)
MINIGBM = "ce79bbee67b3e2ea7abb110e1415e9ceceaa6471"
MINIGBM_PS4_PATCH = MESA_PS4_PATCH.with_name("ps4-minigbm-android17-ce79bb.patch")
# The five libraries build.sh stages and Android.mk installs.
ARTIFACTS = ("libgallium_dri.so", "libEGL_mesa.so", "libGLESv1_CM_mesa.so",
             "libGLESv2_mesa.so", "vulkan.radeon.so")
SOURCE_KEYS = ("manifest", "mesa", "mesa_ps4_patch_sha256", "mesa_product38_patch_stack_sha256",
               "minigbm", "minigbm_ps4_patch_sha256")

# Ignore filesystem monitors and caches that can hide working-tree changes,
# and the user's global attributes, whose clean filters can rewrite them.
GIT = ["git", "-c", "core.fsmonitor=false", "-c", "core.untrackedCache=false",
       "-c", "core.attributesFile=/dev/null"]
# Pin every option that changes patch text so user or system Git
# configuration (external drivers, prefixes, algorithms, abbreviation)
# cannot change the comparison.
DIFF = GIT + [
    "-c", "core.quotePath=true", "-c", "diff.suppressBlankEmpty=true",
    "diff", "--no-ext-diff", "--no-textconv", "--no-color", "--no-renames", "--no-relative",
    "--full-index", "--binary", "--diff-algorithm=myers", "--indent-heuristic",
    "--inter-hunk-context=0", "--src-prefix=a/", "--dst-prefix=b/", "-O/dev/null",
]


def output(directory, *args):
    return subprocess.check_output(args, cwd=directory, text=True).strip()


def check_head(directory, expected):
    actual = output(directory, "git", "rev-parse", "HEAD")
    if actual != expected:
        raise SystemExit(f"{directory}: expected {expected}, got {actual}")
    return actual


def without_index_lines(patch):
    """Drop abbreviated or full blob IDs. The hunks against the pinned HEAD
    fully determine the post-image, so this keeps the comparison exact while
    making it independent of core.abbrev."""
    return b"".join(line for line in patch.splitlines(keepends=True)
                    if not line.startswith(b"index "))


def hidden_index_entries(directory):
    """Paths whose working-tree changes git status and git diff would skip."""
    listing = subprocess.check_output(GIT + ["ls-files", "-v", "-z"], cwd=directory)
    entries = (entry.decode(errors="replace") for entry in listing.split(b"\0") if entry)
    # Lower-case tags are assume-unchanged entries; S is skip-worktree.
    return [entry[2:] for entry in entries if entry[0].islower() or entry[0] == "S"]


def local_attributes(directory):
    """Return the repository-local attributes file if it has any rules.

    core.attributesFile only covers the global file. $GIT_DIR/info/attributes
    is untracked and can assign a clean filter that hides working-tree edits.
    """
    path = Path(subprocess.check_output(
        GIT + ["rev-parse", "--path-format=absolute", "--git-path", "info/attributes"],
        cwd=directory, text=True).strip())
    try:
        rules = [line for line in path.read_text(errors="replace").splitlines()
                 if line.strip() and not line.lstrip().startswith("#")]
    except FileNotFoundError:
        return None
    return path if rules else None


def worktree_status(directory):
    """Return (code, path) for every changed, untracked or ignored path."""
    listing = subprocess.check_output(
        GIT + ["status", "--porcelain=v1", "-z", "--no-renames",
               "--untracked-files=all", "--ignored"], cwd=directory)
    return [(entry[:2].decode(), entry[3:].decode(errors="replace"))
            for entry in listing.split(b"\0") if entry]


def harmless_ignored(path):
    # Mesa's Meson generators import Python modules from the source tree.
    parts = Path(path).parts
    return "__pycache__" in parts and path.endswith(".pyc")


def check_overlay(directory, patch, *, apply_args, context, added=(), apply=True):
    """Apply patch once to a clean pinned checkout, then require exactly that overlay.

    With apply=False a clean checkout is rejected instead of patched, so a
    recheck after the build cannot hide an overlay removed during it.
    """
    label = patch.name
    hidden = hidden_index_entries(directory)
    if hidden:
        raise SystemExit(f"{directory}: assume-unchanged or skip-worktree entries hide "
                         f"changes ({', '.join(hidden[:5])}); clear them before {label}")
    attributes = local_attributes(directory)
    if attributes:
        raise SystemExit(f"{directory}: {attributes} can hide changes; "
                         f"remove its rules before {label}")
    status = worktree_status(directory)
    ignored = sorted(path for code, path in status if code == "!!" and not harmless_ignored(path))
    if ignored:
        raise SystemExit(f"{directory}: ignored files may enter the build "
                         f"({', '.join(ignored[:5])}); expected only the {label} overlay")
    if apply and not any(code != "!!" for code, _ in status):
        subprocess.run(GIT + ["apply", *apply_args, str(patch)], cwd=directory, check=True)
        status = worktree_status(directory)
    # New overlay files may be untracked or staged; nothing else may be new.
    new = sorted(path for code, path in status
                 if code == "??" or (code[0] == "A" and path in added))
    if new != sorted(added):
        raise SystemExit(f"{directory}: expected only the {label} overlay")
    for name in added:
        path = directory / name
        if path.is_symlink() or not path.is_file():
            raise SystemExit(f"{directory}: expected only the {label} overlay")

    # git diff HEAD omits the new sources created by git apply. Include them
    # without adding anything to the user's index or changing its staging.
    flags = DIFF + [f"--unified={context}"]
    actual = subprocess.check_output(
        flags + ["HEAD", "--", ".", *(f":(exclude){name}" for name in added)], cwd=directory)
    for name in added:
        result = subprocess.run(flags + ["--no-index", "/dev/null", name],
                                cwd=directory, stdout=subprocess.PIPE)
        if result.returncode != 1:
            raise SystemExit(f"{directory}: expected only the {label} overlay")
        actual += result.stdout
    expected = patch.read_bytes()
    if not actual or without_index_lines(actual) != without_index_lines(expected):
        raise SystemExit(f"{directory}: expected only the {label} overlay")
    return hashlib.sha256(expected).hexdigest()


def patch_stack_digest(patches):
    digest = hashlib.sha256()
    for patch in patches:
        digest.update(patch.name.encode())
        digest.update(b"\0")
        digest.update(patch.read_bytes())
    return digest.hexdigest()


def expected_patch_stack(directory, patches):
    """Replay a patch stack on a temporary worktree and return its exact diff."""
    with tempfile.TemporaryDirectory(prefix=".ps4-mesa-stack-", dir=directory.parent) as temporary:
        subprocess.run(GIT + ["worktree", "add", "--detach", "--quiet", temporary, MESA],
                       cwd=directory, check=True)
        try:
            for patch in patches:
                subprocess.run(GIT + ["apply", "--3way", str(patch)],
                               cwd=temporary, check=True)
            return subprocess.check_output(DIFF + ["HEAD", "--", "."], cwd=temporary)
        finally:
            subprocess.run(GIT + ["worktree", "remove", "--force", temporary],
                           cwd=directory, check=True)


def check_overlay_stack(directory, patches, *, apply=True):
    """Apply and verify a merged, reproducible overlay stack."""
    hidden = hidden_index_entries(directory)
    if hidden:
        raise SystemExit(f"{directory}: assume-unchanged or skip-worktree entries hide "
                         f"changes ({', '.join(hidden[:5])}); clear them before the overlay stack")
    attributes = local_attributes(directory)
    if attributes:
        raise SystemExit(f"{directory}: {attributes} can hide changes; remove its rules "
                         "before the overlay stack")
    status = worktree_status(directory)
    ignored = sorted(path for code, path in status if code == "!!" and not harmless_ignored(path))
    if ignored:
        raise SystemExit(f"{directory}: ignored files may enter the build "
                         f"({', '.join(ignored[:5])}); expected only the overlay stack")
    if apply and not any(code != "!!" for code, _ in status):
        for patch in patches:
            subprocess.run(GIT + ["apply", "--3way", str(patch)], cwd=directory, check=True)
        status = worktree_status(directory)
    new = sorted(path for code, path in status if code == "??" or code[0] == "A")
    if new:
        raise SystemExit(f"{directory}: unexpected new files ({', '.join(new[:5])})")
    actual = subprocess.check_output(DIFF + ["HEAD", "--", "."], cwd=directory)
    expected = expected_patch_stack(directory, patches)
    if not actual or without_index_lines(actual) != without_index_lines(expected):
        raise SystemExit(f"{directory}: expected only the Product 38 Mesa overlay stack")
    return patch_stack_digest(patches)


def minigbm_sources(top, root, apply=True):
    projects = root.findall("./project[@path='external/minigbm']")
    if len(projects) != 1 or projects[0].get("revision") != MINIGBM:
        raise SystemExit(f"Effective manifest must pin external/minigbm to {MINIGBM}")
    directory = top / "external/minigbm"
    check_head(directory, MINIGBM)
    # Apply zero-context hunks only to the exact, untouched base.
    digest = check_overlay(directory, MINIGBM_PS4_PATCH, context=0, added=("dri_gbm.c",),
                           apply_args=("--unidiff-zero", "--whitespace=error"), apply=apply)
    return {"minigbm": MINIGBM, "minigbm_ps4_patch_sha256": digest}


def mesa_sources(top, root, apply=True):
    projects = root.findall("./project[@path='external/mesa3d']")
    if len(projects) != 1 or projects[0].get("revision") != MESA:
        raise SystemExit(f"Effective manifest must pin external/mesa3d to {MESA}")
    directory = top / "external/mesa3d"
    check_head(directory, MESA)
    stack_digest = check_overlay_stack(directory, MESA_PRODUCT38_PATCHES, apply=apply)
    return {"mesa": MESA,
            "mesa_ps4_patch_sha256": hashlib.sha256(MESA_PS4_PATCH.read_bytes()).hexdigest(),
            "mesa_product38_patch_stack_sha256": stack_digest}


def sources(top, apply=True):
    """Check every pinned graphics source the product consumes.

    The product always installs the minigbm allocator and mapper, so the
    minigbm overlay is checked on every run, not only when its targets are
    named on the build.sh command line.
    """
    manifest_dir = top / ".repo/manifests"
    manifest = check_head(manifest_dir, MANIFEST)
    if output(manifest_dir, *GIT, "status", "--porcelain", "--untracked-files=all"):
        raise SystemExit(f"{manifest_dir}: local changes to the pinned manifest")
    # Without -r: check what repo requests, independently of the local HEAD.
    root = ET.fromstring(output(top, "repo", "manifest"))
    return {"manifest": manifest, **mesa_sources(top, root, apply),
            **minigbm_sources(top, root, apply)}


def option_value(options, name, kind):
    values = [o["value"] for o in options if o["name"] == name]
    if len(values) != 1 or type(values[0]) is not kind:
        raise SystemExit(f"Expected one {kind.__name__} {name} Meson option")
    return values[0]


def strict_value(options):
    return option_value(options, "android-strict", bool)


def gbm_value(options):
    # minigbm registers tiled DRI scanout combinations once libgbm_mesa.so
    # exists, but PS4 Composer imports only linear single-plane buffers.
    # See patches/README.md#minigbm before enabling GBM.
    value = option_value(options, "gbm", str)
    if value != "disabled":
        raise SystemExit("Meson must keep gbm=disabled: PS4 Composer imports only "
                         "linear scanout buffers (see patches/README.md#minigbm)")
    return value


def check_mapper(commands, top):
    expected = (top / "external/mesa3d/src/util/u_gralloc/u_gralloc_imapper5_api.cpp").resolve()
    for command in commands:
        source = Path(command["file"])
        if source.name == expected.name and (Path(command["directory"]) / source).resolve() == expected:
            return
    raise SystemExit("Missing Mesa mapper 5 compile command. Check Android ui dependency.")


def artifact_digests(prebuilts):
    present = sorted(p.name for p in prebuilts.iterdir()) if prebuilts.is_dir() else []
    if present != sorted(ARTIFACTS):
        raise SystemExit(f"{prebuilts}: expected exactly {', '.join(sorted(ARTIFACTS))}")
    for name in ARTIFACTS:
        if (prebuilts / name).is_symlink():
            raise SystemExit(f"{prebuilts / name}: staged library must be a regular file")
    return {name: hashlib.sha256((prebuilts / name).read_bytes()).hexdigest()
            for name in ARTIFACTS}


def finalize(top, work):
    """Bind the staged libraries to the source record after a successful build."""
    pending = work / "configuration.pending.json"
    try:
        record = json.loads(pending.read_text())
    except FileNotFoundError:
        raise SystemExit(f"{pending}: no configured Mesa build to record") from None
    # The sources must not have changed while Meson compiled them. Never
    # reapply here: an overlay removed during the build must fail.
    current = sources(top, apply=False)
    if any(record.get(key) != current[key] for key in SOURCE_KEYS):
        raise SystemExit("Graphics sources changed during the Mesa build")
    record["artifacts"] = artifact_digests(work / "prebuilts")
    final = work / "configuration.json"
    temporary = final.with_name(final.name + ".tmp")
    temporary.write_text(json.dumps(record, indent=2) + "\n")
    os.replace(temporary, final)
    pending.unlink()
    return record


def verify(work):
    """Fail when the staged Mesa libraries are stale or unrecorded.

    This needs no source checkout: it compares the staged libraries with the
    record written by a completed build.sh run, and that record with the
    revisions and overlays this script currently pins.
    """
    try:
        record = json.loads((work / "configuration.json").read_text())
    except FileNotFoundError:
        raise SystemExit(f"{work}: no completed Mesa build record; run build.sh") from None
    expected = {
        "manifest": MANIFEST, "mesa": MESA, "minigbm": MINIGBM,
        "mesa_ps4_patch_sha256": hashlib.sha256(MESA_PS4_PATCH.read_bytes()).hexdigest(),
        "mesa_product38_patch_stack_sha256": patch_stack_digest(MESA_PRODUCT38_PATCHES),
        "minigbm_ps4_patch_sha256": hashlib.sha256(MINIGBM_PS4_PATCH.read_bytes()).hexdigest(),
    }
    stale = sorted(key for key, value in expected.items() if record.get(key) != value)
    if stale:
        raise SystemExit(f"{work}: Mesa build record does not match current pins ({', '.join(stale)})")
    if (record.get("android-strict") is not True or record.get("gbm") != "disabled"
            or record.get("mapper5_source_configured") is not True):
        raise SystemExit(f"{work}: Mesa build record lacks the required Meson options")
    if record.get("artifacts") != artifact_digests(work / "prebuilts"):
        raise SystemExit(f"{work}: staged Mesa libraries differ from the build record")
    return record


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("top", type=Path, nargs="?")
    parser.add_argument("configuration", nargs="?", type=Path)
    # Accepted for compatibility. The minigbm overlay is now always checked.
    parser.add_argument("--minigbm", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--finalize", type=Path, metavar="WORK",
                        help="record the staged library digests after a successful build")
    parser.add_argument("--verify", type=Path, metavar="WORK",
                        help="check staged libraries against the completed build record")
    args = parser.parse_args()
    if args.verify:
        if args.top or args.configuration or args.finalize:
            parser.error("--verify takes only the Mesa work directory")
        print(json.dumps(verify(args.verify)))
        sys.exit(0)
    if not args.top:
        parser.error("the Android build top is required")
    if args.finalize:
        if args.configuration:
            parser.error("--finalize does not take a configuration path")
        print(json.dumps(finalize(args.top, args.finalize)))
        sys.exit(0)
    record = sources(args.top)
    if args.configuration:
        options = json.load(sys.stdin)
        record["android-strict"] = strict_value(options)
        if not record["android-strict"]:
            raise SystemExit("Meson reported android-strict=false despite strict setup")
        record["gbm"] = gbm_value(options)
        work = args.configuration.parent
        with (work / "mesa/compile_commands.json").open() as commands:
            check_mapper(json.load(commands), args.top)
        record["mapper5_source_configured"] = True
        args.configuration.write_text(json.dumps(record, indent=2) + "\n")
    print(json.dumps(record))
