"""Check the PS4 product's v4 boot payloads and selected files in the EROFS image."""

import argparse
import gzip
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile


RUBY = Path(__file__).resolve().parents[1] / "device/sony/ps4/ruby"
MESA = (
    "hw/vulkan.radeon.so", "libgallium_dri.so", "egl/libEGL_mesa.so",
    "egl/libGLESv1_CM_mesa.so", "egl/libGLESv2_mesa.so",
)


def check_digest(path, expected):
    if not path.is_file() or not path.stat().st_size:
        raise ValueError(f"Missing or empty {path}")
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"SHA-256 mismatch for {path}")


def verify_boot(top, product, kernel_sha256):
    # Use the selected Android tree's decoder, including its alignment rules.
    sys.path.insert(0, str(top / "system/tools/mkbootimg"))
    try:
        from unpack_bootimg import unpack_bootimg
    finally:
        sys.path.pop(0)

    check_digest(product / "kernel", kernel_sha256)
    with tempfile.TemporaryDirectory() as tmp:
        for name, payload, source in (
            ("boot", "kernel", "kernel"), ("init_boot", "ramdisk", "ramdisk.img")
        ):
            directory = Path(tmp) / name
            info = unpack_bootimg(product / f"{name}.img", str(directory))
            if info.boot_magic != "ANDROID!" or info.header_version != 4:
                raise ValueError(f"Expected Android v4 {name}.img")
            size = (product / source).stat().st_size
            expected = (size, 0) if name == "boot" else (0, size)
            if not size or (info.kernel_size, info.ramdisk_size) != expected:
                raise ValueError(f"Unexpected kernel or ramdisk size in {name}.img")
            subprocess.run(["cmp", product / source, directory / payload], check=True)
            print(f"{name}.img matches {source} ({size} bytes)")

        # The generic ramdisk needs its own static /init before system is mounted.
        archive = Path(tmp) / "init_boot/ramdisk"
        init = product / "ramdisk/init"
        if init.is_symlink() or not init.is_file() or not init.stat().st_size:
            raise ValueError(f"Missing regular first-stage init at {init}")
        with gzip.open(archive, "rb") as stream:
            if stream.read(6) != b"070701":
                raise ValueError("Expected Android's gzip-compressed newc ramdisk")
        listing = subprocess.check_output(
            ["bsdtar", "--numeric-owner", "-tvf", archive, "init"], text=True
        ).splitlines()
        if len(listing) != 1:
            raise ValueError("Expected exactly one first-stage init")
        mode, _, uid, gid, *_ = listing[0].split()
        if (mode[0] != "-" or mode[3] != "x" or mode[5] == "w" or mode[8] == "w"
                or (uid, gid) != ("0", "0")):
            raise ValueError(f"Unsafe first-stage init permissions: {listing[0]}")
        packed = subprocess.check_output(["bsdtar", "-xOf", archive, "init"])
        if packed != init.read_bytes():
            raise ValueError("Packed first-stage init differs from ramdisk/init")
        elf = subprocess.check_output(["readelf", "-h", "-l", init], text=True,
                                      env={**os.environ, "LC_ALL": "C"})
        if "ELF64" not in elf or "X86-64" not in elf or "INTERP" in elf:
            raise ValueError("Expected 64-bit x86 first-stage init without a dynamic loader")
        print("First-stage init matches the packed ramdisk")


def verify_vulkan_flags(out, cache):
    """Check the selected cp2a loader flags, independently of RADV capabilities."""
    rows = subprocess.check_output([
        out / "host/linux-x86/bin/aconfig", "dump-cache", "--cache", cache,
        "--filter=package:com.android.graphics.libvulkan.flags",
        "--format={name} {state} {permission} {container}",
    ], text=True).splitlines()
    for name in ("present_mode_fifo_latest_ready_ext2", "present_id2_khr",
                 "vk_khr_present_wait2_gpu"):
        matches = [row for row in rows if row.startswith(name + " ")]
        if matches != [f"{name} ENABLED READ_ONLY system"]:
            raise ValueError(f"Unexpected cp2a Vulkan flag {name}: {matches}")
    print("Vulkan loader presentation flags match cp2a in the system cache")


def verify_driver_properties(path):
    # Android constructs the vendor driver filenames from these properties.
    lines = path.read_text().splitlines()
    for key, suffix in (("ro.hardware.vulkan", "radeon"), ("ro.hardware.egl", "mesa")):
        matches = [line.strip() for line in lines if line.strip().startswith(key + "=")]
        if matches != [f"{key}={suffix}"]:
            raise ValueError(f"Unexpected {key} in {path}: {matches}")


def verify_system(out, product):
    # This product nests product, system_ext and vendor in /system.
    image = product / "system.img"
    subprocess.run(["fsck.erofs", image], check=True)

    def compare(relative, source=None):
        installed = product / "system" / relative
        if not installed.is_file() or not installed.stat().st_size:
            raise ValueError(f"Missing or empty {installed}")
        if source is not None:
            subprocess.run(["cmp", source, installed], check=True)
        packed = subprocess.check_output(["dump.erofs", "--cat", f"--path=/system/{relative}", image])
        if packed != installed.read_bytes():
            raise ValueError(f"system.img differs from {installed}")
        print(f"system.img matches /system/{relative}")

    compare("etc/aconfig_flags.pb")
    verify_vulkan_flags(out, product / "system/etc/aconfig_flags.pb")
    compare("vendor/build.prop")
    verify_driver_properties(product / "system/vendor/build.prop")
    for lock in ("17068098.sha256", "17068098-libraries.sha256"):
        for line in (RUBY / lock).read_text().splitlines():
            digest, path = line.split()
            relative = path.removeprefix("system/")
            check_digest(product / "system" / relative, digest)
            compare(relative)
    for path in MESA:
        compare(f"vendor/lib64/{path}", out / "ps4-mesa/prebuilts" / Path(path).name)
    for path in (
        "bin/init", "lib64/libvulkan.so", "vendor/lib64/hw/mapper.minigbm.so",
        "vendor/lib64/libminigbm_gralloc.so", "vendor/lib64/libdrm.so",
        "vendor/lib64/libdrm_amdgpu.so",
        "vendor/bin/hw/android.hardware.graphics.composer3-service.ps4",
        "vendor/bin/hw/android.hardware.graphics.allocator-service.minigbm",
        "vendor/etc/vintf/manifest/composer-service.xml",
        "vendor/etc/vintf/manifest/allocator.xml", "vendor/etc/vintf/manifest/mapper.minigbm.xml",
        "etc/permissions/vendor.google.libraries.desktop.serviceability.xml",
        "product/etc/permissions/privapp-permissions-ps4-ruby-product.xml",
        "system_ext/etc/permissions/privapp-permissions-ps4-ruby-system_ext.xml",
    ):
        compare(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("android_build_top", type=Path)
    parser.add_argument("out_dir", type=Path)
    parser.add_argument("kernel_sha256")
    args = parser.parse_args()
    out = args.out_dir.resolve()
    product = out / "target/product/ps4"
    verify_boot(args.android_build_top.resolve(), product, args.kernel_sha256)
    verify_system(out, product)
    images = ("boot.img", "init_boot.img", "system.img")
    subprocess.run(["sha256sum", *(product / name for name in images)], check=True)
    print("Payload checks only. Verify freshness, AVB, reproducibility and loader compatibility separately.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"PS4 product verification failed: {error}")
