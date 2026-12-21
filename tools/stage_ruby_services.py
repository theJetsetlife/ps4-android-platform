#!/usr/bin/env python3
"""Prepare signed Ruby services in a new private build directory."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

CONFIG = Path(__file__).resolve().parents[1] / "device/sony/ps4/ruby/services"


def stage(source, host, destination):
    if destination.exists():
        raise FileExistsError(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=destination.parent) as temp:
        tmp = Path(temp)
        output = tmp / "services"
        shutil.copytree(CONFIG, output)
        for line in (CONFIG / "17068098.sha256").read_text().splitlines():
            digest, relative = line.split()
            part, name = relative.split("/", 1)
            apk = output / relative
            apk.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source / (part + "_a") / name, apk)
            with apk.open("rb") as stream:
                if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                    raise ValueError(f"Ruby 17068098 hash mismatch for {relative}")
        # Soong needs certificate metadata for the APK inside the signed APEX.
        # Only the APEX goes in PRODUCT_PACKAGES.
        apex, = (output / "product/apex").glob("*.apex")
        if host is None:
            # Bootstrap before Soong has built the Android host tools. The outer
            # APEX was verified above and the extracted APK is checked below.
            payload = tmp / "apex_payload.img"
            with ZipFile(apex) as archive, archive.open(payload.name) as src, payload.open("wb") as dst:
                shutil.copyfileobj(src, dst)
            name = "PrebuiltGmsCoreVic.apk"
            path = "/priv-app/PrebuiltGmsCoreVic@CL3B.260622.301.R2/" + name
            with (output / name).open("wb") as dst:
                subprocess.run(["dump.erofs", "--cat", "--path=" + path, payload],
                               stdout=dst, check=True)
        else:
            subprocess.run([host / "deapexer", "--debugfs_path", host / "debugfs_static",
                            "--fsckerofs_path", host / "fsck.erofs", "extract", apex, tmp / "payload"],
                           check=True)
            inner, = (tmp / "payload/priv-app").glob("*/PrebuiltGmsCoreVic.apk")
            shutil.copyfile(inner, output / inner.name)
        subprocess.run(["sha256sum", "-c", "embedded.sha256"], cwd=output, check=True)
        (output / "Android.bp.in").rename(output / "Android.bp")
        output.rename(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ruby_tree", type=Path)
    parser.add_argument("host_bin", type=Path, help="Android host tools or - for dump.erofs")
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    stage(args.ruby_tree, None if args.host_bin == Path("-") else args.host_bin, args.destination)
