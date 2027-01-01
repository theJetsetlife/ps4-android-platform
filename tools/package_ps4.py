#!/usr/bin/env python3
"""Package a verified PS4 Android product. Writes new regular files only."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

MIB = 1024**2
GIB = 1024**3
SECTOR = 512
DATA_START = 35115008
DATA_SEED = 1792 * MIB
DATA_TARGET = 32 * GIB
# ip=<client>::<gateway>:<netmask>:<hostname>:<device>:<autoconf>. autoconf is
# restricted to off/none: any other value makes the kernel wait for a DHCP or
# BOOTP reply before it continues booting.
STATIC_IP_RE = re.compile(
    r"(?:\d{1,3}(?:\.\d{1,3}){3})?::"
    r"(?:\d{1,3}(?:\.\d{1,3}){3})?:"
    r"(?:\d{1,3}(?:\.\d{1,3}){3})?:"
    r"[A-Za-z0-9-]*:eth0:(?:off|none)"
)
BOOT_UUID = "461befee-a437-4cde-9d9d-b3d8a7d3f5a1"
IMAGE_BYTES = DATA_START * SECTOR + DATA_SEED + MIB
ENV = dict(os.environ, LC_ALL="C", TZ="UTC", SOURCE_DATE_EPOCH="1735689600")


def require(ok, issue):
    if not ok:
        raise ValueError(issue)


def run(*args, **kwargs):
    return subprocess.run(args, env=kwargs.pop("env", ENV), check=True, **kwargs)


def capture(*args):
    return run(*args, stdout=subprocess.PIPE).stdout


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def empty(path, size):
    with path.open("xb") as f:
        f.truncate(size)


def loader_args(boot, vbmeta, avbtool):
    with boot.open("rb") as f:
        header = f.read(1584)
    require(header[:8] == b"ANDROID!" and struct.unpack_from("<I", header, 40)[0] == 4,
            "Expected an Android v4 boot header")
    words = header[44:1580].split(b"\0", 1)[0].decode("ascii").split()
    for key, value in [("androidboot.boot_part_uuid", BOOT_UUID),
                       ("androidboot.hardware", "android-desktop"),
                       ("androidboot.slot_suffix", "_a"),
                       ("androidboot.veritymode", "enforcing"),
                       ("androidboot.selinux", "enforcing")]:
        require([w for w in words if w.startswith(key + "=")] == [key + "=" + value],
                f"Missing or ambiguous boot argument {key}")
    require(not any(w.startswith(("androidboot.vbmeta.", "netconsole=", "ip=",
                                  "rdinit=", "init=", "selinux=", "enforcing="))
                    for w in words),
            "Unexpected loader override in product boot header")
    data = vbmeta.read_bytes()
    require(data[:4] == b"AVB0" and not struct.unpack_from(">I", data, 120)[0],
            "Invalid vbmeta or disabled verification")
    size = 256 + sum(struct.unpack_from(">QQ", data, 12))
    expected = capture(avbtool, "calculate_vbmeta_digest", "--image", vbmeta,
                       "--hash_algorithm", "sha256").decode().strip()
    require(size <= len(data) and hashlib.sha256(data[:size]).hexdigest() == expected,
            "Unexpected vbmeta size, digest or chain")
    words += ["rdinit=/init", "androidboot.vbmeta.hash_alg=sha256",
              f"androidboot.vbmeta.digest={expected}", f"androidboot.vbmeta.size={size}"]
    return " ".join(words)


def loader_volume_from_files(folder, kernel, ramdisk, args, name):
    folder.mkdir()
    files = {"bzImage": kernel.read_bytes(),
             "initramfs.cpio.gz": ramdisk.read_bytes(),
             "bootargs.txt": (args + "\n").encode(), "vram.txt": b"3072\n"}
    for leaf, data in files.items():
        path = folder / leaf
        path.write_bytes(data)
        os.utime(path, (1735689600, 1735689600))
    image = folder.parent / name
    empty(image, 128 * MIB)
    run("mkfs.fat", "--invariant", "-F", "32", "-n", "BOOT28", image)
    run("mcopy", "-m", "-i", image, *(folder / leaf for leaf in files), "::/")
    run("fsck.fat", "-n", image)
    for leaf, data in files.items():
        require(capture("mtype", "-i", image, "::" + leaf) == data, f"FAT mismatch for {leaf}")
    return image


def loader_volume(folder, product, args, name):
    return loader_volume_from_files(folder, product / "kernel", product / "ramdisk.img",
                                    args, name)


def check_ext4(path, size):
    run("e2fsck", "-fn", path)
    with path.open("rb") as f:
        f.seek(1024)
        sb = f.read(1024)
    blocks = struct.unpack_from("<I", sb, 4)[0]
    block_bytes = 1024 << struct.unpack_from("<I", sb, 24)[0]
    require(blocks * block_bytes == size == path.stat().st_size, f"Bad ext4 length on {path}")
    return struct.unpack_from("<I", sb, 48)[0]


def empty_ext4(path, size, label, uuid, hash_seed, product, host, *options):
    empty(path, size)
    run(host / "mke2fs", "-q", "-t", "ext4", "-b", "4096", "-I", "256", *options,
        "-U", uuid, "-E",
        f"hash_seed={hash_seed},lazy_itable_init=0,lazy_journal_init=0",
        "-L", label, path, str(size // 4096),
        env=dict(ENV, E2FSPROGS_FAKE_TIME=ENV["SOURCE_DATE_EPOCH"],
                 MKE2FS_CONFIG=str(product / "system/etc/mke2fs.conf")))
    check_ext4(path, size)
    return path


def log_partition(stage, build_type, product, host):
    """Eng and userdebug images keep their boot logs in GBLOG (device/sony/ps4/bootlog)."""
    require(build_type in ("eng", "userdebug", "user"), f"Unknown build type {build_type!r}")
    if build_type == "user":
        return {}
    logs = empty_ext4(stage / "bootlog.ext4", 256 * MIB, "GBLOG",
                      "dcb9a50e-6b34-4aa3-9a11-6cb4a4a0f0a5", "0c6c3df4-0d62-4d0e-8d43-3b1b5b0c5b7e",
                      product, host, "-m", "0", "-i", "65536", "-J", "size=8")
    return {33: ("GBLOG", logs)}


def storage_images(stage, product, host):
    meta = empty_ext4(stage / "metadata.ext4", 64 * MIB, "metadata",
                      "43f28cd5-56f6-406e-9b49-ef71c0225336",
                      "f264c311-20f8-44ba-b42c-40e3b24bccde", product, host)
    seed = stage / "userdata.ext4"
    run(host / "simg2img", product / "userdata.img", seed)
    timestamp = check_ext4(seed, DATA_TARGET)
    # Only reduce the checked, freshly decoded product image. Never resize a disk here.
    run(host / "resize2fs", "-f", seed, "1792M", env=dict(ENV, E2FSPROGS_FAKE_TIME=str(timestamp)))
    check_ext4(seed, DATA_SEED)
    return meta, seed


def storage(stage, product, host):
    meta, seed = storage_images(stage, product, host)
    return meta, seed


def unpack_super(stage, product, host):
    path = stage / "super.raw"
    run(host / "simg2img", product / "super.img", path)
    require(path.stat().st_size == 14 * GIB, "Wrong super capacity")
    lp = capture(host / "lpdump", "--all", path).decode()
    (stage / "lpdump.txt").write_text(lp)
    system = product / "system.img"
    size = system.stat().st_size
    slots = re.findall(r"^Slot (\d+):", lp, re.M)
    extents = re.findall(r"^super: (\d+) \.\. (\d+): system_a \((\d+) sectors\)$", lp, re.M)
    require(slots == ["0", "1", "2"] and size % SECTOR == 0 and
            extents == [("2048", str(2048 + size // SECTOR), str(size // SECTOR))] * 3,
            "Unexpected LP metadata, system offset or size")
    run("cmp", "-n", str(size), "-i", f"{MIB}:0", path, system)
    return path


def max_data_gib(disk_bytes):
    # Leave room for the secondary GPT. The ext4 seed lacks the 64bit
    # feature and uses 4096-byte blocks, so it cannot reach 16 TiB.
    require(disk_bytes % SECTOR == 0 and disk_bytes >= IMAGE_BYTES, "Invalid target capacity")
    usable = disk_bytes - (DATA_START + 33) * SECTOR
    return min(usable, (2**32 - 1) * 4096) // GIB


def table(raw, *, disk_bytes=IMAGE_BYTES, userdata=DATA_SEED):
    require(IMAGE_BYTES <= 20_000_000_000, "Image exceeds the decimal 20 GB cap")
    maximum = max_data_gib(disk_bytes) * GIB
    require(userdata == DATA_SEED or
            (DATA_SEED < userdata <= maximum and userdata % GIB == 0),
            "Insufficient or unaligned target capacity")
    layout = Path(__file__).with_name("ps4-layout.sfdisk").read_text()
    layout = layout.replace("USERDATA_SECTORS", str(userdata // SECTOR))
    empty(raw, disk_bytes)
    run("sfdisk", "--no-reread", "--no-tell-kernel", "--wipe", "never",
        "--wipe-partitions", "never", raw, input=layout.encode(), stdout=subprocess.DEVNULL)
    run("sfdisk", "--verify", raw)
    report = capture("sgdisk", "-v", raw).decode()
    require("No problems found" in report, report)
    gpt = json.loads(capture("sfdisk", "--json", raw))["partitiontable"]
    parts = gpt["partitions"]
    require(gpt["label"] == "gpt" and gpt["sectorsize"] == SECTOR and len(parts) == 33
            and len({p["name"] for p in parts}) == 33 and parts[0]["name"] == "userdata"
            and parts[0]["start"] == DATA_START and parts[0]["size"] * SECTOR == userdata
            and parts[12]["uuid"].lower() == BOOT_UUID and
            all(p["start"] + p["size"] <= DATA_START for p in parts[1:]), "Unexpected GPT")
    return parts


def assemble(raw, files):
    parts = table(raw)
    for n, (name, path) in files.items():
        p = parts[n - 1]
        size = p["size"] * SECTOR
        require(p["name"] == name and path.stat().st_size == size, f"Wrong slot for {name}")
        print(f"Checking {name} ({size} bytes)", flush=True)
        run("dd", f"if={path}", f"of={raw}", "bs=4M", f"seek={p['start'] * SECTOR}",
            "oflag=seek_bytes", "conv=notrunc,sparse,fsync", "status=none")
        run("cmp", "-n", str(size), "-i", f"{p['start'] * SECTOR}:0", raw, path)
    require(raw.stat().st_size == IMAGE_BYTES, "Image size changed")
    run("sfdisk", "--verify", raw)
    require("No problems found" in capture("sgdisk", "-v", raw).decode(), "GPT check failed")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("top", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("kernel_sha256")
    ap.add_argument("stage", type=Path, help="new, private output directory")
    ap.add_argument("--netconsole", help="also prepare a separate private diagnostic FAT volume")
    ap.add_argument(
        "--static-ip",
        help="kernel ip= argument for the diagnostic volume, so the interface "
             "is addressable before the framework configures it",
    )
    args = ap.parse_args()
    stage = args.stage.resolve()
    stage.mkdir(mode=0o700)
    product = args.out / "target/product/ps4"
    host = args.out / "host/linux-x86/bin"
    run(sys.executable, "-B", Path(__file__).with_name("verify_product.py"),
        args.top, args.out, args.kernel_sha256)
    avb = host / "avbtool"
    vbmeta = product / "vbmeta.img"
    run(avb, "verify_image", "--image", vbmeta)
    run(sys.executable, "-B", Path(__file__).with_name("release") / "check_avb_keys.py", vbmeta)
    require(vbmeta.stat().st_size == 65536, "Unexpected vbmeta file size")
    padded = stage / "vbmeta_a.img"
    padded.write_bytes(vbmeta.read_bytes().ljust(8 * MIB, b"\0"))
    cmdline = loader_args(product / "boot.img", vbmeta, avb)
    efi = loader_volume(stage / "loader", product, cmdline, "EFI-SYSTEM.img")
    if args.netconsole:
        require(re.fullmatch(r"[0-9a-fA-F@.,/:]+/eth0,[0-9a-fA-F@.,/:]+", args.netconsole),
                "Invalid netconsole target")
        diagnostic = cmdline + " netconsole=" + args.netconsole
        if args.static_ip:
            # Android assigns addresses from ConnectivityService, inside
            # system_server, so adbd listens on an unaddressed interface
            # whenever the framework has not started. A kernel-configured
            # address keeps the device reachable through a zygote crash loop.
            # autoconf must be off: any other value makes the kernel wait for
            # a DHCP or BOOTP reply at boot.
            require(STATIC_IP_RE.fullmatch(args.static_ip),
                    "Invalid static ip= argument")
            diagnostic += " ip=" + args.static_ip
        loader_volume(stage / "diagnostic", product, diagnostic,
                      "EFI-SYSTEM-netconsole.img")
    meta, seed = storage(stage, product, host)
    super_raw = unpack_super(stage, product, host)
    files = {1: ("userdata", seed), 3: ("super", super_raw), 12: ("EFI-SYSTEM", efi),
             13: ("boot_a", product / "boot.img"), 15: ("vbmeta_a", padded),
             17: ("metadata", meta), 18: ("init_boot_a", product / "init_boot.img"),
             # ps4-abl boots it for adb reboot recovery / adb reboot fastboot.
             27: ("recovery_a", product / "recovery.img")}
    build_type = re.search(r"^ro\.build\.type=(\w+)$",
                           (product / "system/build.prop").read_text(), re.M)[1]
    files.update(log_partition(stage, build_type, product, host))
    raw = stage / f"ps4-android17-cp2a-{build_type}.raw"
    partial = raw.with_suffix(".partial")
    assemble(partial, files)
    manifest = {name: digest(path) for name, path in files.values()}
    manifest[raw.name] = digest(partial)
    (stage / "sha256.json").write_text(json.dumps(manifest, indent=2) + "\n")
    partial.rename(raw)
    print(raw, raw.stat().st_size, manifest[raw.name])


if __name__ == "__main__":
    main()
