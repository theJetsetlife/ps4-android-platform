#!/usr/bin/env python3
"""Stage Ruby 17068098 preinstalled apps and their configuration for the PS4 build.

Reads an extracted Ruby tree (product/ and system_ext/ from fsck.erofs
--extract), copies the apps listed in device/sony/ps4/ruby/apps/apps.txt and
the files mapped in files.txt into a new destination directory, and writes an
Android.bp of android_app_import modules plus apps.mk for the product.
APKs mapped in files.txt (overlays, which android_app_import cannot install
under overlay/) become presigned BUILD_PREBUILT modules in Android.mk; the
build refuses APKs in PRODUCT_COPY_FILES.

The APKs keep their Google signatures (preprocessed imports). Every input is
pinned in 17068098-apps.sha256; --lock (re)writes that file from the tree.
"""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import subprocess

CONFIG = Path(__file__).resolve().parents[1] / "device/sony/ps4/ruby/apps"
LOCK = CONFIG / "17068098-apps.sha256"
PARTS = ("product", "system_ext", "vendor")
OVERRIDES = {
    "LatinIMEGoogleDesktopPrebuilt": ["LatinIME"],
}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def entries(name):
    lines = (CONFIG / name).read_text().splitlines()
    return [line.split() for line in lines if line.strip() and not line.startswith("#")]


def find_app(tree, name):
    hits = [tree / part / kind / name for part in PARTS for kind in ("app", "priv-app")
            if (tree / part / kind / name).is_dir()]
    if len(hits) != 1:
        raise ValueError(f"{name}: expected one app directory, found {hits}")
    apks = sorted(hits[0].glob("*.apk"))
    if len(apks) != 1:
        raise ValueError(f"{name}: expected one APK, found {apks}")
    return apks[0]


def libraries(aapt2, apk):
    out = subprocess.run([aapt2, "dump", "badging", apk], check=True,
                         capture_output=True, text=True).stdout
    required = re.findall(r"^uses-library:'([^']+)'", out, re.M)
    optional = re.findall(r"^uses-library-not-required:'([^']+)'", out, re.M)
    return required, optional


def platform_shared_user(aapt2, apk):
    """The android.uid.* shared user an APK asks for, or None."""
    out = subprocess.run([aapt2, "dump", "xmltree", "--file", "AndroidManifest.xml", apk],
                         check=True, capture_output=True, text=True).stdout
    m = re.search(r'sharedUserId\([^)]*\)="(android\.uid\.[^"]+)"', out)
    return m.group(1) if m else None


def inputs(tree):
    """Relative Ruby paths of every staged input."""
    paths = []
    for (name,) in entries("apps.txt"):
        paths.append(find_app(tree, name).relative_to(tree))
    for source, _ in entries("files.txt"):
        paths.append(Path(source))
    return paths


def write_lock(tree):
    lines = [f"{digest(tree / p)}  {p}" for p in inputs(tree)]
    LOCK.write_text("\n".join(lines) + "\n")
    print(f"{LOCK}: {len(lines)} inputs")


def stage(tree, aapt2, destination):
    if destination.exists():
        raise FileExistsError(destination)
    pinned = dict(reversed(line.split("  ", 1)) for line in LOCK.read_text().splitlines())
    temp = destination.with_name(destination.name + ".partial")
    if temp.exists():
        shutil.rmtree(temp)
    temp.mkdir(parents=True)
    for relative in inputs(tree):
        expected = pinned.get(str(relative))
        if expected is None:
            raise ValueError(f"{relative} is not in {LOCK.name}; rerun with --lock")
        target = temp / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(tree / relative, target)
        if digest(target) != expected:
            raise ValueError(f"Ruby 17068098 hash mismatch for {relative}")

    modules, packages = [], []
    for (name,) in entries("apps.txt"):
        apk = find_app(tree, name).relative_to(tree)
        part, kind = apk.parts[0], apk.parts[1]
        required, optional = libraries(aapt2, tree / apk)
        part_prop = "vendor: true," if part == "vendor" else f"{part}_specific: true,"
        lines = [
            "android_app_import {",
            f'    name: "Ruby_{name}",',
            f'    apk: "{apk}",',
            "    preprocessed: true,",
            f"    {part_prop}",
        ]
        if kind == "priv-app":
            lines.append("    privileged: true,")
        if name in OVERRIDES:
            lines.append("    overrides: [" + ", ".join(f'"{o}"' for o in OVERRIDES[name]) + "],")
        # An app that runs in a platform shared user (android.uid.system ...)
        # must carry this build's platform key, or PackageManager refuses it
        # and system_server stops at boot. Re-sign those; keep the rest as
        # Google signed them.
        shared = platform_shared_user(aapt2, tree / apk)
        if shared:
            lines[lines.index("    preprocessed: true,")] = '    certificate: "platform",'
            print(f"{name}: {shared}, re-signed with the platform key")
        # Required libraries are listed as optional too: some (the desktop
        # serviceability jar) are installed as plain files, not Soong modules.
        # The device still enforces the APK's own <uses-library> at install.
        libs = required + [lib for lib in optional if lib not in required]
        if libs:
            lines.append("    optional_uses_libs: [" + ", ".join(f'"{lib}"' for lib in libs) + "],")
        lines += ["    dex_preopt: { enabled: false },", "}"]
        modules.append("\n".join(lines))
        packages.append(f"Ruby_{name}")

    (temp / "Android.bp").write_text(
        "// Generated by tools/stage_ruby_apps.py from Ruby 17068098. Do not edit.\n\n"
        + "\n\n".join(modules) + "\n")
    copies, prebuilts = [], []
    for source, install in entries("files.txt"):
        part, rest = install.split("/", 1)
        if rest.endswith(".apk"):
            folder, leaf = rest.rsplit("/", 1)
            name = leaf[:-4]
            out_dir = {"product": "$(TARGET_OUT_PRODUCT)",
                       "system_ext": "$(TARGET_OUT_SYSTEM_EXT)"}[part]
            prebuilts.append("\n".join([
                "include $(CLEAR_VARS)",
                f"LOCAL_MODULE := {name}",
                "LOCAL_MODULE_CLASS := APPS",
                "LOCAL_MODULE_SUFFIX := .apk",
                f"LOCAL_SRC_FILES := {source}",
                "LOCAL_CERTIFICATE := PRESIGNED",
                "LOCAL_DEX_PREOPT := false",
                "LOCAL_ENFORCE_USES_LIBRARIES := false",
                f"LOCAL_{'PRODUCT' if part == 'product' else 'SYSTEM_EXT'}_MODULE := true",
                f"LOCAL_MODULE_PATH := {out_dir}/{folder}",
                "include $(BUILD_PREBUILT)"]))
            packages.append(name)
            continue
        out = {"product": "$(TARGET_COPY_OUT_PRODUCT)",
               "system_ext": "$(TARGET_COPY_OUT_SYSTEM_EXT)"}[part]
        copies.append(f"    vendor/sony/ps4/ruby-apps/{source}:{out}/{rest}")
    if prebuilts:
        (temp / "Android.mk").write_text(
            "# Generated by tools/stage_ruby_apps.py from Ruby 17068098. Do not edit.\n"
            "LOCAL_PATH := $(call my-dir)\n\n" + "\n\n".join(prebuilts) + "\n")
    (temp / "apps.mk").write_text(
        "# Generated by tools/stage_ruby_apps.py from Ruby 17068098. Do not edit.\n"
        "PRODUCT_PACKAGES += \\\n    " + " \\\n    ".join(packages) + "\n\n"
        "PRODUCT_COPY_FILES += \\\n" + " \\\n".join(copies) + "\n")
    shutil.copyfile(LOCK, temp / LOCK.name)
    temp.rename(destination)
    print(f"{destination}: {len(packages)} apps ({len(prebuilts)} prebuilt overlays), "
          f"{len(copies)} files")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ruby_tree", type=Path, help="directory holding product/ and system_ext/")
    parser.add_argument("aapt2", type=Path)
    parser.add_argument("destination", type=Path, nargs="?")
    parser.add_argument("--lock", action="store_true", help="write the sha256 lock and exit")
    args = parser.parse_args()
    if args.lock:
        write_lock(args.ruby_tree)
    else:
        if args.destination is None:
            parser.error("destination is required unless --lock")
        stage(args.ruby_tree, args.aapt2, args.destination)


if __name__ == "__main__":
    main()
