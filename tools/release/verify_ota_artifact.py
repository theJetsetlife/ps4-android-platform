#!/usr/bin/env python3
"""Verify PS4 Android OTA packages and signed release manifests."""

import argparse
import base64
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZIP_STORED, ZipFile


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def verify_manifest(manifest_path: Path, pubkey_pem: Path | None,
                    artifacts_dir: Path | None, min_sequence: int = 0) -> dict:
    env = json.loads(manifest_path.read_text(encoding="utf-8"))
    payload_str = env["payload"]
    sig_b64 = env.get("signature_b64", "")
    if pubkey_pem:
        if not sig_b64:
            raise ValueError("Manifest missing signature_b64")
        with tempfile.TemporaryDirectory() as tmp:
            p_file = Path(tmp) / "payload.json"
            s_file = Path(tmp) / "payload.sig"
            p_file.write_text(payload_str, encoding="utf-8")
            s_file.write_bytes(base64.b64decode(sig_b64))
            res = subprocess.run([
                "openssl", "dgst", "-sha256",
                "-verify", str(pubkey_pem),
                "-signature", str(s_file),
                str(p_file),
            ], capture_output=True, text=True)
            if res.returncode != 0:
                raise ValueError(f"Manifest signature verification FAILED: {res.stderr.strip()}")

    payload = json.loads(payload_str)
    if payload.get("schema_version") != 1:
        raise ValueError(f"Unsupported schema_version: {payload.get('schema_version')}")
    if payload.get("sequence", -1) < min_sequence:
        raise ValueError(f"Replay detected: sequence {payload.get('sequence')} < {min_sequence}")
    if payload.get("device") != "ps4" or payload.get("product") != "ps4_android":
        raise ValueError(f"Unexpected device/product: {payload.get('device')}/{payload.get('product')}")

    pkgs = [payload["full_package"], *payload.get("incremental_packages", [])]
    if "loader_payload" in payload:
        lp = payload["loader_payload"]
        if not lp.get("internal_path", "").startswith("/"):
            raise ValueError(f"Invalid loader_payload internal_path: {lp.get('internal_path')}")
        pkgs.append(lp)
    for pkg in pkgs:
        if len(pkg.get("sha256", "")) != 64:
            raise ValueError(f"Bad sha256 in package {pkg.get('filename')}")
        if not pkg.get("urls") or not all(u.startswith(("https://", "http://")) for u in pkg["urls"]):
            raise ValueError(f"Invalid URLs in package {pkg.get('filename')}")
        if artifacts_dir:
            f = artifacts_dir / pkg["filename"]
            if not f.is_file():
                raise ValueError(f"Missing artifact file: {f}")
            if f.stat().st_size != pkg["size_bytes"]:
                raise ValueError(f"Size mismatch for {f.name}")
            actual = sha256_file(f)
            if actual != pkg["sha256"].lower():
                raise ValueError(f"SHA-256 mismatch for {f.name}: {actual} != {pkg['sha256']}")
    return payload


def verify_ota_zip(ota_zip: Path) -> dict:
    with ZipFile(ota_zip, "r") as zf:
        if zf.testzip() is not None:
            raise ValueError(f"Corrupt ZIP entry in {ota_zip}")
        names = set(zf.namelist())
        for req in ("payload.bin", "payload_properties.txt", "META-INF/com/android/metadata"):
            if req not in names:
                raise ValueError(f"OTA zip missing required entry: {req}")
        p_info = zf.getinfo("payload.bin")
        if p_info.compress_type != ZIP_STORED:
            raise ValueError("payload.bin must be stored uncompressed (ZIP_STORED)")
        if p_info.file_size <= 0:
            raise ValueError("payload.bin is empty")
        # Verify payload.bin magic ("CrAU")
        with zf.open("payload.bin", "r") as pf:
            magic = pf.read(4)
            if magic != b"CrAU":
                raise ValueError(f"Invalid A/B payload magic: {magic!r} (expected b'CrAU')")

        props = {}
        for line in zf.read("payload_properties.txt").decode("utf-8").splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                props[k.strip()] = v.strip()
        for k in ("FILE_HASH", "FILE_SIZE", "METADATA_HASH", "METADATA_SIZE"):
            if k not in props:
                raise ValueError(f"payload_properties.txt missing {k}")
        if int(props["FILE_SIZE"]) != p_info.file_size:
            raise ValueError("payload_properties.txt FILE_SIZE mismatch")

        meta = {}
        for line in zf.read("META-INF/com/android/metadata").decode("utf-8").splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                meta[k.strip()] = v.strip()
        if meta.get("ota-type") != "AB":
            raise ValueError(f"Expected ota-type=AB, got {meta.get('ota-type')}")
        return {"payload_size": p_info.file_size, "properties": props, "metadata": meta}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--manifest", type=Path)
    ap.add_argument("--pubkey", type=Path)
    ap.add_argument("--artifacts-dir", type=Path)
    ap.add_argument("--min-sequence", type=int, default=0)
    ap.add_argument("--ota-zip", type=Path)
    args = ap.parse_args()

    if args.manifest:
        p = verify_manifest(args.manifest, args.pubkey, args.artifacts_dir, args.min_sequence)
        print(f"Manifest OK: {p['release_version']} channel={p['channel']} seq={p['sequence']} build={p['build_display']}")
    if args.ota_zip:
        info = verify_ota_zip(args.ota_zip)
        print(f"OTA ZIP OK: {args.ota_zip.name} payload={info['payload_size']} bytes ota-type={info['metadata'].get('ota-type')}")
    if not args.manifest and not args.ota_zip:
        ap.error("Provide --manifest and/or --ota-zip")


if __name__ == "__main__":
    main()
