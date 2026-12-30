#!/usr/bin/env python3
"""Universal PS4 Android SSD flasher & userdata resizer (Linux / macOS / Windows).

Detects available physical drives (automatically excluding the active OS/boot drive),
lets the user choose their target SSD and desired Android `userdata` partition size,
rewrites both Primary and Backup GPT tables (CRC32-verified in pure Python), and
streams the pre-signed PS4 Android `.raw` (or `.raw.gz` / `.raw.xz` / `.raw.zst`) image.
"""

from __future__ import annotations

import argparse
import ctypes
from dataclasses import dataclass
import gzip
import hashlib
import io
import json
import lzma
import os
from pathlib import Path
import platform
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import time
from time import sleep
from typing import BinaryIO
import urllib.error
import urllib.request
import zlib

DEFAULT_RELEASE_REPO = "theJetsetlife/ps4-android-platform"
DEFAULT_RELEASE_ASSET = "ps4-android17-cp2a-eng.raw.zst"

SECTOR = 512
KIB = 1024
MIB = 1024**2
GIB = 1024**3

DATA_START_LBA = 35115008
MIN_USERDATA_GIB = 2
MAX_EXT4_32BIT_BYTES = (2**32 - 1) * 4096
GPT_HEADER_MAGIC = b"EFI PART"
GPT_ENTRY_COUNT = 128
GPT_ENTRY_SIZE = 128
GPT_ENTRY_SECTORS = (GPT_ENTRY_COUNT * GPT_ENTRY_SIZE) // SECTOR  # 32 sectors
GPT_FIRST_USABLE_LBA = 34
CHUNK_BYTES = 4 * MIB

SYSTEM_MOUNT_PREFIXES = (
    "/",
    "/boot",
    "/boot/efi",
    "/efi",
    "/home",
    "/usr",
    "/var",
    "/nix",
    "/etc",
    "/opt",
    "/System",
    "/Library",
)


@dataclass(frozen=True)
class CandidateDrive:
    path: str
    write_path: str
    name: str
    size_bytes: int
    sector_size: int
    model: str
    bus: str
    removable: bool
    mounted_points: tuple[str, ...] = ()
    is_system: bool = False
    read_only: bool = False

    @property
    def max_userdata_gib(self) -> int:
        if self.sector_size != SECTOR:
            return 0
        return max_userdata_gib_for_bytes(self.size_bytes)


@dataclass(frozen=True)
class SourceImageInfo:
    mbr: bytes
    header: bytes
    entries: bytes
    payload_bytes: int
    seed_userdata_sectors: int


def max_userdata_gib_for_bytes(disk_bytes: int) -> int:
    """Return maximum whole-GiB userdata capacity leaving room for backup GPT."""
    total_sectors = disk_bytes // SECTOR
    min_required_sectors = DATA_START_LBA + (MIN_USERDATA_GIB * GIB // SECTOR) + GPT_ENTRY_SECTORS + 1
    if total_sectors < min_required_sectors:
        return 0
    usable_sectors = total_sectors - DATA_START_LBA - (GPT_ENTRY_SECTORS + 1)
    usable_bytes = min(usable_sectors * SECTOR, MAX_EXT4_32BIT_BYTES)
    return int(usable_bytes // GIB)


def gpt_crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def parse_and_validate_gpt_prefix(prefix: bytes) -> SourceImageInfo:
    """Validate the first 34 sectors (MBR + Primary GPT Header + 128 Entries) of a PS4 .raw."""
    need = GPT_FIRST_USABLE_LBA * SECTOR
    if len(prefix) < need:
        raise ValueError(f"Image too short for GPT prefix ({len(prefix)} < {need} bytes)")
    mbr = prefix[:SECTOR]
    if mbr[510:512] != b"\x55\xaa":
        raise ValueError("Missing protective MBR signature (0x55AA)")
    header = prefix[SECTOR : 2 * SECTOR]
    if header[:8] != GPT_HEADER_MAGIC:
        raise ValueError("Missing Primary GPT 'EFI PART' signature at LBA 1")
    header_size = struct.unpack_from("<I", header, 12)[0]
    if header_size < 92 or header_size > SECTOR:
        raise ValueError(f"Invalid GPT header size: {header_size}")
    stored_hcrc = struct.unpack_from("<I", header, 16)[0]
    zeroed = bytearray(header[:header_size])
    struct.pack_into("<I", zeroed, 16, 0)
    if gpt_crc32(bytes(zeroed)) != stored_hcrc:
        raise ValueError("Corrupt source image: Primary GPT header CRC32 mismatch")

    num_entries, entry_size, stored_ecrc = struct.unpack_from("<III", header, 80)
    if num_entries != GPT_ENTRY_COUNT or entry_size != GPT_ENTRY_SIZE:
        raise ValueError(f"Unexpected GPT entry geometry ({num_entries} x {entry_size})")
    entries = prefix[2 * SECTOR : (2 + GPT_ENTRY_SECTORS) * SECTOR]
    if gpt_crc32(entries) != stored_ecrc:
        raise ValueError("Corrupt source image: Primary GPT partition array CRC32 mismatch")

    entry0 = entries[:GPT_ENTRY_SIZE]
    start_lba, end_lba = struct.unpack_from("<QQ", entry0, 32)
    part_name = entry0[56:128].decode("utf-16le", errors="replace").rstrip("\x00")
    if part_name != "userdata" or start_lba != DATA_START_LBA or end_lba < start_lba:
        raise ValueError(
            f"Unexpected PS4 GPT layout: partition 1 is {part_name!r} at LBA {start_lba} "
            f"(expected 'userdata' at LBA {DATA_START_LBA})"
        )
    seed_sectors = end_lba - start_lba + 1
    payload_bytes = (DATA_START_LBA + seed_sectors) * SECTOR
    return SourceImageInfo(
        mbr=mbr,
        header=header,
        entries=entries,
        payload_bytes=payload_bytes,
        seed_userdata_sectors=seed_sectors,
    )


def build_resized_gpt(
    info: SourceImageInfo, disk_bytes: int, userdata_gib: int
) -> tuple[bytes, bytes]:
    """Build (primary_34_sectors, backup_33_sectors) for target disk_bytes and userdata_gib."""
    if disk_bytes % SECTOR != 0:
        raise ValueError(f"Target size ({disk_bytes} bytes) is not a multiple of {SECTOR}-byte sectors")
    max_gib = max_userdata_gib_for_bytes(disk_bytes)
    if max_gib < MIN_USERDATA_GIB:
        raise ValueError(
            f"Target drive ({disk_bytes / GIB:.2f} GiB) is too small; needs at least "
            f"{(DATA_START_LBA * SECTOR) / GIB + MIN_USERDATA_GIB:.2f} GiB"
        )
    if not (MIN_USERDATA_GIB <= userdata_gib <= max_gib):
        raise ValueError(f"userdata size must be between {MIN_USERDATA_GIB} and {max_gib} GiB (got {userdata_gib})")

    total_sectors = disk_bytes // SECTOR
    userdata_sectors = (userdata_gib * GIB) // SECTOR
    if userdata_sectors < info.seed_userdata_sectors:
        raise ValueError("Requested userdata size is smaller than the image's filesystem seed")
    new_end_lba = DATA_START_LBA + userdata_sectors - 1
    last_usable_lba = total_sectors - 1 - GPT_ENTRY_SECTORS
    if new_end_lba > last_usable_lba:
        raise ValueError("userdata partition exceeds last usable LBA")

    # 1. Protective MBR (LBA 0): update partition 1 protective span.
    mbr = bytearray(info.mbr)
    span = min(total_sectors - 1, 0xFFFFFFFF)
    mbr[446 + 4] = 0xEE
    if total_sectors - 1 >= 16450560:
        mbr[446 + 5 : 446 + 8] = b"\xfe\xff\xff"
    struct.pack_into("<II", mbr, 446 + 8, 1, span)
    mbr[510:512] = b"\x55\xaa"

    # 2. Partition entries: update entry 0 (userdata) ending LBA & recompute CRC32.
    entries = bytearray(info.entries)
    struct.pack_into("<Q", entries, 40, new_end_lba)
    entries_bytes = bytes(entries)
    entries_crc = gpt_crc32(entries_bytes)

    # 3. Primary GPT header (LBA 1).
    header_size = struct.unpack_from("<I", info.header, 12)[0]
    primary_hdr = bytearray(SECTOR)
    primary_hdr[:header_size] = info.header[:header_size]
    struct.pack_into("<I", primary_hdr, 16, 0)  # zero CRC field
    struct.pack_into("<Q", primary_hdr, 24, 1)  # current_lba
    struct.pack_into("<Q", primary_hdr, 32, total_sectors - 1)  # backup_lba
    struct.pack_into("<Q", primary_hdr, 40, GPT_FIRST_USABLE_LBA)  # first_usable_lba
    struct.pack_into("<Q", primary_hdr, 48, last_usable_lba)  # last_usable_lba
    struct.pack_into("<Q", primary_hdr, 72, 2)  # partition_entries_lba
    struct.pack_into("<I", primary_hdr, 88, entries_crc)
    struct.pack_into("<I", primary_hdr, 16, gpt_crc32(bytes(primary_hdr[:header_size])))

    # 4. Backup GPT header (final LBA = total_sectors - 1).
    backup_entries_lba = total_sectors - 1 - GPT_ENTRY_SECTORS
    backup_hdr = bytearray(primary_hdr)
    struct.pack_into("<I", backup_hdr, 16, 0)
    struct.pack_into("<Q", backup_hdr, 24, total_sectors - 1)  # current_lba
    struct.pack_into("<Q", backup_hdr, 32, 1)  # backup_lba
    struct.pack_into("<Q", backup_hdr, 72, backup_entries_lba)  # partition_entries_lba
    struct.pack_into("<I", backup_hdr, 16, gpt_crc32(bytes(backup_hdr[:header_size])))

    primary_blob = bytes(mbr) + bytes(primary_hdr) + entries_bytes
    backup_blob = entries_bytes + bytes(backup_hdr)
    assert len(primary_blob) == GPT_FIRST_USABLE_LBA * SECTOR
    assert len(backup_blob) == (GPT_ENTRY_SECTORS + 1) * SECTOR
    return primary_blob, backup_blob


def verify_written_gpt(fd: int, disk_bytes: int, expected_userdata_gib: int) -> None:
    """Read back Primary and Backup GPT directly from fd and verify CRCs and userdata size."""
    os.lseek(fd, 0, os.SEEK_SET)
    primary = os.read(fd, GPT_FIRST_USABLE_LBA * SECTOR)
    info = parse_and_validate_gpt_prefix(primary)
    expected_sectors = (expected_userdata_gib * GIB) // SECTOR
    if info.seed_userdata_sectors != expected_sectors:
        raise ValueError(
            f"Primary GPT readback userdata sectors mismatch ({info.seed_userdata_sectors} != {expected_sectors})"
        )

    backup_size = (GPT_ENTRY_SECTORS + 1) * SECTOR
    os.lseek(fd, disk_bytes - backup_size, os.SEEK_SET)
    backup = os.read(fd, backup_size)
    if len(backup) != backup_size:
        raise ValueError("Short read verifying Backup GPT at end of target")
    b_entries = backup[: GPT_ENTRY_SECTORS * SECTOR]
    b_hdr = backup[GPT_ENTRY_SECTORS * SECTOR :]
    if b_hdr[:8] != GPT_HEADER_MAGIC:
        raise ValueError("Missing Backup GPT 'EFI PART' signature at final LBA")
    hsize = struct.unpack_from("<I", b_hdr, 12)[0]
    stored_hcrc = struct.unpack_from("<I", b_hdr, 16)[0]
    tmp = bytearray(b_hdr[:hsize])
    struct.pack_into("<I", tmp, 16, 0)
    if gpt_crc32(bytes(tmp)) != stored_hcrc:
        raise ValueError("Backup GPT header CRC32 mismatch on readback")
    stored_ecrc = struct.unpack_from("<I", b_hdr, 88)[0]
    if gpt_crc32(b_entries) != stored_ecrc or b_entries != primary[2 * SECTOR :]:
        raise ValueError("Backup GPT partition entries mismatch on readback")


class ZstdStream:
    """Stream .zst files using stdlib compression.zstd (Python 3.14+), zstandard, or zstd CLI."""

    def __init__(self, path: Path):
        self._proc: subprocess.Popen[bytes] | None = None
        self._raw_file: BinaryIO | None = None
        self._stream: BinaryIO
        try:
            from compression import zstd as std_zstd  # type: ignore[import-not-found]

            self._stream = std_zstd.open(path, "rb")
        except ImportError:
            try:
                import zstandard  # type: ignore[import-not-found]

                self._raw_file = path.open("rb")
                self._stream = zstandard.ZstdDecompressor().stream_reader(self._raw_file)
            except ImportError:
                exe = shutil.which("zstd")
                if not exe:
                    raise RuntimeError(
                        "Install 'zstd', 'pip install zstandard', or use Python 3.14+ to flash .zst images"
                    )
                self._proc = subprocess.Popen([exe, "-dc", str(path)], stdout=subprocess.PIPE)
                assert self._proc.stdout is not None
                self._stream = self._proc.stdout

    def read(self, n: int = -1) -> bytes:
        return self._stream.read(n)

    def close(self) -> None:
        self._stream.close()
        if self._raw_file is not None:
            self._raw_file.close()
        if self._proc is not None:
            self._proc.terminate()
            self._proc.wait()

    def __enter__(self) -> "ZstdStream":
        return self

    def __exit__(self, *exc: object) -> None:
        self.close()


def _release_asset_url(asset: str, tag: str = "latest", repo: str = DEFAULT_RELEASE_REPO) -> str:
    if tag == "latest":
        return f"https://github.com/{repo}/releases/latest/download/{asset}"
    return f"https://github.com/{repo}/releases/download/{tag}/{asset}"


def _download_file(url: str, dest: Path, *, required: bool = True) -> bool:
    tmp = dest.with_suffix(dest.suffix + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": "ps4-android-flasher/2.0"})
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            total = int(resp.headers.get("Content-Length") or 0)
            written = 0
            start = time.monotonic()
            with tmp.open("wb") as out:
                while True:
                    chunk = resp.read(1024 * 1024)
                    if not chunk:
                        break
                    out.write(chunk)
                    written += len(chunk)
                    if total > 0:
                        elapsed = max(time.monotonic() - start, 0.001)
                        pct = (written * 100.0) / total
                        mib_s = (written / MIB) / elapsed
                        print(
                            f"\rDownloading {dest.name}: {pct:5.1f}% "
                            f"({written / MIB:.1f}/{total / MIB:.1f} MiB, {mib_s:.1f} MiB/s)",
                            end="",
                            flush=True,
                        )
            if total > 0:
                print()
        tmp.replace(dest)
        return True
    except (urllib.error.URLError, OSError) as exc:
        if tmp.exists():
            tmp.unlink()
        if required:
            raise RuntimeError(f"Failed to download {url}: {exc}") from exc
        return False


def reassemble_split_parts(first_part: Path) -> Path:
    """Join <name>.part00, .part01, ... into <name> if not already assembled."""
    name = first_part.name
    if not name.endswith(".part00"):
        return first_part
    base = first_part.with_name(name[: -len(".part00")])
    parts: list[Path] = []
    idx = 0
    while True:
        cand = first_part.with_name(f"{base.name}.part{idx:02d}")
        if not cand.is_file():
            break
        parts.append(cand)
        idx += 1
    if not parts:
        return first_part
    total_bytes = sum(p.stat().st_size for p in parts)
    if base.is_file() and base.stat().st_size == total_bytes:
        return base
    print(f"Reassembling {len(parts)} parts into {base.name} ({total_bytes / GIB:.2f} GiB) ...")
    tmp = base.with_suffix(base.suffix + ".part")
    written = 0
    with tmp.open("wb") as out:
        for p in parts:
            with p.open("rb") as src:
                while True:
                    buf = src.read(CHUNK_BYTES)
                    if not buf:
                        break
                    out.write(buf)
                    written += len(buf)
    tmp.replace(base)
    print(f"Reassembled {base.name} ({written / GIB:.2f} GiB).")
    return base


def download_release_image(
    dest_dir: Path, *, tag: str = "latest", repo: str = DEFAULT_RELEASE_REPO
) -> Path:
    dest_dir.mkdir(parents=True, exist_ok=True)
    image_path = dest_dir / DEFAULT_RELEASE_ASSET
    sha_path = dest_dir / (DEFAULT_RELEASE_ASSET + ".sha256")
    print(f"Downloading {DEFAULT_RELEASE_ASSET} from GitHub release ({tag}) ...")
    _download_file(_release_asset_url(sha_path.name, tag=tag, repo=repo), sha_path, required=False)
    if _download_file(_release_asset_url(image_path.name, tag=tag, repo=repo), image_path, required=False):
        return image_path
    # Fallback for releases split into <asset>.part00, .part01, ... (GitHub 2 GiB asset limit).
    downloaded_parts: list[Path] = []
    for idx in range(20):
        part_name = f"{DEFAULT_RELEASE_ASSET}.part{idx:02d}"
        part_path = dest_dir / part_name
        if not _download_file(
            _release_asset_url(part_name, tag=tag, repo=repo),
            part_path,
            required=(idx == 0),
        ):
            break
        downloaded_parts.append(part_path)
    if not downloaded_parts:
        raise RuntimeError(f"Could not download {DEFAULT_RELEASE_ASSET} from GitHub release ({tag})")
    assembled = reassemble_split_parts(downloaded_parts[0])
    for part in downloaded_parts:
        part.unlink(missing_ok=True)
    return assembled


def open_image_stream(path: Path) -> BinaryIO | ZstdStream:
    name = path.name.lower()
    if name.endswith(".gz"):
        return gzip.open(path, "rb")  # type: ignore[return-value]
    if name.endswith(".xz"):
        return lzma.open(path, "rb")  # type: ignore[return-value]
    if name.endswith(".zst") or name.endswith(".zstd"):
        return ZstdStream(path)
    return path.open("rb")


def read_exact(stream: BinaryIO | ZstdStream, n: int) -> bytes:
    buf = bytearray()
    while len(buf) < n:
        chunk = stream.read(n - len(buf))
        if not chunk:
            break
        buf.extend(chunk)
    return bytes(buf)


def discover_expected_sha256(image: Path) -> str | None:
    """Look for an adjacent sha256.json or <image>.sha256 file."""
    json_sidecar = image.parent / "sha256.json"
    if json_sidecar.is_file():
        try:
            data = json.loads(json_sidecar.read_text())
            if isinstance(data, dict) and image.name in data:
                val = str(data[image.name]).strip().lower()
                if len(val) == 64:
                    return val
        except (OSError, json.JSONDecodeError):
            pass
    for candidate in (
        image.with_name(image.name + ".sha256"),
        image.parent / "SHA256SUMS",
    ):
        if candidate.is_file():
            try:
                for line in candidate.read_text().splitlines():
                    parts = line.strip().split()
                    if len(parts) >= 2 and Path(parts[1].lstrip("*")).name == image.name:
                        if len(parts[0]) == 64:
                            return parts[0].lower()
                    elif len(parts) == 1 and len(parts[0]) == 64 and candidate.name.endswith(".sha256"):
                        return parts[0].lower()
            except OSError:
                pass
    return None


def verify_file_sha256(path: Path, expected: str) -> None:
    expected = expected.strip().lower()
    print(f"Verifying SHA-256 of {path.name} ...", flush=True)
    h = hashlib.sha256()
    total = path.stat().st_size
    done = 0
    with path.open("rb") as f:
        while chunk := f.read(CHUNK_BYTES):
            h.update(chunk)
            done += len(chunk)
            if total > 0:
                pct = done * 100.0 / total
                print(f"\r  Hashing: {pct:5.1f}% ({done / GIB:.2f} / {total / GIB:.2f} GiB)", end="", flush=True)
    print()
    actual = h.hexdigest().lower()
    if actual != expected:
        raise ValueError(f"SHA-256 mismatch for {path.name}:\n  expected: {expected}\n  actual:   {actual}")
    print(f"  SHA-256 verified: {actual}")


def _collect_mounts_recursive(node: dict) -> list[str]:
    mounts: list[str] = []
    for m in node.get("mountpoints") or []:
        if m:
            mounts.append(str(m))
    if node.get("mountpoint"):
        mounts.append(str(node["mountpoint"]))
    for child in node.get("children") or []:
        mounts.extend(_collect_mounts_recursive(child))
    return mounts


def _is_system_mount(mp: str) -> bool:
    if mp == "[SWAP]":
        return True
    for p in SYSTEM_MOUNT_PREFIXES:
        if mp == p or (p != "/" and mp.startswith(p + "/")):
            return True
    return False


def detect_drives_linux() -> list[CandidateDrive]:
    drives: list[CandidateDrive] = []
    if shutil.which("lsblk"):
        res = subprocess.run(
            [
                "lsblk",
                "-J",
                "-b",
                "-o",
                "NAME,PATH,SIZE,LOG-SEC,MODEL,VENDOR,TRAN,RM,RO,TYPE,MOUNTPOINTS",
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        if res.returncode == 0 and res.stdout.strip():
            data = json.loads(res.stdout)
            for dev in data.get("blockdevices") or []:
                if dev.get("type") != "disk":
                    continue
                name = str(dev.get("name") or "")
                if name.startswith(("loop", "ram", "zram", "mtdblock", "sr", "fd")):
                    continue
                path = str(dev.get("path") or f"/dev/{name}")
                size_bytes = int(dev.get("size") or 0)
                if size_bytes <= 0:
                    continue
                sec = int(dev.get("log-sec") or SECTOR)
                vendor = str(dev.get("vendor") or "").strip()
                model = str(dev.get("model") or "").strip()
                label = " ".join(x for x in (vendor, model) if x) or "Disk"
                bus = str(dev.get("tran") or "disk").upper()
                rm = bool(dev.get("rm"))
                ro = bool(dev.get("ro"))
                mounts = tuple(sorted(set(_collect_mounts_recursive(dev))))
                is_sys = any(_is_system_mount(m) for m in mounts)
                drives.append(
                    CandidateDrive(
                        path=path,
                        write_path=path,
                        name=name,
                        size_bytes=size_bytes,
                        sector_size=sec,
                        model=label,
                        bus=bus,
                        removable=rm,
                        mounted_points=mounts,
                        is_system=is_sys,
                        read_only=ro,
                    )
                )
            return drives

    # Fallback to /sys/block if lsblk is unavailable.
    sys_block = Path("/sys/block")
    if sys_block.is_dir():
        proc_mounts: dict[str, list[str]] = {}
        try:
            for line in Path("/proc/mounts").read_text().splitlines():
                parts = line.split()
                if len(parts) >= 2 and parts[0].startswith("/dev/"):
                    proc_mounts.setdefault(parts[0], []).append(parts[1])
        except OSError:
            pass
        for entry in sorted(sys_block.iterdir()):
            name = entry.name
            if name.startswith(("loop", "ram", "zram", "dm-", "md", "sr", "fd")):
                continue
            try:
                sectors = int((entry / "size").read_text().strip())
                sec = int((entry / "queue/logical_block_size").read_text().strip())
                rm = int((entry / "removable").read_text().strip()) != 0
                ro = int((entry / "ro").read_text().strip()) != 0
            except (OSError, ValueError):
                continue
            if sectors <= 0:
                continue
            model = ""
            if (entry / "device/model").is_file():
                model = (entry / "device/model").read_text(errors="replace").strip()
            mounts: list[str] = []
            for dev_path, mps in proc_mounts.items():
                if dev_path == f"/dev/{name}" or dev_path.startswith(f"/dev/{name}"):
                    mounts.extend(mps)
            is_sys = any(_is_system_mount(m) for m in mounts)
            drives.append(
                CandidateDrive(
                    path=f"/dev/{name}",
                    write_path=f"/dev/{name}",
                    name=name,
                    size_bytes=sectors * sec,
                    sector_size=sec,
                    model=model or "Disk",
                    bus="DISK",
                    removable=rm,
                    mounted_points=tuple(sorted(set(mounts))),
                    is_system=is_sys,
                    read_only=ro,
                )
            )
    return drives


def detect_drives_macos() -> list[CandidateDrive]:
    drives: list[CandidateDrive] = []
    res = subprocess.run(["diskutil", "list", "-plist"], capture_output=True, check=False)
    if res.returncode != 0:
        return drives
    listing = plistlib.loads(res.stdout)
    for disk_id in listing.get("WholeDisks") or []:
        info_res = subprocess.run(["diskutil", "info", "-plist", str(disk_id)], capture_output=True, check=False)
        if info_res.returncode != 0:
            continue
        info = plistlib.loads(info_res.stdout)
        if info.get("VirtualOrPhysical") == "Virtual":
            continue
        size_bytes = int(info.get("TotalSize") or info.get("Size") or 0)
        if size_bytes <= 0:
            continue
        sec = int(info.get("DeviceBlockSize") or SECTOR)
        internal = bool(info.get("Internal"))
        rm = bool(info.get("RemovableMedia") or info.get("Ejectable") or not internal)
        bus = str(info.get("BusProtocol") or "DISK").upper()
        model = str(info.get("MediaName") or info.get("IORegistryEntryName") or "Disk").strip()
        ro = not bool(info.get("Writable", True))
        is_sys = internal and not rm
        drives.append(
            CandidateDrive(
                path=f"/dev/{disk_id}",
                write_path=f"/dev/r{disk_id}",
                name=str(disk_id),
                size_bytes=size_bytes,
                sector_size=sec,
                model=model,
                bus=bus,
                removable=rm,
                mounted_points=(),
                is_system=is_sys,
                read_only=ro,
            )
        )
    return drives


def _windows_powershell_exe() -> str:
    return shutil.which("powershell") or shutil.which("pwsh") or "powershell"


def _is_windows() -> bool:
    return os.name == "nt" or platform.system().lower().startswith(("windows", "mingw", "msys"))


def _windows_is_admin() -> bool:
    if not _is_windows():
        return True
    try:
        shell32 = ctypes.WinDLL("shell32")  # type: ignore[attr-defined]
        shell32.IsUserAnAdmin.restype = ctypes.c_int
        return bool(shell32.IsUserAnAdmin())
    except Exception:
        try:
            res = subprocess.run(["net", "session"], capture_output=True, check=False)
            return res.returncode == 0
        except Exception:
            return False


def _windows_disk_number(path: str) -> int:
    m = re.search(r"PhysicalDrive(\d+)$", path, re.IGNORECASE)
    if not m:
        raise ValueError(f"Cannot parse Windows disk number from {path!r}")
    return int(m.group(1))


def detect_drives_windows() -> list[CandidateDrive]:
    drives: list[CandidateDrive] = []
    ps_cmd = (
        "$ProgressPreference='SilentlyContinue'; "
        "$ErrorActionPreference='SilentlyContinue'; "
        "$disks = @(Get-Disk | ForEach-Object { "
        "$n = $_.Number; "
        "$letters = @(Get-Partition -DiskNumber $n | Where-Object { $_.DriveLetter -match '^[A-Za-z]$' } | "
        "ForEach-Object { ($_.DriveLetter.ToString().ToUpper() + ':\\') }); "
        "[PSCustomObject]@{ "
        "Number=$n; FriendlyName=$_.FriendlyName; BusType=[string]$_.BusType; "
        "Size=[int64]$_.Size; LogicalSectorSize=[int]$_.LogicalSectorSize; "
        "IsBoot=[bool]$_.IsBoot; IsSystem=[bool]$_.IsSystem; IsReadOnly=[bool]$_.IsReadOnly; "
        "DriveLetters=$letters } }); "
        "if ($disks.Count -gt 0) { $disks | ConvertTo-Json -Compress -Depth 3 }"
    )
    res = subprocess.run(
        [_windows_powershell_exe(), "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", ps_cmd],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0 or not res.stdout.strip():
        return drives
    raw = json.loads(res.stdout)
    items = raw if isinstance(raw, list) else [raw]
    sys_drive = (os.environ.get("SystemDrive", "C:") + "\\").upper()
    for d in items:
        num = d.get("Number")
        if num is None:
            continue
        size_bytes = int(d.get("Size") or 0)
        sec = int(d.get("LogicalSectorSize") or SECTOR)
        bus = str(d.get("BusType") or "DISK").upper()
        model = str(d.get("FriendlyName") or f"Disk {num}").strip()
        raw_letters = d.get("DriveLetters") or []
        if isinstance(raw_letters, str):
            raw_letters = [raw_letters]
        mounted = tuple(str(x).upper() for x in raw_letters if x and re.match(r"^[A-Za-z]:\\$", str(x)))
        is_sys = bool(d.get("IsBoot") or d.get("IsSystem") or sys_drive in mounted)
        ro = bool(d.get("IsReadOnly"))
        dev_path = f"\\\\.\\PhysicalDrive{num}"
        drives.append(
            CandidateDrive(
                path=dev_path,
                write_path=dev_path,
                name=f"PhysicalDrive{num}",
                size_bytes=size_bytes,
                sector_size=sec,
                model=model,
                bus=bus,
                removable=(bus in ("USB", "SD", "MMC")),
                mounted_points=mounted,
                is_system=is_sys,
                read_only=ro,
            )
        )
    return drives


def detect_drives(protect_paths: tuple[Path, ...] = ()) -> list[CandidateDrive]:
    sys_name = platform.system().lower()
    if sys_name == "linux":
        drives = detect_drives_linux()
    elif sys_name == "darwin":
        drives = detect_drives_macos()
    elif sys_name == "windows":
        drives = detect_drives_windows()
    else:
        return []

    if not protect_paths:
        return drives

    # Protect any drive hosting the source .raw image or current script directory.
    resolved_targets = [str(p.resolve()) for p in protect_paths if p.exists()]
    out: list[CandidateDrive] = []
    for d in drives:
        hosts_protected = False
        for mp in d.mounted_points:
            if mp and mp != "[SWAP]":
                if sys_name == "windows":
                    mp_norm = mp.rstrip("\\/").upper() + "\\"
                    if any(t.upper().startswith(mp_norm) for t in resolved_targets):
                        hosts_protected = True
                        break
                else:
                    prefix = mp.rstrip("/") + "/"
                    if any(t == mp or t.startswith(prefix) for t in resolved_targets):
                        hosts_protected = True
                        break
        if hosts_protected and not d.is_system:
            d = CandidateDrive(
                path=d.path,
                write_path=d.write_path,
                name=d.name,
                size_bytes=d.size_bytes,
                sector_size=d.sector_size,
                model=d.model,
                bus=d.bus,
                removable=d.removable,
                mounted_points=d.mounted_points,
                is_system=True,
                read_only=d.read_only,
            )
        out.append(d)
    return out


def prepare_device_for_write(drive: CandidateDrive) -> None:
    """Unmount non-system volumes on the selected external SSD before raw flashing."""
    if drive.is_system:
        raise PermissionError(f"Refusing to overwrite active OS/system drive {drive.path}")
    sys_name = platform.system().lower()
    if sys_name == "linux" and drive.mounted_points:
        res = subprocess.run(
            ["lsblk", "-ln", "-o", "PATH,MOUNTPOINT", drive.path],
            capture_output=True,
            text=True,
            check=False,
        )
        for line in res.stdout.splitlines():
            parts = line.split(None, 1)
            if len(parts) == 2 and parts[1].strip():
                if _is_system_mount(parts[1].strip()):
                    raise PermissionError(f"Refusing to unmount OS path {parts[1]} on {drive.path}")
                print(f"Unmounting {parts[0]} ({parts[1].strip()}) ...")
                subprocess.run(["umount", parts[0]], check=True)
    elif sys_name == "darwin":
        subprocess.run(["diskutil", "unmountDisk", drive.path], check=True)
    elif sys_name == "windows":
        disk_num = _windows_disk_number(drive.path)
        print(f"Cleaning and dismounting existing Windows volumes on PhysicalDrive{disk_num} ...")
        ps_clean = (
            f"$ProgressPreference='SilentlyContinue'; "
            f"$ErrorActionPreference='Stop'; "
            f"Set-Disk -Number {disk_num} -IsOffline $false -ErrorAction SilentlyContinue; "
            f"Set-Disk -Number {disk_num} -IsReadOnly $false -ErrorAction SilentlyContinue; "
            f"Get-Partition -DiskNumber {disk_num} -ErrorAction SilentlyContinue | "
            f"Remove-Partition -Confirm:$false -ErrorAction SilentlyContinue; "
            f"Clear-Disk -Number {disk_num} -RemoveData -RemoveOEM -Confirm:$false -ErrorAction SilentlyContinue; "
            f"Update-HostStorageCache"
        )
        res = subprocess.run(
            [
                _windows_powershell_exe(),
                "-NoProfile",
                "-NonInteractive",
                "-ExecutionPolicy",
                "Bypass",
                "-Command",
                ps_clean,
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        if res.returncode != 0:
            # Fallback to diskpart clean if Clear-Disk failed (e.g. RAW/uninitialized disk).
            dp_script = f"select disk {disk_num}\nattributes disk clear readonly\nonline disk noerr\nclean\n"
            dp = subprocess.run(
                ["diskpart"],
                input=dp_script,
                capture_output=True,
                text=True,
                check=False,
            )
            if dp.returncode != 0:
                raise RuntimeError(
                    f"Failed to clean/dismount PhysicalDrive{disk_num} on Windows.\n"
                    f"PowerShell: {res.stderr.strip()}\n"
                    f"diskpart: {dp.stdout.strip()} {dp.stderr.strip()}"
                )
        time.sleep(1.0)


def refresh_partition_table(drive: CandidateDrive) -> None:
    sys_name = platform.system().lower()
    if sys_name == "linux":
        for tool in ("partprobe", "blockdev"):
            exe = shutil.which(tool)
            if exe:
                args = [exe, drive.path] if tool == "partprobe" else [exe, "--rereadpt", drive.path]
                subprocess.run(args, capture_output=True, check=False)
                break
        if shutil.which("udevadm"):
            subprocess.run(["udevadm", "settle"], capture_output=True, check=False)
    elif sys_name == "windows":
        try:
            disk_num = _windows_disk_number(drive.path)
            subprocess.run(
                [
                    _windows_powershell_exe(),
                    "-NoProfile",
                    "-ExecutionPolicy",
                    "Bypass",
                    "-Command",
                    f"Update-Disk -Number {disk_num} -ErrorAction SilentlyContinue",
                ],
                capture_output=True,
                check=False,
            )
        except Exception:
            pass


def _open_target_fd(target_path: Path | str, *, is_regular_file: bool) -> int:
    if not is_regular_file and platform.system().lower() == "windows":
        import msvcrt  # type: ignore[import-not-found]

        GENERIC_READ = 0x80000000
        GENERIC_WRITE = 0x40000000
        FILE_SHARE_READ = 0x00000001
        FILE_SHARE_WRITE = 0x00000002
        OPEN_EXISTING = 3
        FILE_FLAG_WRITE_THROUGH = 0x80000000
        INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value

        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)  # type: ignore[attr-defined]
        kernel32.CreateFileW.restype = ctypes.c_void_p
        handle = kernel32.CreateFileW(
            str(target_path),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            None,
            OPEN_EXISTING,
            FILE_FLAG_WRITE_THROUGH,
            None,
        )
        if handle == INVALID_HANDLE_VALUE or not handle:
            err = ctypes.get_last_error()
            raise PermissionError(
                f"Cannot open {target_path} for raw write (Win32 error {err}). "
                "Make sure you are running PowerShell as Administrator and close any Explorer windows using this drive."
            )
        return msvcrt.open_osfhandle(handle, os.O_RDWR | getattr(os, "O_BINARY", 0))

    flags = os.O_RDWR
    if is_regular_file:
        flags |= os.O_CREAT | os.O_EXCL
    if hasattr(os, "O_BINARY"):
        flags |= os.O_BINARY  # type: ignore[attr-defined]
    return os.open(str(target_path), flags, 0o600)


def _flush_target_fd(fd: int, *, is_regular_file: bool) -> None:
    if not is_regular_file and platform.system().lower() == "windows":
        import msvcrt  # type: ignore[import-not-found]

        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)  # type: ignore[attr-defined]
        handle = msvcrt.get_osfhandle(fd)
        kernel32.FlushFileBuffers(ctypes.c_void_p(handle))
        return
    os.fsync(fd)


def flash_image(
    image_path: Path,
    target_path: Path | str,
    disk_bytes: int,
    userdata_gib: int,
    *,
    is_regular_file: bool = False,
) -> None:
    """Stream image_path onto target_path, writing resized Primary + Backup GPT tables."""
    with open_image_stream(image_path) as src:
        prefix = read_exact(src, GPT_FIRST_USABLE_LBA * SECTOR)
        info = parse_and_validate_gpt_prefix(prefix)
        primary_gpt, backup_gpt = build_resized_gpt(info, disk_bytes, userdata_gib)

        fd = _open_target_fd(target_path, is_regular_file=is_regular_file)
        try:
            if is_regular_file:
                os.ftruncate(fd, disk_bytes)
            elif disk_bytes > info.payload_bytes:
                # Wipe any stale old backup GPT from previous compact flashes if present.
                old_backup_off = info.payload_bytes
                if old_backup_off + MIB <= disk_bytes:
                    os.lseek(fd, old_backup_off, os.SEEK_SET)
                    os.write(fd, b"\x00" * (64 * KIB))

            # 1. Write patched Primary GPT (sectors 0..33).
            os.lseek(fd, 0, os.SEEK_SET)
            if os.write(fd, primary_gpt) != len(primary_gpt):
                raise IOError("Short write on Primary GPT")

            # 2. Stream remaining image payload up to info.payload_bytes.
            written = len(primary_gpt)
            remaining = info.payload_bytes - written
            t0 = time.monotonic()
            last_print = 0.0
            zero_chunk = b"\x00" * CHUNK_BYTES

            while remaining > 0:
                to_read = min(CHUNK_BYTES, remaining)
                buf = read_exact(src, to_read)
                if len(buf) != to_read:
                    raise ValueError(
                        f"Unexpected EOF in {image_path} at {written} bytes (expected {info.payload_bytes})"
                    )
                if is_regular_file and (buf == zero_chunk if to_read == CHUNK_BYTES else not any(buf)):
                    os.lseek(fd, to_read, os.SEEK_CUR)
                else:
                    mv = memoryview(buf)
                    off = 0
                    while off < to_read:
                        n = os.write(fd, mv[off:])
                        if n <= 0:
                            raise IOError("Short write while streaming image payload")
                        off += n
                written += to_read
                remaining -= to_read

                now = time.monotonic()
                if now - last_print >= 0.25 or remaining == 0:
                    last_print = now
                    dt = max(now - t0, 1e-6)
                    rate_mbs = (written / MIB) / dt
                    pct = written * 100.0 / info.payload_bytes
                    eta = int(remaining / max(written / dt, 1.0))
                    print(
                        f"\r  Flashing: {pct:5.1f}% ({written / GIB:5.2f} / {info.payload_bytes / GIB:5.2f} GiB) "
                        f"| {rate_mbs:6.1f} MiB/s | ETA {eta:3d}s",
                        end="",
                        flush=True,
                    )
            print()

            # 3. Write Backup GPT at the exact end of the target SSD.
            backup_offset = disk_bytes - len(backup_gpt)
            os.lseek(fd, backup_offset, os.SEEK_SET)
            if os.write(fd, backup_gpt) != len(backup_gpt):
                raise IOError("Short write on Backup GPT")

            _flush_target_fd(fd, is_regular_file=is_regular_file)

            # 4. Read back and verify both Primary and Backup GPT tables & CRCs.
            verify_written_gpt(fd, disk_bytes, userdata_gib)
        finally:
            os.close(fd)


def auto_find_image(search_dir: Path) -> Path | None:
    patterns = (
        "ps4-android17-*.raw",
        "ps4-android17-*.raw.zst",
        "ps4-android17-*.raw.xz",
        "ps4-android17-*.raw.gz",
        "*.raw",
    )
    found: list[Path] = []
    for pat in patterns:
        for p in sorted(search_dir.glob(pat)):
            if p.is_file() and p not in found:
                found.append(p)
    if len(found) == 1:
        return found[0]
    if not found:
        split_parts = sorted(search_dir.glob("ps4-android17-*.raw.zst.part00"))
        if len(split_parts) == 1 and split_parts[0].is_file():
            return reassemble_split_parts(split_parts[0])
    return None


def format_drive_table(drives: list[CandidateDrive]) -> str:
    lines = [
        "  #  Device                Capacity           Bus     Status        Model",
        "  -  --------------------  -----------------  ------  ------------  ------------------------",
    ]
    for idx, d in enumerate(drives, 1):
        gib = d.size_bytes / GIB
        gb = d.size_bytes / 1_000_000_000
        tags = []
        if d.removable:
            tags.append("Removable")
        if d.mounted_points:
            tags.append("Mounted")
        if d.read_only:
            tags.append("Read-Only")
        status = ",".join(tags) or "Ready"
        lines.append(
            f"  {idx:<2d} {d.path:<20s}  {gib:6.1f} GiB ({gb:4.0f}G)  {d.bus:<6s}  {status:<12s}  {d.model}"
        )
    return "\n".join(lines)


def interactive_select_drive(protect_paths: tuple[Path, ...] = ()) -> CandidateDrive:
    while True:
        all_drives = detect_drives(protect_paths)
        safe = [
            d
            for d in all_drives
            if not d.is_system and not d.read_only and d.max_userdata_gib >= MIN_USERDATA_GIB
        ]
        excluded = [d for d in all_drives if d.is_system]
        if excluded:
            names = ", ".join(f"{d.path} ({d.model})" for d in excluded)
            print(f"Protected OS/boot drive(s) hidden for safety: {names}")
        if not safe:
            ans = input(
                "\nNo eligible target SSDs detected (needs >= 20 GiB, 512B sectors, non-OS).\n"
                "Plug in your USB SSD dock and press [Enter] to rescan, or [Q] to quit: "
            ).strip()
            if ans.lower() == "q":
                sys.exit(1)
            continue

        print("\nAvailable target drives:")
        print(format_drive_table(safe))
        ans = input(f"\nSelect target SSD [1-{len(safe)}], [R] to rescan, or [Q] to quit: ").strip()
        if ans.lower() == "q":
            sys.exit(0)
        if ans.lower() == "r":
            continue
        if ans.isdigit() and 1 <= int(ans) <= len(safe):
            return safe[int(ans) - 1]
        print("Invalid selection, please try again.")


def interactive_select_userdata_gib(max_gib: int) -> int:
    print(f"\nAndroid system partitions use a fixed 16.74 GiB.")
    print(f"Available space for Android userdata (/data): {MIN_USERDATA_GIB} GiB to {max_gib} GiB.")
    presets = [g for g in (32, 64, 128, 256, 512) if MIN_USERDATA_GIB <= g < max_gib]
    print(f"  [1] Full SSD capacity: {max_gib} GiB (Recommended)")
    for i, p in enumerate(presets, 2):
        rem = max_gib - p
        print(f"  [{i}] {p} GiB  (leaves ~{rem} GiB unallocated)")
    print(f"  [C] Enter a custom whole-GiB size ({MIN_USERDATA_GIB}..{max_gib})")

    while True:
        ans = input(f"\nChoose userdata size [1, preset #, or GiB value] (default 1 = {max_gib} GiB): ").strip()
        if not ans or ans == "1" or ans.lower() == "max":
            return max_gib
        if ans.lower() == "c":
            ans = input(f"Enter custom userdata size in whole GiB ({MIN_USERDATA_GIB}..{max_gib}): ").strip()
        if ans.isdigit():
            val = int(ans)
            if 2 <= val <= len(presets) + 1 and ans != str(presets[val - 2]):
                # Interpret small menu index [2..N] when typed as menu choice.
                return presets[val - 2]
            if MIN_USERDATA_GIB <= val <= max_gib:
                return val
        if ans.lower().endswith("g") and ans[:-1].isdigit():
            val = int(ans[:-1])
            if MIN_USERDATA_GIB <= val <= max_gib:
                return val
        print(f"Please choose a menu option or a whole number between {MIN_USERDATA_GIB} and {max_gib}.")


def _windows_hold_before_exit(seconds: int = 8) -> None:
    if not _is_windows():
        return
    sleep(seconds)
    try:
        if sys.stdin and sys.stdin.isatty():
            input("\nPress Enter to close...")
    except EOFError:
        pass


def _windows_require_admin_and_hold(action: str) -> None:
    print("\n" + "=" * 68)
    print("  ADMINISTRATOR PRIVILEGES REQUIRED ON WINDOWS")
    print("=" * 68)
    print(f"  Windows requires Administrator permissions to {action}.")
    print("  Attempting to relaunch in an elevated Administrator window (UAC)...")
    print("=" * 68, flush=True)
    try:
        shell32 = ctypes.WinDLL("shell32")  # type: ignore[attr-defined]
        params = subprocess.list2cmdline(sys.argv)
        rc = shell32.ShellExecuteW(None, "runas", sys.executable, params, str(_safe_download_dir()), 1)
        if rc and int(rc) > 32:
            sys.exit(0)
    except Exception:
        pass
    print("\n  Could not auto-elevate. Right-click PowerShell -> 'Run as administrator',")
    print("  then re-run:")
    print("    py -3 " + subprocess.list2cmdline(sys.argv))
    print("  (or: python " + subprocess.list2cmdline(sys.argv) + ")", flush=True)
    _windows_hold_before_exit(8)
    sys.exit(1)


def check_privileges_for_device() -> None:
    sys_name = platform.system().lower()
    if sys_name in ("linux", "darwin") and hasattr(os, "geteuid") and os.geteuid() != 0:
        sys.exit("Root privileges are required to flash a physical SSD. Re-run with: sudo python3 " + " ".join(sys.argv))
    if _is_windows() and not _windows_is_admin():
        _windows_require_admin_and_hold("flash a physical SSD")


def _safe_download_dir() -> Path:
    cwd = Path.cwd()
    if _is_windows() and "system32" in str(cwd).lower():
        return Path(__file__).resolve().parent
    return cwd


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", nargs="?", type=Path, help="Path to ps4-android17-*.raw (or .gz/.xz/.zst)")
    parser.add_argument("--list-drives", action="store_true", help="List detected drives and exit")
    parser.add_argument("--device", help="Target block device (e.g. /dev/sdb, /dev/disk4, \\\\.\\PhysicalDrive2)")
    parser.add_argument("--output-file", type=Path, help="Write a sparse resized image file instead of a physical SSD")
    parser.add_argument("--disk-size-gib", type=int, help="Virtual SSD size in GiB when using --output-file")
    parser.add_argument(
        "--userdata-gib",
        help="Android userdata size in whole GiB, or 'max' to fill the SSD",
    )
    parser.add_argument("--sha256", help="Expected SHA-256 of the input image file")
    parser.add_argument("--skip-sha256", action="store_true", help="Skip SHA-256 check of input image")
    parser.add_argument(
        "--download",
        action="store_true", default=True,
        help=f"Download {DEFAULT_RELEASE_ASSET} from GitHub Releases into the current directory before flashing",
    )
    parser.add_argument(
        "--release-tag",
        default="latest",
        help="GitHub release tag to use with --download (default: latest)",
    )
    parser.add_argument("--yes", action="store_true", help="Skip interactive confirmation prompt (requires --device)")
    args = parser.parse_args()

    if args.list_drives:
        if _is_windows() and not _windows_is_admin():
            _windows_require_admin_and_hold("list physical drives")
        drives = detect_drives()
        safe = [d for d in drives if not d.is_system]
        print("Detected drives:")
        print(format_drive_table(safe) if safe else "  (no non-OS drives detected)")
        return

    # Fail fast BEFORE downloading 2.89 GiB if flashing a physical SSD without Admin/root.
    if not args.output_file:
        check_privileges_for_device()

    image_path: Path | None = args.image
    if args.download and image_path is None:
        image_path = download_release_image(_safe_download_dir(), tag=args.release_tag)
    if image_path is None:
        image_path = auto_find_image(Path.cwd()) or auto_find_image(Path(__file__).resolve().parent)
        if image_path is None:
            raw_in = input(
                "No local PS4 Android image found. Enter path to .raw/.raw.zst image, or type [D] to download latest release: "
            ).strip().strip("'\"")
            if not raw_in:
                sys.exit("No image specified.")
            if raw_in.lower() == "d":
                image_path = download_release_image(_safe_download_dir(), tag=args.release_tag)
            else:
                image_path = Path(raw_in)
    if image_path is not None and image_path.name.endswith(".part00"):
        image_path = reassemble_split_parts(image_path)
    image_path = image_path.expanduser().resolve()
    if not image_path.is_file():
        sys.exit(f"Image file not found: {image_path}")

    if not args.skip_sha256:
        expected_sha = args.sha256 or discover_expected_sha256(image_path)
        if expected_sha:
            verify_file_sha256(image_path, expected_sha)

    # Validate GPT header prefix up front before touching any target.
    with open_image_stream(image_path) as probe:
        info = parse_and_validate_gpt_prefix(read_exact(probe, GPT_FIRST_USABLE_LBA * SECTOR))
    print(
        f"Loaded PS4 Android image: {image_path.name} "
        f"(payload {info.payload_bytes / GIB:.2f} GiB, pre-signed GPT verified)"
    )

    if args.output_file:
        if not args.disk_size_gib or args.disk_size_gib < 20:
            sys.exit("--output-file requires --disk-size-gib >= 20")
        disk_bytes = args.disk_size_gib * GIB
        max_gib = max_userdata_gib_for_bytes(disk_bytes)
        if args.userdata_gib in (None, "max"):
            userdata_gib = max_gib
        else:
            userdata_gib = int(args.userdata_gib)
        print(
            f"Creating sparse output image {args.output_file} "
            f"(capacity {args.disk_size_gib} GiB, userdata {userdata_gib} GiB) ..."
        )
        flash_image(image_path, args.output_file, disk_bytes, userdata_gib, is_regular_file=True)
        print(f"Done! Created and verified {args.output_file} ({userdata_gib} GiB userdata).")
        return

    check_privileges_for_device()

    if args.device:
        matches = [d for d in detect_drives((image_path,)) if args.device in (d.path, d.write_path, d.name)]
        if not matches:
            sys.exit(f"Target device {args.device!r} was not found among physical drives.")
        drive = matches[0]
        if drive.is_system:
            sys.exit(f"SAFETY ABORT: {drive.path} is an active OS/system or source-image drive!")
        if drive.read_only:
            sys.exit(f"Target device {drive.path} is read-only.")
    else:
        drive = interactive_select_drive((image_path,))

    max_gib = drive.max_userdata_gib
    if max_gib < MIN_USERDATA_GIB:
        sys.exit(
            f"Drive {drive.path} ({drive.size_bytes / GIB:.2f} GiB, sector={drive.sector_size}B) "
            "cannot fit PS4 Android (requires 512-byte sectors and >= 20 GiB)."
        )

    if args.userdata_gib:
        userdata_gib = max_gib if args.userdata_gib.lower() == "max" else int(args.userdata_gib)
    else:
        userdata_gib = interactive_select_userdata_gib(max_gib)

    if not (MIN_USERDATA_GIB <= userdata_gib <= max_gib):
        sys.exit(f"userdata size must be between {MIN_USERDATA_GIB} and {max_gib} GiB.")

    print("\n" + "=" * 68)
    print("  PS4 ANDROID 17 SSD FLASH SUMMARY")
    print("=" * 68)
    print(f"  Source Image     : {image_path}")
    print(f"  Target SSD       : {drive.path} ({drive.model}, {drive.bus})")
    print(f"  SSD Capacity     : {drive.size_bytes / GIB:.2f} GiB ({drive.size_bytes / 1e9:.1f} GB)")
    print(f"  System Footprint : 16.74 GiB (32 partitions, AVB + dm-verity signed)")
    print(f"  Android userdata : {userdata_gib} GiB (auto-expands ext4 on first PS4 boot)")
    print("=" * 68)
    print(f"  WARNING: ALL EXISTING DATA ON {drive.path} WILL BE PERMANENTLY ERASED!")

    if not args.yes:
        confirm = input(f"\nType '{drive.name}' to confirm and start flashing: ").strip()
        if confirm != drive.name:
            sys.exit("Cancelled (confirmation did not match). No changes were made.")

    prepare_device_for_write(drive)
    flash_image(image_path, drive.write_path, drive.size_bytes, userdata_gib, is_regular_file=False)
    refresh_partition_table(drive)

    print("\nFlash complete & GPT verified (Primary + Backup CRC32 OK)!")
    print(f"You can now unplug {drive.path}, connect it to your PS4 USB 3.0 port, and boot PS4 Linux loader.")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nInterrupted by user.", file=sys.stderr, flush=True)
        _windows_hold_before_exit(5)
        sys.exit(130)
    except SystemExit as exc:
        code = exc.code
        if isinstance(code, str) and code:
            print(code, file=sys.stderr, flush=True)
            _windows_hold_before_exit(8)
            sys.exit(1)
        raise
    except Exception as exc:
        print(f"Error: {exc}", file=sys.stderr, flush=True)
        _windows_hold_before_exit(8)
        sys.exit(1)
