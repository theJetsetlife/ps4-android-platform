"""Check the PS4 product's v4 boot payloads and selected files in the EROFS image."""

import argparse
from datetime import date
import gzip
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from functools import lru_cache
from zipfile import BadZipFile, ZIP_STORED, ZipFile


RUBY = Path(__file__).resolve().parents[1] / "device/sony/ps4/ruby"
# The modules and wifi-kernel.json that belong to the kernel in the product.
KERNEL_DIR = Path(os.environ.get("PS4_KERNEL_DIR") or RUBY.parent / "kernel/prebuilt-7.3")
MESA = (
    "hw/vulkan.radeon.so", "libgallium_dri.so", "egl/libEGL_mesa.so",
    "egl/libGLESv1_CM_mesa.so", "egl/libGLESv2_mesa.so",
)
# Vendor code mapped into coredomain processes must carry same_process_hal_file,
# and the two vendor HAL services need their domain entry labels. Checked in the
# packed system.img, where init and the kernel read them.
SAME_PROCESS_HAL = (
    *(f"vendor/lib64/{path}" for path in MESA),
    "vendor/lib64/hw/mapper.minigbm.so", "vendor/lib64/libdrm.so",
    "vendor/lib64/libdrm_amdgpu.so", "vendor/lib64/libui.so",
    "vendor/lib64/libminigbm_gralloc.so", "vendor/lib64/libminigbm_gralloc4_utils.so",
    "vendor/lib64/libaconfig_storage_read_api_cc.so",
    *(f"vendor/lib64/android.hardware.graphics.allocator@{major}.0.so" for major in (2, 3, 4)),
)
SELINUX_LABELS = {
    **{path: "u:object_r:same_process_hal_file:s0" for path in SAME_PROCESS_HAL},
    "vendor/bin/hw/android.hardware.graphics.allocator-service.minigbm":
        "u:object_r:hal_graphics_allocator_default_exec:s0",
    "bin/resize2fs": "u:object_r:fsck_exec:s0",
    "vendor/bin/hw/android.hardware.security.keymint-service.nonsecure":
        "u:object_r:hal_keymint_default_exec:s0",
    "vendor/apex/com.android.hardware.gatekeeper.nonsecure.apex":
        "u:object_r:vendor_apex_file:s0",
    "vendor/apex/com.android.hardware.audio.apex": "u:object_r:vendor_apex_file:s0",
    "vendor/etc/selinux/vendor_service_contexts": "u:object_r:vendor_service_contexts_file:s0",
    **{f"vendor/odm/etc/selinux/odm_{path}": f"u:object_r:{kind}:s0"
       for path, kind in {
           "file_contexts": "file_contexts_file",
           "service_contexts": "vendor_service_contexts_file",
           "hwservice_contexts": "hwservice_contexts_file",
           "property_contexts": "property_contexts_file",
           "seapp_contexts": "seapp_contexts_file",
           "mac_permissions.xml": "mac_perms_file",
           "sepolicy.cil": "sepolicy_file",
       }.items()},
    "vendor/bin/hw/android.hardware.health-service.ps4": "u:object_r:hal_health_default_exec:s0",
    "vendor/bin/hw/android.hardware.graphics.composer3-service.ps4":
        "u:object_r:ps4_composer_exec:s0",
    "system_ext/bin/hwservicemanager": "u:object_r:hwservicemanager_exec:s0",
    "system_ext/bin/hw/android.hidl.allocator@1.0-service":
        "u:object_r:hal_allocator_default_exec:s0",
}
# Android 17 init (property_service.cpp) loads these after /system/build.prop,
# and a later ro.* assignment overrides an earlier one. Paths follow this
# product's nesting below /system: /vendor, /product and /system_ext are links
# into /system, /odm, /vendor_dlkm and /odm_dlkm into /vendor.
LATER_PROPERTY_FILES = (
    "system_ext/etc/build.prop", "system_ext/default.prop", "system_ext/build.prop",
    "system_dlkm/etc/build.prop", "vendor/default.prop", "vendor/build.prop",
    "vendor/vendor_dlkm/etc/build.prop", "vendor/odm_dlkm/etc/build.prop",
    "vendor/odm/etc/build.prop", "vendor/odm/default.prop", "vendor/odm/build.prop",
    "product/etc/build.prop", "product/default.prop", "product/build.prop",
)
VENDOR_PROPERTY_FILES = LATER_PROPERTY_FILES[LATER_PROPERTY_FILES.index("vendor/build.prop") + 1:]

EROFS_SUPER_OFFSET = 1024
EROFS_MAGIC = 0xE0F5E1E2
# EROFS_ALL_FEATURE_INCOMPAT in Android 17's external/erofs-utils. Newer layouts
# (48-bit, metabox) move inodes and xattrs, so reject anything else.
EROFS_KNOWN_INCOMPAT = 0x7F
EROFS_XATTR_INDEX_SECURITY = 6
EROFS_LONG_PREFIX = 0x80


def check_digest(path, expected):
    if not path.is_file() or not path.stat().st_size:
        raise ValueError(f"Missing or empty {path}")
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"SHA-256 mismatch for {path}")


def verify_boot_animation(path, expected_sha256=None):
    if expected_sha256 is not None:
        check_digest(path, expected_sha256)
    try:
        with ZipFile(path) as archive:
            if archive.testzip() is not None:
                raise ValueError(f"Corrupt member in {path}")
            entries = [info for info in archive.infolist() if not info.is_dir()]
            names = [info.filename for info in entries]
            if len(names) != len(set(names)):
                raise ValueError("Boot animation contains duplicate ZIP entries")
            if archive.read("desc.txt").decode("ascii") != (
                "1920 1080 60\n"
                "c 1 120 partA\n"
                "c 0 0 part0\n"
            ):
                raise ValueError("Boot animation must be 1920x1080 at 60 fps and loop part0")

            frames = {
                part: [info for info in entries if info.filename.startswith(part + "/")
                       and info.filename.lower().endswith(".png")]
                for part in ("partA", "part0")
            }
            if len(frames["partA"]) != 1 or not frames["part0"]:
                raise ValueError("Boot animation requires one intro frame and looping frames")
            if set(names) != {
                "desc.txt", "partA/trim.txt", "part0/trim.txt",
                *(info.filename for part_frames in frames.values() for info in part_frames),
            }:
                raise ValueError("Boot animation contains unexpected or missing entries")

            expected_trim = b"841x1080+539+0\n"
            for part, part_frames in frames.items():
                trim = archive.read(f"{part}/trim.txt").splitlines(keepends=True)
                if trim != [expected_trim] * len(part_frames):
                    raise ValueError(f"Invalid centered 16:9 trim metadata in {part}")
                for info in part_frames:
                    if info.compress_type != ZIP_STORED:
                        raise ValueError("Boot animation PNG entries must be stored without ZIP compression")
                    data = archive.read(info)
                    if (len(data) < 24 or data[:8] != b"\x89PNG\r\n\x1a\n"
                            or data[12:16] != b"IHDR"
                            or struct.unpack(">II", data[16:24]) != (841, 1080)):
                        raise ValueError(f"Boot animation frame has invalid dimensions: {info.filename}")
    except BadZipFile as error:
        raise ValueError(f"Invalid boot animation ZIP: {path}") from error
    print(f"Verified 1920x1080 60 fps Ruby boot animation ({len(frames['part0'])} looping frames)")


def verify_boot_header(name, info, security_patch):
    if info.boot_magic != "ANDROID!" or info.header_version != 4:
        raise ValueError(f"Expected Android v4 {name}.img")
    # Both containers use the same Make version arguments. The header
    # encodes the patch month, while build.prop keeps the day.
    if info.os_version != "17.0.0" or info.os_patch_level != security_patch[:7]:
        raise ValueError(f"Unexpected Android version or patch level in {name}.img: "
                         f"{info.os_version} {info.os_patch_level}")


def verify_boot(top, out, product, kernel_sha256, security_patch):
    # Use the selected Android tree's decoder, including its alignment rules.
    sys.path.insert(0, str(top / "system/tools/mkbootimg"))
    try:
        from unpack_bootimg import unpack_bootimg
    finally:
        sys.path.pop(0)

    check_digest(product / "kernel", kernel_sha256)
    subprocess.run([sys.executable, "-B", Path(__file__).parent / "kernel/check_wifi_modules.py",
                    product / "kernel", KERNEL_DIR], check=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name, payload, source in (
            ("boot", "kernel", "kernel"), ("init_boot", "ramdisk", "ramdisk.img")
        ):
            directory = Path(tmp) / name
            info = unpack_bootimg(product / f"{name}.img", str(directory))
            verify_boot_header(name, info, security_patch)
            if any(word.startswith("initcall_blacklist=") and "mwifiex" in word
                   for word in info.cmdline.split()):
                raise ValueError("Marvell initcall blacklist prevents the Wi-Fi test")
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
        built_init = out / ("soong/.intermediates/system/core/init/init_first_stage/"
                            "android_ramdisk_x86_64_jaguar/init")
        subprocess.run(["cmp", built_init, init], check=True)
        with gzip.open(archive, "rb") as stream:
            if stream.read(6) != b"070701":
                raise ValueError("Expected Android's gzip-compressed newc ramdisk")
        entries = subprocess.check_output(["bsdtar", "-tf", archive], text=True).splitlines()
        if any(Path(entry) == Path("force_debuggable") for entry in entries):
            raise ValueError("Unexpected debug ramdisk marker in init_boot.img")
        fstabs = [entry for entry in entries if Path(entry).name.startswith("fstab.")]
        print("Ramdisk fstab candidates:", fstabs or "none")
        fstab_name = "first_stage_ramdisk/system/etc/fstab.android-desktop"
        if fstab_name not in entries:
            raise ValueError(f"Missing {fstab_name} in init_boot ramdisk")
        packed_fstab = subprocess.check_output(
            ["bsdtar", "-xOf", archive, fstab_name]
        )
        expected_fstab = (top / "device/sony/ps4/fstab.android-desktop").read_bytes()
        if packed_fstab != expected_fstab:
            raise ValueError("Packed first-stage fstab differs from the PS4 product fstab")
        print("Packed first-stage fstab matches the PS4 product fstab")
        if "init.android-desktop.rc" in entries:
            raise ValueError("Stale second-stage mount actions in first-stage ramdisk")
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
        elf = subprocess.check_output(["readelf", "-h", "-l", "-d", init], text=True,
                                      env={**os.environ, "LC_ALL": "C"})
        if "ELF64" not in elf or "X86-64" not in elf or "INTERP" in elf or "(NEEDED)" in elf:
            raise ValueError("Expected a static 64-bit x86 first-stage init")
        print("Packed /init matches Soong's static x86_64 init_first_stage")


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


# init's LoadProperties ends lines only at '\n' and trims C-locale isspace().
C_SPACE = " \t\n\v\f\r"


def property_values(text, key):
    values = []
    for line in text.split("\n"):
        lhs, sep, rhs = line.partition("=")
        if sep and lhs.strip(C_SPACE) == key:
            values.append(rhs.strip(C_SPACE))
    return values


ALLOWED_ABILISTS = (
    "x86_64",
    "x86_64,arm64-v8a",
    "x86_64,x86,arm64-v8a,armeabi-v7a,armeabi",
)


def verify_properties(path, expected):
    # Decode without universal newlines so '\r' stays inside a line, as in init.
    text = path.read_bytes().decode()
    for key, value in expected.items():
        matches = property_values(text, key)
        allowed = value if isinstance(value, tuple) else (value,)
        if len(matches) != 1 or matches[0] not in allowed:
            raise ValueError(f"Unexpected {key} in {path}: {matches}")


def verify_no_overrides(files, expected):
    """Require later-loaded property files to leave the expected values in force.

    files maps a name to the file's text, or None when the file is absent."""
    for name, text in files.items():
        if text is None:
            continue
        # init follows import lines into files this check does not read.
        if any(line.split()[:1] == ["import"] for line in text.splitlines()):
            raise ValueError(f"Unexpected import in {name}")
        for key, value in expected.items():
            allowed = value if isinstance(value, tuple) else (value,)
            values = property_values(text, key)
            if any(other not in allowed for other in values):
                raise ValueError(f"{name} overrides {key}={value} with {values}")


# Check the shipping API separately from the platform SDK in system/build.prop.
VENDOR_PROPERTIES = {
    "persist.sys.dalvik.vm.lib.2": "libart.so",
    "ro.sf.lcd_density": "160",
    "wifi.interface": "wlan0",
    "ro.product.first_api_level": "37",
    "ro.board.api_level": "202604",
    "ro.hardware.vulkan": "radeon",
    "ro.hardware.egl": "mesa",
    "dalvik.vm.heapgrowthlimit": "192m",
    "dalvik.vm.heapsize": "512m",
}


def system_properties(security_patch, adb_auth_required=False, build_type="eng"):
    return {
        "ro.product.system.name": "ps4_android",
        "ro.product.system.model": "PlayStation 4",
        "ro.product.system.device": "ps4",
        "ro.system.product.cpu.abilist": ALLOWED_ABILISTS,
        "ro.build.version.release": "17",
        "ro.build.version.sdk": "37",
        "ro.build.version.security_patch": security_patch,
        "ro.build.type": build_type,
        "ro.adb.secure": "1" if adb_auth_required else "0",
        "sys.use_memfd": "true",
        "ro.config.batteryless": "true",
    }


def verify_vendor_properties(path):
    verify_properties(path, VENDOR_PROPERTIES)


def verify_build_number(system_text, vendor_text):
    """Require the vendor label to match the system label.

    Make does not regenerate vendor/build.prop when only BUILD_NUMBER changes."""
    system = property_values(system_text, "ro.system.build.version.incremental")
    vendor = property_values(vendor_text, "ro.vendor.build.version.incremental")
    if len(system) != 1 or not system[0] or vendor != system:
        raise ValueError(f"Stale vendor build number: system {system}, vendor {vendor}")


def verify_system_properties(path, security_patch, adb_auth_required=False, build_type="eng"):
    verify_properties(path, system_properties(security_patch, adb_auth_required, build_type))


def erofs_lookup(image, path):
    """Return dump.erofs inode facts for path, or None when it is cleanly absent."""
    result = subprocess.run(["dump.erofs", f"--path={path}", image], capture_output=True,
                            text=True, env={**os.environ, "LC_ALL": "C"}, check=True)
    errors = [line for line in result.stderr.splitlines() if line.strip()]
    if not result.stdout.strip():
        # dump.erofs exits 0 for a missing path. Only accept its plain lookup
        # miss, and only below a real directory: a non-directory or symlink
        # component is parsed as a directory block, which usually prints other
        # errors but depends on the bytes it holds.
        if errors == [f"<E> erofs: read inode failed @ {path}"]:
            parent = path.rstrip("/").rpartition("/")[0] or "/"
            facts = erofs_lookup(image, parent) if parent != path else None
            if facts is None:
                return None
            if facts["type"] != "directory":
                raise ValueError(f"Cannot resolve {path} in {image}: {parent} is a {facts['type']}")
            return None
        raise ValueError(f"Cannot resolve {path} in {image}: {errors}")
    if errors:
        raise ValueError(f"dump.erofs reported errors for {path}: {errors}")
    fields = {}
    for pattern, key in ((r"^Size: (\d+)\s+On-disk size: \d+\s+(\S.*)$", "size"),
                         (r"^NID: (\d+)\s", "nid"),
                         (r"\sXattr size: (\d+)$", "xattr_size")):
        match = re.search(pattern, result.stdout, re.MULTILINE)
        if not match:
            raise ValueError(f"Unexpected dump.erofs output for {path}")
        fields[key] = int(match.group(1))
        if key == "size":
            fields["type"] = match.group(2)
    return fields


def erofs_xattrs(stream, nid):
    """Decode one inode's xattrs from an Android 17 EROFS image.

    Returns (i_mode, i_size, ibody size, {(name index, name): value})."""
    def read(offset, size):
        stream.seek(offset)
        data = stream.read(size)
        if len(data) != size:
            raise ValueError("Truncated EROFS image")
        return data

    sb = read(EROFS_SUPER_OFFSET, 128)
    magic, = struct.unpack_from("<I", sb, 0)
    blkszbits = sb[12]
    meta_blkaddr, xattr_blkaddr = struct.unpack_from("<II", sb, 40)
    incompat, = struct.unpack_from("<I", sb, 80)
    if magic != EROFS_MAGIC or not 9 <= blkszbits <= 16:
        raise ValueError("Not an EROFS image")
    if incompat & ~EROFS_KNOWN_INCOMPAT:
        raise ValueError(f"Unsupported EROFS incompatible features {incompat:#x}")

    base = (meta_blkaddr << blkszbits) + (nid << 5)
    i_format, icount, i_mode = struct.unpack("<HHH", read(base, 6))
    if i_format & 1:
        size, = struct.unpack("<Q", read(base + 8, 8))
        position = base + 64
    else:
        size, = struct.unpack("<I", read(base + 8, 4))
        position = base + 32
    if not icount:
        return i_mode, size, 0, {}
    ibody = 12 + (icount - 1) * 4
    end = position + ibody

    xattrs = {}

    def entry(offset, limit):
        name_len, index, value_size = struct.unpack("<BBH", read(offset, 4))
        length = 4 + name_len + value_size
        if offset + length > limit:
            raise ValueError("Malformed EROFS xattr entry")
        if index & EROFS_LONG_PREFIX:
            raise ValueError("Unsupported EROFS long xattr name prefix")
        body = read(offset + 4, name_len + value_size)
        key = (index, body[:name_len])
        if key in xattrs:
            raise ValueError(f"Duplicate EROFS xattr {key}")
        xattrs[key] = body[name_len:]
        return offset + (length + 3) // 4 * 4

    shared_count = read(position + 4, 1)[0]
    if 12 + shared_count * 4 > ibody:
        raise ValueError("Malformed EROFS xattr header")
    shared = struct.unpack(f"<{shared_count}I", read(position + 12, shared_count * 4))
    for xattr_id in shared:
        start = (xattr_blkaddr << blkszbits) + xattr_id * 4
        entry(start, start + 4 + 255 + 65535)
    offset = position + 12 + shared_count * 4
    while offset < end:
        offset = entry(offset, end)
    return i_mode, size, ibody, xattrs


def selinux_label(image, path):
    """Return the packed security.selinux label of a regular file in system.img."""
    facts = erofs_lookup(image, path)
    if facts is None:
        raise ValueError(f"Missing {path} in {image}")
    with open(image, "rb") as stream:
        mode, size, ibody, xattrs = erofs_xattrs(stream, facts["nid"])
    # Cross-check the decoder against erofs-utils' own view of the inode.
    if (size, ibody) != (facts["size"], facts["xattr_size"]):
        raise ValueError(f"EROFS inode decode disagrees with dump.erofs for {path}")
    if not stat.S_ISREG(mode) or facts["type"] != "regular file":
        raise ValueError(f"Expected a regular file at {path}")
    value = xattrs.get((EROFS_XATTR_INDEX_SECURITY, b"selinux"))
    if value is None:
        raise ValueError(f"No SELinux label on {path} in {image}")
    return value.rstrip(b"\0").decode("ascii")


def verify_selinux_labels(image):
    for relative, expected in SELINUX_LABELS.items():
        label = selinux_label(image, f"/system/{relative}")
        if label != expected:
            raise ValueError(f"/system/{relative} is labeled {label}, expected {expected}")
        print(f"system.img labels /system/{relative} {label}")


def packed_text(image, path):
    facts = erofs_lookup(image, path)
    if facts is None:
        return None
    if facts["type"] != "regular file":
        raise ValueError(f"Expected a regular file at {path} in {image}")
    return subprocess.check_output(
        [dump_erofs_with_cat(image), "--cat", f"--path={path}", image]
    ).decode()


@lru_cache(maxsize=1)
def dump_erofs_with_cat(image):
    """Find a dump.erofs that can extract file bytes, not just inode metadata.

    lunch prepends AOSP's host tools to PATH. Some pinned Android builds carry
    an older dump.erofs without --cat, while the host's installed erofs-utils
    provides it. Probe candidates instead of trusting PATH's first match.
    """
    configured = os.environ.get("PS4_DUMP_EROFS")
    candidates = []
    if configured:
        candidate = shutil.which(configured) or configured
        candidates.append(candidate)
    else:
        for directory in os.environ.get("PATH", "").split(os.pathsep):
            candidate = str(Path(directory or ".") / "dump.erofs")
            if candidate not in candidates:
                candidates.append(candidate)

    for candidate in candidates:
        if not os.path.isfile(candidate) or not os.access(candidate, os.X_OK):
            continue
        result = subprocess.run(
            [candidate, "--help"], capture_output=True, text=True,
            env={**os.environ, "LC_ALL": "C"},
        )
        help_text = result.stdout + result.stderr
        if result.returncode == 0 and re.search(r"(^|\s)--cat(?:[=,\s]|$)", help_text):
            probe = subprocess.run(
                [candidate, "--cat", "--path=/system/build.prop", str(image)],
                capture_output=True, env={**os.environ, "LC_ALL": "C"},
            )
            if probe.returncode == 0 and probe.stdout:
                return candidate
        if configured:
            raise ValueError(
                f"PS4_DUMP_EROFS cannot extract /system/build.prop: {candidate}; "
                "select a compatible erofs-utils binary"
            )
    raise ValueError(
        "No dump.erofs with --cat support was found on PATH. "
        "Install a compatible erofs-utils build or set PS4_DUMP_EROFS."
    )


def verify_mount_actions(mount_rc, resize_rc):
    commands = [line.strip() for line in mount_rc.splitlines()
                if line.strip() and not line.lstrip().startswith("#")]
    if commands != [
        "on init",
        "write /sys/block/zram0/comp_algorithm lz4",
        "write /proc/sys/vm/page-cluster 0",
        "write /proc/sys/vm/swappiness 100",
        "write /proc/sys/vm/watermark_scale_factor 125",
        "write /proc/sys/vm/dirty_background_ratio 5",
        "write /proc/sys/vm/dirty_ratio 15",
        "on fs",
        "mount_all /system/etc/fstab.android-desktop --early",
        "on late-fs",
        "exec_start ps4-resize-userdata",
        "mount_all /system/etc/fstab.android-desktop --late",
        "swapon_all /system/etc/fstab.android-desktop",
        "on early-init",
        "setprop sys.use_memfd true",
    ]:
        raise ValueError("Expected early mounts and offline resize before late mounts")
    service = "service ps4-resize-userdata /system/bin/resize2fs /dev/block/by-name/userdata"
    if service not in resize_rc.splitlines() or not {"disabled", "oneshot"} <= {
        line.strip() for line in resize_rc.splitlines()
    }:
        raise ValueError("Missing one-shot userdata resize service")


def verify_service_contexts(text):
    required = {
        "mapper/minigbm": "hal_graphics_mapper_service",
        "android.hardware.security.sharedsecret.ISharedSecret/gatekeeper": "hal_gatekeeper_service",
    }
    rows = [line.partition("#")[0].split() for line in (text or "").splitlines()]
    for name, kind in required.items():
        matches = [row for row in rows if row and row[0] == name]
        if matches != [[name, f"u:object_r:{kind}:s0"]]:
            raise ValueError(f"Missing, wrong or duplicate service label for {name}")


def verify_audio_services(root):
    manifest = ET.parse(root / "etc/vintf/android.hardware.audio.service-aidl.xml")
    declared = {(hal.findtext("name"), fq.text)
                for hal in manifest.findall("./hal[@format='aidl']") for fq in hal.findall("fqname")}
    required = {("android.hardware.audio.core", name) for name in
                ("IModule/default", "IModule/r_submix", "IModule/bluetooth", "IConfig/default")}
    required.add(("android.hardware.audio.effect", "IFactory/default"))
    if missing := required - declared:
        raise ValueError(f"Missing AIDL audio declarations: {sorted(missing)}")
    rc = (root / "etc/android.hardware.audio.service-aidl.example.rc").read_text()
    for service, binary in (("vendor.audio-hal-aidl", "android.hardware.audio.service-aidl.example"),
                            ("vendor.audio-effect-hal-aidl",
                             "android.hardware.audio.effect.service-aidl.example")):
        exe = root / "bin/hw" / binary
        command = ["service", service, f"/apex/com.android.hardware.audio/bin/hw/{binary}"]
        if not any(line.split() == command for line in rc.splitlines()) or not exe.is_file():
            raise ValueError(f"Missing audio service or binary: {service}")
        with exe.open("rb") as stream:
            if stream.read(4) != b"\x7fELF":
                raise ValueError(f"Invalid audio binary: {binary}")


def verify_radio_services(system):
    """Check that Android Wi-Fi and Bluetooth services are packed and declared."""
    manifest_path = system / "vendor/etc/vintf/manifest.xml"
    fragment_dir = manifest_path.parent / "manifest"
    manifest_paths = [manifest_path]
    if fragment_dir.is_dir():
        manifest_paths.extend(sorted(fragment_dir.glob("*.xml")))
    declarations = set()
    try:
        for path in manifest_paths:
            manifest = ET.parse(path).getroot()
            for hal in manifest.findall("hal"):
                name = hal.findtext("name")
                for entry in hal.findall("fqname"):
                    if name and entry.text:
                        declarations.add((name, entry.text))
                for interface in hal.findall("interface"):
                    interface_name = interface.findtext("name")
                    for instance in interface.findall("instance"):
                        if name and interface_name and instance.text:
                            declarations.add((name, f"{interface_name}/{instance.text}"))
    except (OSError, ET.ParseError) as error:
        raise ValueError(f"Invalid radio VINTF manifest: {error}") from error
    # An advertised stub prevents WifiNative from using the existing wlan0.
    if any(name == "android.hardware.wifi" for name, _ in declarations):
        raise ValueError("Unexpected IWifi vendor HAL on the nl80211 product")
    required_hals = (
        ("android.hardware.wifi.supplicant", "ISupplicant/default"),
        ("android.hardware.bluetooth", "IBluetoothHci/default"),
    )
    for name, fqname in required_hals:
        if (name, fqname) not in declarations:
            raise ValueError(f"Missing radio VINTF declaration {name}/{fqname}")

    for binary in ("wpa_supplicant",
                   "android.hardware.bluetooth-service.default"):
        path = system / "vendor/bin/hw" / binary
        try:
            with path.open("rb") as stream:
                if stream.read(4) != b"\x7fELF":
                    raise ValueError(f"Invalid radio HAL binary: {path}")
        except OSError as error:
            raise ValueError(f"Missing radio HAL binary: {path}") from error

    for feature in ("wifi", "bluetooth", "bluetooth_le"):
        path = system / f"vendor/etc/permissions/android.hardware.{feature}.xml"
        try:
            root = ET.parse(path).getroot()
        except (OSError, ET.ParseError) as error:
            raise ValueError(f"Invalid radio feature declaration {path}: {error}") from error
        if not any(item.get("name") == f"android.hardware.{feature}"
                   for item in root.findall("feature")):
            raise ValueError(f"Missing Android feature android.hardware.{feature}")

    # VINTF advertises the instance but init needs a lazy service mapping too.
    init = system / "vendor/etc/init"
    rc = init / "android.hardware.wifi.supplicant-service.rc"
    try:
        lines = [line.split() for line in rc.read_text().splitlines()]
    except OSError as error:
        raise ValueError(f"Missing Wi-Fi supplicant init service: {rc}") from error
    service = ["service", "wpa_supplicant", "/vendor/bin/hw/wpa_supplicant"]
    interface = ["interface", "aidl", "android.hardware.wifi.supplicant.ISupplicant/default"]
    in_supplicant = False
    for line in lines:
        if not line or line[0].startswith("#"):
            continue
        if line[0] in ("service", "on", "import"):
            in_supplicant = line[:3] == service
        elif in_supplicant and line == interface:
            break
    else:
        raise ValueError("Missing Wi-Fi supplicant init service or AIDL interface")

    supplicant = system / "vendor/etc/wifi/wpa_supplicant.conf"
    try:
        config = supplicant.read_text()
    except OSError as error:
        raise ValueError(f"Missing Wi-Fi supplicant config: {supplicant}") from error
    for setting in ("update_config=1", "eapol_version=1", "ap_scan=1"):
        if setting not in config.splitlines():
            raise ValueError(f"Missing Wi-Fi supplicant setting {setting}")
    # Without this the supplicant takes wlan0 for Wi-Fi Direct and Wi-Fi never starts.
    overlay = supplicant.with_name("wpa_supplicant_overlay.conf")
    if not overlay.is_file() or "p2p_disabled=1" not in overlay.read_text().splitlines():
        raise ValueError(f"Wi-Fi Direct must be off in {overlay}")
    print("Verified packed Wi-Fi and Bluetooth services, VINTF and feature declarations")


def verify_desktop_app_policy(path):
    """Check the AOSP app list for the foreground full user on headless boot."""
    root = ET.parse(path).getroot()
    for package in ("com.android.camera2", "com.android.calendar", "com.android.inputmethod.latin",
                    "com.android.deskclock", "com.android.contacts", "com.android.gallery3d"):
        rules = root.findall(f"install-in-user-type[@package='{package}']")
        for tag, required in (("install-in", True), ("do-not-install-in", False)):
            found = any(rule.find(f"{tag}[@user-type='FULL']") is not None for rule in rules)
            if found != required:
                raise ValueError(f"Desktop FULL user policy for {package} failed at {tag}")


def verify_system(out, product, security_patch, adb_key=None, ruby_services=False,
                  adb_auth_required=False, build_type="eng"):
    # This product nests product, system_ext and vendor in /system.
    image = product / "system.img"
    subprocess.run(["fsck.erofs", image], check=True)

    def compare(relative, source=None, *, allow_empty=False):
        installed = product / "system" / relative
        if not installed.is_file() or (not allow_empty and not installed.stat().st_size):
            raise ValueError(f"Missing or empty {installed}")
        if source is not None:
            subprocess.run(["cmp", source, installed], check=True)
        packed = subprocess.check_output(
            [dump_erofs_with_cat(image), "--cat", f"--path=/system/{relative}", image]
        )
        if packed != installed.read_bytes():
            raise ValueError(f"system.img differs from {installed}")
        print(f"system.img matches /system/{relative}")

    animation = RUBY / "bootanimation.zip"
    lock = (RUBY / "bootanimation.sha256").read_text().split()
    if len(lock) != 2 or lock[1] != animation.name:
        raise ValueError("Invalid Ruby boot animation SHA-256 lock")
    verify_boot_animation(animation, lock[0])
    compare("product/media/bootanimation.zip", RUBY.parent / "desktop/media/bootanimation.zip")
    compare("build.prop")
    compare("product/etc/build.prop")
    verify_properties(product / "system/build.prop", {"fw.max_users": "2"})
    verify_properties(product / "system/product/etc/build.prop",
                      {"setupwizard.theme": "glif_expressive", "ro.build.characteristics": "desktop"})
    policy = "product/etc/sysconfig/preinstalled-packages-platform-handheld-product.xml"
    compare(policy)
    verify_desktop_app_policy(product / "system" / policy)
    for app in ("Camera2", "Calendar", "DeskClock", "Gallery2", "Music", "Browser2"):
        compare(f"product/app/{app}/{app}.apk")
    gboard = "product/priv-app/Ruby_LatinIMEGoogleDesktopPrebuilt/Ruby_LatinIMEGoogleDesktopPrebuilt.apk"
    if (product / "system" / gboard).is_file():
        compare(gboard)
        if erofs_lookup(image, "/system/product/app/LatinIME/LatinIME.apk"):
            raise ValueError("AOSP LatinIME must be omitted when Ruby Gboard overrides it")
    else:
        compare("product/app/LatinIME/LatinIME.apk")
    for app in ("Contacts", "SettingsIntelligence"):
        compare(f"product/priv-app/{app}/{app}.apk")
    compare("system_ext/overlay/Ps4RubyLauncherOverlay.apk")
    compare("system_ext/app/Ps4LocalSearch/Ps4LocalSearch.apk")
    compare("framework/framework-res.apk")
    compare("system_ext/priv-app/SystemUI/SystemUI.apk")
    compare("vendor/bin/hw/android.hardware.health-service.ps4")
    compare("vendor/etc/init/health.rc")
    compare("vendor/etc/vintf/manifest/health.xml")
    compare("system_ext/bin/wificond")
    compare("vendor/bin/hw/wpa_supplicant")
    compare("vendor/etc/init/android.hardware.wifi.supplicant-service.rc")
    compare("vendor/etc/init/init.ps4-wifi.rc", RUBY.parent / "wifi/init.ps4-wifi.rc")
    compare("vendor/etc/init/init.ps4-fan.rc", RUBY.parent / "init.ps4-fan.rc")
    compare("vendor/etc/init/init.ps4-ddr3.rc", RUBY.parent / "init.ps4-ddr3.rc")
    compare("vendor/etc/init/init.ps4-bluetooth.rc", RUBY.parent / "init.ps4-bluetooth.rc")
    compare("vendor/etc/init/init.ps4-performance.rc", RUBY.parent / "init.ps4-performance.rc")
    for name in ("mwifiex.ko", "mwifiex_sdio.ko"):
        compare("vendor/lib/modules/" + name, KERNEL_DIR / name)
    compare("vendor/lib/modules/modules.dep")
    compare("vendor/lib/modules/modules.load", allow_empty=True)
    if (product / "system/vendor/lib/modules/modules.load").read_text().strip():
        raise ValueError("Wi-Fi modules must not be in the boot-time load list")
    compare("vendor/bin/toolbox")
    modprobe = product / "system/vendor/bin/modprobe"
    if not modprobe.is_symlink() or os.readlink(modprobe) != "toolbox":
        raise ValueError("Vendor modprobe must link to toolbox")
    modprobe_path = "/system/vendor/bin/modprobe"
    modprobe_inode = erofs_lookup(image, modprobe_path)
    if not modprobe_inode or modprobe_inode["type"] != "symlink file":
        raise ValueError("Packed vendor modprobe must be a symlink")
    link = subprocess.check_output(
        [dump_erofs_with_cat(image), "--cat", f"--path={modprobe_path}", image])
    if link != b"toolbox":
        raise ValueError("Packed vendor modprobe must link to toolbox")
    compare("vendor/lib/modules/modules.blocklist", RUBY.parent / "wifi/modules.blocklist")
    for name in ("wpa_supplicant.conf", "wpa_supplicant_overlay.conf"):
        compare("vendor/etc/wifi/" + name, RUBY.parent / "wifi" / name)
    compare("vendor/etc/vintf/manifest/android.hardware.wifi.supplicant.xml")
    compare("lib64/libhwui.so")
    if adb_key is not None:
        compare("product/etc/security/adb_keys", adb_key)
    expected_system = system_properties(security_patch, adb_auth_required, build_type)
    verify_system_properties(product / "system/build.prop", security_patch,
                             adb_auth_required, build_type)
    compare("etc/aconfig_flags.pb")
    verify_vulkan_flags(out, product / "system/etc/aconfig_flags.pb")
    compare("vendor/build.prop")
    verify_vendor_properties(product / "system/vendor/build.prop")
    verify_build_number((product / "system/build.prop").read_bytes().decode(),
                        (product / "system/vendor/build.prop").read_bytes().decode())
    compare("apex/com.android.art.apex")
    packed_modules = sorted(path.name for path in (product / "system/apex").glob("*.capex"))
    if packed_modules:
        raise ValueError("Compressed modules slow the first start: " + ", ".join(packed_modules))
    for suffix in ("capex", "apex"):
        if erofs_lookup(image, f"/system/apex/com.android.art.debug.{suffix}"):
            raise ValueError("Unexpected debug ART APEX in the PS4 image")
    packed = {f"/system/{path}": packed_text(image, f"/system/{path}")
              for path in LATER_PROPERTY_FILES}
    verify_no_overrides(packed, expected_system)
    verify_no_overrides({name: packed[name] for name in packed
                         if name.removeprefix("/system/") in VENDOR_PROPERTY_FILES},
                        VENDOR_PROPERTIES)
    print("Later partition properties keep the system and vendor values")
    verify_selinux_labels(image)
    compare("vendor/odm/etc/selinux/odm_file_contexts", allow_empty=True)
    locks = ["17068098.sha256", "17068098-libraries.sha256"]
    if ruby_services:
        locks.append("services/17068098.sha256")
        for part, folder in (("product", "permissions"), ("product", "sysconfig"),
                             ("system_ext", "permissions")):
            name = f"ps4-ruby-{part}-{folder}.xml"
            compare(f"{part}/etc/{folder}/{name}", RUBY / "services" / name)
    for lock in locks:
        for line in (RUBY / lock).read_text().splitlines():
            digest, path = line.split()
            relative = path.removeprefix("system/")
            check_digest(product / "system" / relative, digest)
            compare(relative)
    for path in MESA:
        compare(f"vendor/lib64/{path}", out / "ps4-mesa/prebuilts" / Path(path).name)
    device = RUBY.parent
    for path in ("/metadata", "/data"):
        facts = erofs_lookup(image, path)
        if not facts or facts["type"] != "directory":
            raise ValueError(f"Missing mount directory {path} on read-only system root")
    compare("etc/fstab.android-desktop", device / "fstab.android-desktop")
    mount_rc = device / "init.android-desktop.rc"
    resize_rc = device / "init.ps4-data-resize.rc"
    for rc in (mount_rc, resize_rc):
        compare(f"etc/init/{rc.name}", rc)
    verify_mount_actions(mount_rc.read_text(), resize_rc.read_text())
    compare("etc/init/prng_seeder.rc")
    if erofs_lookup(image, "/system/system_ext/etc/init/init.ps4-prng.rc"):
        raise ValueError("Unexpected PS4 SAMU seeder override")
    compare("vendor/etc/selinux/vendor_service_contexts")
    verify_service_contexts(packed_text(image, "/system/vendor/etc/selinux/vendor_service_contexts"))
    compare("vendor/etc/audio_policy_configuration.xml", device / "audio_policy_configuration.xml")
    compare("vendor/etc/ps4_bluetooth_audio_policy_configuration.xml", device / "ps4_bluetooth_audio_policy_configuration.xml")
    vendor_contexts = packed_text(image, "/system/vendor/etc/selinux/vendor_file_contexts")
    for name in ("metadata", "userdata"):
        if not re.search(rf"^/dev/block/by-name/{name}\s+u:object_r:{name}_block_device:s0$",
                         vendor_contexts or "", re.MULTILINE):
            raise ValueError(f"Missing packed {name} block device label")
    print("Verified second-stage mounts, offline resize, metadata and userdata labels")
    for path in (
        "bin/init", "lib64/libvulkan.so", "vendor/lib64/hw/mapper.minigbm.so",
        "vendor/lib64/libminigbm_gralloc.so", "vendor/lib64/libminigbm_gralloc4_utils.so",
        "vendor/lib64/libdrm.so",
        "vendor/lib64/libdrm_amdgpu.so",
        "vendor/bin/hw/android.hardware.graphics.composer3-service.ps4",
        "vendor/bin/hw/android.hardware.graphics.allocator-service.minigbm",
        "vendor/etc/vintf/manifest.xml", "vendor/etc/vintf/compatibility_matrix.xml",
        "vendor/etc/selinux/vendor_file_contexts", "vendor/etc/selinux/precompiled_sepolicy",
        "vendor/etc/init/composer-service.rc", "vendor/etc/init/allocator.rc",
        "vendor/bin/hw/android.hardware.security.keymint-service.nonsecure",
        "vendor/etc/init/android.hardware.security.keymint-service.nonsecure.rc",
        "vendor/etc/vintf/manifest/android.hardware.security.keymint-service.xml",
        "vendor/etc/vintf/manifest/android.hardware.security.sharedsecret-service.xml",
        "vendor/etc/vintf/manifest/android.hardware.security.secureclock-service.xml",
        "vendor/apex/com.android.hardware.gatekeeper.nonsecure.apex",
        "vendor/apex/com.android.hardware.audio.apex",
        "vendor/etc/audio_effects_config.xml",
        "vendor/etc/audio_policy_volumes.xml", "vendor/etc/default_volume_tables.xml",
        "vendor/etc/r_submix_audio_policy_configuration.xml",
        "vendor/etc/ps4_bluetooth_audio_policy_configuration.xml",
        "system_ext/bin/hwservicemanager", "system_ext/etc/init/hwservicemanager.rc",
        "system_ext/bin/hw/android.hidl.allocator@1.0-service",
        "system_ext/etc/init/android.hidl.allocator@1.0-service.rc",
        "system_ext/etc/vintf/manifest/android.hidl.allocator@1.0-service.xml",
        "vendor/etc/vintf/manifest/composer-service.xml",
        "vendor/etc/vintf/manifest/allocator.xml", "vendor/etc/vintf/manifest/mapper.minigbm.xml",
        "etc/permissions/vendor.google.libraries.desktop.serviceability.xml",
        "product/etc/permissions/privapp-permissions-ps4-ruby-product.xml",
        "system_ext/etc/permissions/privapp-permissions-ps4-ruby-system_ext.xml",
    ):
        compare(path)
    verify_radio_services(product / "system")
    host = out / "host/linux-x86/bin"
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory) / "audio"
        subprocess.run([host / "deapexer", "--debugfs_path", host / "debugfs_static",
                        "--fsckerofs_path", host / "fsck.erofs", "extract",
                        product / "system/vendor/apex/com.android.hardware.audio.apex", root],
                       check=True)
        verify_audio_services(root)
    print("Checked the audio APEX service definitions, binaries and VINTF declarations")


def build_variant(variables):
    """Soong's variant, independent of the ro.build.type check in the packed image."""
    eng, debuggable = variables.get("Eng", False), variables.get("Debuggable", False)
    if not isinstance(eng, bool) or not isinstance(debuggable, bool) or eng and not debuggable:
        raise ValueError(f"Unclear build variant in Soong: Eng={eng!r}, Debuggable={debuggable!r}")
    return "eng" if eng else "userdebug" if debuggable else "user"


def adb_auth_required(variant, setting):
    # Mirror the Make default and false values in ps4_android.mk.
    if variant == "user":
        if setting is not None and setting.strip() in ("false", "0", "no"):
            raise ValueError("A user build always requires ADB authentication")
        return True
    return setting is not None and setting.strip() not in ("false", "0", "no")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("android_build_top", type=Path)
    parser.add_argument("out_dir", type=Path)
    parser.add_argument("kernel_sha256")
    parser.add_argument("--expected-adb-key", type=Path, help="Require this host public key in the packed product")
    auth = parser.add_mutually_exclusive_group()
    auth.add_argument("--allow-unauthenticated-adb", dest="adb_auth", action="store_const",
                      const="false", help="Verify ro.adb.secure=0, the eng and userdebug default")
    auth.add_argument("--require-authenticated-adb", dest="adb_auth", action="store_const",
                      const="true", help="Require ro.adb.secure=1")
    parser.set_defaults(adb_auth=os.environ.get("PS4_ADB_AUTH_REQUIRED"))
    args = parser.parse_args()
    out = args.out_dir.resolve()
    product = out / "target/product/ps4"
    variables = json.loads((out / "soong/soong.ps4_android.variables").read_text())
    variant = build_variant(variables)
    auth_required = adb_auth_required(variant, args.adb_auth)
    security_patch = date.fromisoformat(variables.get("Platform_security_patch", "")).isoformat()
    provenance = RUBY.parents[3] / "hardware/ps4/graphics/mesa/provenance.py"
    subprocess.run([sys.executable, "-B", provenance, "--verify", out / "ps4-mesa"], check=True)
    verify_boot(args.android_build_top.resolve(), out, product, args.kernel_sha256, security_patch)
    key = variables.get("AdbKeys")
    configured_key = args.android_build_top.resolve() / key if key else None
    if variant == "user" and key:
        raise ValueError("A user build must not carry an ADB key")
    if args.expected_adb_key:
        if not configured_key:
            raise ValueError("No ADB key configured in Soong. Export PS4_ADB_KEYS before lunch.")
        if configured_key.read_bytes() != args.expected_adb_key.read_bytes():
            raise ValueError("Configured ADB public key differs from the requested host key")
    services = args.android_build_top / "vendor/sony/ps4/ruby-services/Android.bp"
    verify_system(out, product, security_patch, configured_key, services.is_file(),
                  auth_required, variant)
    images = ("boot.img", "init_boot.img", "system.img")
    subprocess.run(["sha256sum", *(product / name for name in images)], check=True)
    print("Payload checks only. Verify freshness, AVB, reproducibility and loader compatibility separately.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"PS4 product verification failed: {error}")
