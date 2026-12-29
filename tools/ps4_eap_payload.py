#!/usr/bin/env python3
"""PS4 EAP HDD key and internal googlebook-loader.elf OTA helper.

Supports two safe mechanisms for updating googlebook-loader.elf on the PS4
internal HDD (/user, FreeBSD UFS2 encrypted with AES-XTS-128 using eap_hdd_key):

  1. stage: Verify a downloaded ELF binary against its signed manifest SHA-256
     and atomically stage googlebook-loader.elf.pending + .sha256 into a target
     directory (e.g. EFI-SYSTEM / BOOT28) so googlebook-loader.elf can apply it
     natively under Orbis's FreeBSD UFS2 driver.
  2. verify-internal / overwrite-internal: Build dm-crypt table parameters from
     the 32-byte EAP HDD key (never logged or printed), mount the PS4 internal
     /user partition (read-only by default; read-write only with explicit
     --allow-ufs-write), verify the installed payload SHA-256, and optionally
     atomically overwrite the internal payload with readback verification.
"""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

EAP_KEY_SIZE = 32
DEFAULT_INTERNAL_RELPATH = "data/nexHEN/payloads/googlebook-loader.elf"
DM_NAME = "ps4_internal_user"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def validate_elf_and_sha(elf_path: Path, expected_sha256: str) -> str:
    if not elf_path.is_file():
        raise FileNotFoundError(f"Loader ELF not found: {elf_path}")
    magic = elf_path.read_bytes()[:4]
    if magic != b"\x7fELF":
        raise ValueError(f"Not an ELF binary: {elf_path}")
    actual = sha256_file(elf_path)
    expected = expected_sha256.strip().lower()
    if len(expected) != 64:
        raise ValueError(f"Invalid expected SHA-256: {expected_sha256}")
    if actual != expected:
        raise ValueError(f"Loader SHA-256 mismatch: {actual} != {expected}")
    return actual


def atomic_overwrite(src: Path, dst: Path, expected_sha256: str) -> str:
    """Atomically replace dst with src, fsync, and verify readback SHA-256."""
    actual = validate_elf_and_sha(src, expected_sha256)
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(dst.name + ".tmp")
    with src.open("rb") as fin, tmp.open("wb") as fout:
        shutil.copyfileobj(fin, fout, 1 << 20)
        fout.flush()
        os.fsync(fout.fileno())
    os.replace(tmp, dst)
    readback = sha256_file(dst)
    if readback != actual:
        raise RuntimeError(f"Readback SHA-256 mismatch after overwrite: {readback} != {actual}")
    return readback


def stage_for_orbis(elf_path: Path, expected_sha256: str, stage_dir: Path) -> Path:
    """Stage a verified loader payload for Orbis-native atomic self-update."""
    actual = validate_elf_and_sha(elf_path, expected_sha256)
    stage_dir.mkdir(parents=True, exist_ok=True)
    pending = stage_dir / "googlebook-loader.elf.pending"
    atomic_overwrite(elf_path, pending, actual)
    sha_file = stage_dir / "googlebook-loader.elf.sha256"
    sha_tmp = stage_dir / "googlebook-loader.elf.sha256.tmp"
    sha_tmp.write_text(f"{actual}  googlebook-loader.elf\n", encoding="utf-8")
    os.replace(sha_tmp, sha_file)
    return pending


def read_eap_key(key_path: Path) -> bytes:
    data = key_path.read_bytes()
    if len(data) != EAP_KEY_SIZE:
        raise ValueError(f"Expected {EAP_KEY_SIZE}-byte EAP key, got {len(data)} bytes")
    return data


def build_dm_crypt_table(sectors: int, block_dev: str, key: bytes) -> str:
    """Build dm-crypt table for PS4 internal HDD AES-XTS-128 (256-bit XTS key)."""
    if len(key) != EAP_KEY_SIZE:
        raise ValueError(f"Expected {EAP_KEY_SIZE}-byte EAP key")
    if sectors <= 0:
        raise ValueError(f"Invalid sector count: {sectors}")
    return f"0 {sectors} crypt aes-xts-plain64 {key.hex()} 0 {block_dev} 0"


def find_ps4_internal_user_dev(sys_block: Path = Path("/sys/block"),
                               dev_block: Path = Path("/dev/block")) -> Path:
    """Locate PS4 internal HDD partition 27 (/user) by SCEI USB-SATA vendor."""
    for entry in sorted(sys_block.iterdir()):
        vendor_file = entry / "device" / "vendor"
        if not vendor_file.is_file():
            continue
        if vendor_file.read_text(encoding="utf-8", errors="ignore").strip() == "SCEI":
            for cand in (dev_block / f"{entry.name}27", Path("/dev") / f"{entry.name}27"):
                if cand.exists():
                    return cand
            return dev_block / f"{entry.name}27"
    raise FileNotFoundError("PS4 internal HDD (SCEI) not found under /sys/block")


def device_sectors(block_dev: Path) -> int:
    out = subprocess.check_output(["blockdev", "--getsz", str(block_dev)], text=True).strip()
    return int(out)


def with_mapped_internal_user(block_dev: Path, key_path: Path, read_write: bool, fn):
    key = read_eap_key(key_path)
    sectors = device_sectors(block_dev)
    table = build_dm_crypt_table(sectors, str(block_dev), key)
    dm_dev = Path(f"/dev/mapper/{DM_NAME}")
    mnt = Path(tempfile.mkdtemp(prefix="ps4-user-"))
    mapped = False
    mounted = False
    try:
        subprocess.run(["dmsetup", "create", DM_NAME], input=table + "\n",
                       text=True, check=True)
        mapped = True
        opts = "ufstype=ufs2,rw" if read_write else "ufstype=ufs2,ro"
        subprocess.run(["mount", "-t", "ufs", "-o", opts, str(dm_dev), str(mnt)],
                       check=True)
        mounted = True
        return fn(mnt)
    finally:
        if mounted:
            subprocess.run(["umount", str(mnt)], check=False)
        if mapped:
            subprocess.run(["dmsetup", "remove", DM_NAME], check=False)
        try:
            mnt.rmdir()
        except OSError:
            pass


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_stage = sub.add_parser("stage", help="Stage verified ELF for Orbis-native overwrite")
    p_stage.add_argument("--elf", type=Path, required=True)
    p_stage.add_argument("--sha256", required=True)
    p_stage.add_argument("--stage-dir", type=Path, required=True)

    p_ver = sub.add_parser("verify-internal", help="Read-only check of internal payload via EAP key")
    p_ver.add_argument("--user-dev", type=Path, default=None,
                       help="PS4 internal /user partition (auto-detected by SCEI vendor if omitted)")
    p_ver.add_argument("--eap-key", type=Path, default=Path("/mnt/ps4-eap/eap_hdd_key.bin"))
    p_ver.add_argument("--expected-sha256", required=True)
    p_ver.add_argument("--relpath", default=DEFAULT_INTERNAL_RELPATH)

    p_ow = sub.add_parser("overwrite-internal", help="Overwrite internal payload via EAP key (requires UFS write)")
    p_ow.add_argument("--user-dev", type=Path, default=None,
                      help="PS4 internal /user partition (auto-detected by SCEI vendor if omitted)")
    p_ow.add_argument("--eap-key", type=Path, default=Path("/mnt/ps4-eap/eap_hdd_key.bin"))
    p_ow.add_argument("--elf", type=Path, required=True)
    p_ow.add_argument("--sha256", required=True)
    p_ow.add_argument("--relpath", default=DEFAULT_INTERNAL_RELPATH)
    p_ow.add_argument("--allow-ufs-write", action="store_true",
                      help="Explicitly authorize read-write UFS2 mount on PS4 internal /user")

    args = ap.parse_args()
    if args.cmd == "stage":
        out = stage_for_orbis(args.elf, args.sha256, args.stage_dir)
        print(f"Staged verified loader payload: {out}")
    elif args.cmd == "verify-internal":
        user_dev = args.user_dev or find_ps4_internal_user_dev()
        expected = args.expected_sha256.strip().lower()
        def _check(mnt: Path):
            target = mnt / args.relpath.lstrip("/")
            if not target.is_file():
                print(f"MISSING: {args.relpath}")
                return 2
            actual = sha256_file(target)
            if actual == expected:
                print(f"UP_TO_DATE: {args.relpath} ({actual})")
                return 0
            print(f"UPDATE_NEEDED: {args.relpath} ({actual} != {expected})")
            return 1
        sys.exit(with_mapped_internal_user(user_dev, args.eap_key, False, _check))
    elif args.cmd == "overwrite-internal":
        if not args.allow_ufs_write:
            sys.exit("Refusing RW UFS2 mount without --allow-ufs-write (use 'stage' for Orbis-native overwrite).")
        user_dev = args.user_dev or find_ps4_internal_user_dev()
        def _write(mnt: Path):
            target = mnt / args.relpath.lstrip("/")
            digest = atomic_overwrite(args.elf, target, args.sha256)
            print(f"OVERWRITTEN: {args.relpath} ({digest})")
            return 0
        sys.exit(with_mapped_internal_user(user_dev, args.eap_key, True, _write))


if __name__ == "__main__":
    main()
