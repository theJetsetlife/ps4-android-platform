#!/usr/bin/env python3
"""Build deterministic PS4 whole-disk release assets from a signed full OTA."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO))

from tools import package_ps4 as pack  # noqa: E402
from tools.release.check_avb_keys import check as check_avb_keys  # noqa: E402
from tools.release.verify_ota_artifact import verify_ota_zip  # noqa: E402

PAYLOAD_DUMPER_SHA256 = "9e0a667a2e5f43fea8074bace4b3ad7aca2e109d28fee6007533110fb5af1a7b"
PAYLOAD_DUMPER_VERSION = "2.1.0"
ZSTD_VERSION = "1.6.0"
SUPER_BYTES = 14 * pack.GIB
SUPER_GROUP = "ps4_dynamic_partitions"
SUPER_GROUP_BYTES = 7515144192
SUPER_ALIGNMENT = 1024 * 1024
RELEASE_PART_BYTES = 1_900_000_000
PARTITIONS = ("boot", "init_boot", "recovery", "system", "vbmeta")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sha256_file(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def checked_run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def capture(*args):
    return checked_run(*args, stdout=subprocess.PIPE).stdout


def write_split(source, chunk_bytes):
    parts = []
    with source.open("rb") as stream:
        index = 0
        while True:
            data = stream.read(chunk_bytes)
            if not data:
                break
            require(index < 100, "Compressed image requires more than 100 release parts")
            part = source.with_name(f"{source.name}.part{index:02d}")
            with part.open("xb") as output:
                output.write(data)
            parts.append(part)
            index += 1
    require(parts, "Compressed image is empty")
    require(all(part.stat().st_size < 2 * pack.GIB for part in parts),
            "A release part exceeds GitHub's 2 GiB asset limit")
    require(sum(part.stat().st_size for part in parts) == source.stat().st_size,
            "Split asset length differs from the compressed image")
    return parts


def compressed_sha256(zstd, image, output):
    version = capture(zstd, "--version").decode("utf-8", "replace")
    require(f"v{ZSTD_VERSION}" in version, f"Expected zstd {ZSTD_VERSION}, got {version.strip()}")
    checked_run(zstd, "-q", "-T1", "-19", "--no-progress", "-f", image,
                "-o", output)
    checked_run(zstd, "-q", "-t", output)
    process = subprocess.Popen([zstd, "-q", "-d", "-c", output],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    decoded_hash = hashlib.file_digest(process.stdout, "sha256").hexdigest()
    stderr = process.stderr.read().decode("utf-8", "replace")
    result = process.wait()
    require(result == 0, f"zstd decode failed: {stderr.strip()}")
    require(decoded_hash == sha256_file(image), "Compressed image does not decode to the raw image")
    return version.strip(), decoded_hash


def package(args):
    top = args.top.resolve()
    out = args.out.resolve()
    ota = args.ota.resolve()
    payload_dumper = args.payload_dumper.resolve()
    stage = args.stage.resolve()
    require(ota.is_file(), f"Missing OTA package: {ota}")
    require(payload_dumper.is_file() and os.access(payload_dumper, os.X_OK),
            f"Missing executable payload-dumper-go: {payload_dumper}")
    require(not stage.exists(), f"Output directory must be new: {stage}")
    require(sha256_file(payload_dumper) == PAYLOAD_DUMPER_SHA256,
            f"payload-dumper-go is not the pinned {PAYLOAD_DUMPER_VERSION} Linux amd64 binary")
    ota_sha = sha256_file(ota)
    require(ota_sha == args.ota_sha256.lower(), f"OTA SHA-256 mismatch: {ota_sha}")
    ota_info = verify_ota_zip(ota)
    fingerprint = args.fingerprint
    post_build = ota_info["metadata"].get("post-build", "")
    require(fingerprint in post_build, f"OTA post-build fingerprint does not include {fingerprint}")

    product = out / "target/product/ps4"
    host = out / "host/linux-x86/bin"
    required = (product / "userdata.img", product / "system/etc/mke2fs.conf",
                host / "avbtool", host / "lpmake", host / "img2simg",
                host / "simg2img", host / "mke2fs", host / "resize2fs", host / "lpdump")
    require(all(path.is_file() for path in required), "Missing required Android host tools or empty userdata seed")
    stage.mkdir(parents=True, mode=0o700)
    build_type = post_build.rsplit(":", 1)[-1].split("/")[0]
    raw = stage / f"ps4-android17-cp2a-{build_type}.raw"
    zst = raw.with_name(raw.name + ".zst")
    temporary = Path(tempfile.mkdtemp(prefix=".package-", dir=stage))
    try:
        images = temporary / "ota-images"
        checked_run(payload_dumper, "--partitions=" + ",".join(PARTITIONS),
                    "--output=" + str(images), ota)
        partition_paths = {name: images / f"{name}.img" for name in PARTITIONS}
        require(all(path.is_file() and path.stat().st_size for path in partition_paths.values()),
                "payload-dumper-go did not produce all required partitions")

        avbtool = host / "avbtool"
        checked_run(avbtool, "verify_image", "--image", partition_paths["vbmeta"])
        check_avb_keys(partition_paths["vbmeta"])
        boot_info = capture(avbtool, "info_image", "--image", partition_paths["boot"]).decode()
        system_info = capture(avbtool, "info_image", "--image", partition_paths["system"]).decode()
        require(fingerprint in boot_info and fingerprint in system_info,
                "Boot/system AVB fingerprints do not match the selected release")

        unpacker_dir = top / "system/tools/mkbootimg"
        sys.path.insert(0, str(unpacker_dir))
        try:
            from unpack_bootimg import unpack_bootimg
        finally:
            sys.path.pop(0)
        boot_dir = temporary / "unpacked-boot"
        init_boot_dir = temporary / "unpacked-init-boot"
        boot_dir.mkdir()
        init_boot_dir.mkdir()
        boot_header = unpack_bootimg(partition_paths["boot"], str(boot_dir))
        init_header = unpack_bootimg(partition_paths["init_boot"], str(init_boot_dir))
        kernel = boot_dir / "kernel"
        ramdisk = init_boot_dir / "ramdisk"
        require(boot_header.header_version == 4 and boot_header.kernel_size == kernel.stat().st_size
                and boot_header.ramdisk_size == 0, "Unexpected r4 boot image layout")
        require(init_header.header_version == 4 and init_header.kernel_size == 0
                and init_header.ramdisk_size == ramdisk.stat().st_size,
                "Unexpected r4 init_boot image layout")

        cmdline = pack.loader_args(partition_paths["boot"], partition_paths["vbmeta"], avbtool)
        efi_dir = temporary / "loader"
        efi = pack.loader_volume_from_files(efi_dir, kernel, ramdisk, cmdline,
                                            "EFI-SYSTEM.img")

        system = partition_paths["system"]
        system_sparse = temporary / "system.sparse.img"
        super_sparse = temporary / "super.sparse.img"
        super_raw = temporary / "super.raw"
        checked_run(host / "img2simg", system, system_sparse)
        checked_run(host / "lpmake", "--metadata-size=65536", "--metadata-slots=3",
                    f"--device-size={SUPER_BYTES}", f"--alignment={SUPER_ALIGNMENT}",
                    "--alignment-offset=0", "--super-name=super",
                    f"--group={SUPER_GROUP}:{SUPER_GROUP_BYTES}",
                    f"--partition=system:readonly:{system.stat().st_size}:{SUPER_GROUP}",
                    f"--image=system={system_sparse}", "--sparse",
                    f"--output={super_sparse}")
        checked_run(host / "simg2img", super_sparse, super_raw)
        require(super_raw.stat().st_size == SUPER_BYTES, "Rebuilt super image has the wrong size")
        lp = capture(host / "lpdump", "--all", super_raw).decode()
        system_sectors = system.stat().st_size // pack.SECTOR
        extent = f"super: 2048 .. {2048 + system_sectors}: system ({system_sectors} sectors)"
        require(lp.count(extent) == 3 and lp.count("Metadata slot count: 3") == 3
                and f"Maximum size: {SUPER_GROUP_BYTES} bytes" in lp
                and f"Size: {SUPER_BYTES} bytes" in lp,
                "Rebuilt super geometry, group or metadata slots are unexpected")
        pack.run("cmp", "-n", str(system.stat().st_size), "-i", f"{pack.MIB}:0",
                 super_raw, system)

        metadata, userdata = pack.storage_images(temporary, product, host)
        padded_vbmeta = temporary / "vbmeta_a.img"
        padded_vbmeta.write_bytes(partition_paths["vbmeta"].read_bytes().ljust(8 * pack.MIB, b"\0"))
        files = {
            1: ("userdata", userdata),
            3: ("super", super_raw),
            12: ("EFI-SYSTEM", efi),
            13: ("boot_a", partition_paths["boot"]),
            15: ("vbmeta_a", padded_vbmeta),
            17: ("metadata", metadata),
            18: ("init_boot_a", partition_paths["init_boot"]),
            27: ("recovery_a", partition_paths["recovery"]),
        }
        # A fingerprint ends in <build type>/<signing keys>.
        files.update(pack.log_partition(temporary, build_type, product, host))
        partial = stage / (raw.name + ".partial")
        pack.assemble(partial, files)
        partition_hashes = {name: {"size_bytes": path.stat().st_size,
                                   "sha256": sha256_file(path)}
                            for name, path in files.values()}
        raw_sha = sha256_file(partial)
        partial.rename(raw)

        zstd = shutil.which("zstd")
        require(zstd, "zstd CLI is required")
        zstd_version, decoded_sha = compressed_sha256(zstd, raw, zst)
        require(decoded_sha == raw_sha, "zstd round trip changed the raw image")
        release_parts = write_split(zst, RELEASE_PART_BYTES)
        zst_sha = sha256_file(zst)
        with zst.with_name(zst.name + ".sha256").open("w", encoding="ascii") as sidecar:
            sidecar.write(f"{zst_sha}  {zst.name}\n")

        checksum_map = {name: details["sha256"] for name, details in partition_hashes.items()}
        checksum_map[raw.name] = raw_sha
        checksum_map[zst.name] = zst_sha
        for part in release_parts:
            checksum_map[part.name] = sha256_file(part)
        (stage / "sha256.json").write_text(json.dumps(checksum_map, indent=2) + "\n",
                                           encoding="ascii")

        host_tools = {}
        for name in ("avbtool", "lpmake", "img2simg", "simg2img", "mke2fs", "resize2fs", "lpdump"):
            host_tools[name] = sha256_file(host / name)
        system_tools = {}
        for name in ("mkfs.fat", "mcopy", "mtype", "fsck.fat", "e2fsck", "sfdisk", "sgdisk", "dd", "cmp"):
            tool = shutil.which(name)
            require(tool, f"Missing host utility: {name}")
            system_tools[name] = sha256_file(tool)
        tool_hashes = {"package_ps4_from_ota.py": sha256_file(Path(__file__)),
                       "package_ps4.py": sha256_file(Path(pack.__file__)),
                       "ps4-layout.sfdisk": sha256_file(Path(pack.__file__).with_name("ps4-layout.sfdisk")),
                       "unpack_bootimg.py": sha256_file(unpacker_dir / "unpack_bootimg.py"),
                       "userdata.img": sha256_file(product / "userdata.img"),
                       "mke2fs.conf": sha256_file(product / "system/etc/mke2fs.conf")}
        reproducibility = {
            "product_fingerprint": fingerprint,
            "source_ota": {"filename": ota.name, "size_bytes": ota.stat().st_size,
                           "sha256": ota_sha, "payload_bytes": ota_info["payload_size"]},
            "payload_dumper_go": {"version": PAYLOAD_DUMPER_VERSION,
                                  "sha256": PAYLOAD_DUMPER_SHA256},
            "aosp_host_tools_sha256": host_tools,
            "system_host_tools_sha256": system_tools,
            "zstd": {"version": zstd_version, "sha256": sha256_file(zstd),
                     "arguments": ["-T1", "-19"],
                     "sha256_round_trip": decoded_sha},
            "package_inputs_sha256": tool_hashes,
            "partition_images": partition_hashes,
            "disk_image": {"filename": raw.name, "size_bytes": raw.stat().st_size,
                           "sha256": raw_sha},
            "compressed_image": {"filename": zst.name, "size_bytes": zst.stat().st_size,
                                 "sha256": zst_sha,
                                 "part_bytes": RELEASE_PART_BYTES,
                                 "parts": [{"filename": part.name,
                                            "size_bytes": part.stat().st_size,
                                            "sha256": sha256_file(part)}
                                           for part in release_parts]},
        }
        (stage / "reproducibility.json").write_text(
            json.dumps(reproducibility, indent=2) + "\n", encoding="ascii")
        print(f"RAW {raw} {raw.stat().st_size} {raw_sha}")
        print(f"ZST {zst} {zst.stat().st_size} {zst_sha}")
        for part in release_parts:
            print(f"PART {part.name} {part.stat().st_size} {sha256_file(part)}")
    finally:
        shutil.rmtree(temporary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("top", type=Path, help="Android source tree containing system/tools/mkbootimg")
    parser.add_argument("out", type=Path, help="AOSP output tree with host tools and empty userdata seed")
    parser.add_argument("ota", type=Path, help="Pinned signed full OTA ZIP")
    parser.add_argument("payload_dumper", type=Path, help="Pinned payload-dumper-go 2.1.0 binary")
    parser.add_argument("stage", type=Path, help="New release output directory")
    parser.add_argument("--ota-sha256", required=True)
    parser.add_argument("--fingerprint", required=True)
    args = parser.parse_args()
    try:
        package(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"package_ps4_from_ota.py: {error}\n")


if __name__ == "__main__":
    main()
