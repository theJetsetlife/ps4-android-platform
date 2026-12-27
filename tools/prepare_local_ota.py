#!/usr/bin/env python3
"""Prepare an unsigned dev-channel OTA ZIP for loopback updater testing."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile
from urllib.parse import quote
from zipfile import BadZipFile, ZipFile


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _atomic_copy(source: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    if (destination.exists() and not destination.is_symlink()
            and destination.samefile(source)):
        return
    temporary: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=destination.parent, prefix=f".{destination.name}.", delete=False
        ) as stream:
            temporary = Path(stream.name)
        temporary.unlink()
        try:
            os.link(source, temporary)
        except OSError:
            shutil.copyfile(source, temporary)
            os.chmod(temporary, 0o640)
        os.replace(temporary, destination)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def _atomic_write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", dir=path.parent,
            prefix=f".{path.name}.", delete=False
        ) as stream:
            temporary = Path(stream.name)
            stream.write(text)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temporary, 0o640)
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def _verify_candidate_metadata(payload: dict, ota_path: Path) -> None:
    try:
        with ZipFile(ota_path) as archive:
            if "payload.bin" not in archive.namelist():
                raise ValueError("OTA ZIP has no payload.bin")
            with archive.open("payload.bin") as stream:
                if stream.read(4) != b"CrAU":
                    raise ValueError("OTA ZIP has invalid payload.bin magic")
            metadata = {}
            for line in archive.read("META-INF/com/android/metadata").decode(
                    "utf-8").splitlines():
                if "=" in line:
                    key, value = line.split("=", 1)
                    metadata[key.strip()] = value.strip()
    except (BadZipFile, KeyError, UnicodeDecodeError) as error:
        raise ValueError(f"invalid A/B OTA ZIP metadata: {error}") from error

    if metadata.get("ota-type") != "AB":
        raise ValueError("OTA ZIP metadata does not describe an A/B package")
    if metadata.get("post-build") != payload.get("build_fingerprint"):
        raise ValueError("OTA ZIP post-build fingerprint does not match the manifest")
    try:
        post_timestamp = int(metadata["post-timestamp"])
        manifest_timestamp = int(payload["build_utc"])
    except (KeyError, TypeError, ValueError) as error:
        raise ValueError("missing or invalid build timestamp in manifest or OTA ZIP") from error
    if post_timestamp != manifest_timestamp:
        raise ValueError("OTA ZIP post-timestamp does not match the manifest")
    if metadata.get("pre-device") != payload.get("device"):
        raise ValueError("OTA ZIP device does not match the manifest")


def prepare_local_ota(manifest_path: Path, ota_path: Path,
                      output_dir: Path, port: int = 8765) -> Path:
    if not 1 <= port <= 65535:
        raise ValueError("port must be in 1..65535")
    envelope = json.loads(manifest_path.read_text(encoding="utf-8"))
    if str(envelope.get("signature_b64", "")).strip():
        raise ValueError("refusing to rewrite a signed manifest; use unsigned dev input")

    payload = json.loads(envelope["payload"])
    if payload.get("channel") != "dev":
        raise ValueError("local OTA tests require a dev-channel manifest")
    package = payload.get("full_package")
    if not isinstance(package, dict):
        raise ValueError("manifest has no full_package object")
    filename = package.get("filename")
    if (not isinstance(filename, str) or not filename
            or Path(filename).name != filename or "/" in filename or "\\" in filename):
        raise ValueError("manifest full_package filename must be a plain filename")
    if ota_path.name != filename or not ota_path.is_file():
        raise ValueError("OTA file must exist and match the manifest filename")
    _verify_candidate_metadata(payload, ota_path)

    output_dir.mkdir(parents=True, exist_ok=True)
    staged_ota = output_dir / filename
    _atomic_copy(ota_path.resolve(), staged_ota)
    package["size_bytes"] = staged_ota.stat().st_size
    package["sha256"] = _sha256(staged_ota)
    package["urls"] = [f"http://127.0.0.1:{port}/{quote(filename)}"]
    payload["incremental_packages"] = []

    envelope["payload"] = json.dumps(payload, ensure_ascii=False, separators=(",", ":"))
    envelope["signature_b64"] = ""
    output_manifest = output_dir / "manifest-dev.json"
    _atomic_write(output_manifest, json.dumps(envelope, indent=2, ensure_ascii=False) + "\n")
    return output_manifest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, type=Path,
                        help="unsigned manifest-dev.json for the candidate")
    parser.add_argument("--ota", required=True, type=Path,
                        help="full A/B OTA ZIP matching full_package.filename")
    parser.add_argument("--output-dir", required=True, type=Path,
                        help="dedicated directory served by ota_test_server.py")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    manifest = prepare_local_ota(args.manifest, args.ota, args.output_dir, args.port)
    payload = json.loads(json.loads(manifest.read_text(encoding="utf-8"))["payload"])
    package = payload["full_package"]
    print(f"Prepared {manifest}")
    print(f"Package: {package['filename']} ({package['size_bytes']} bytes)")
    print(f"SHA-256: {package['sha256']}")
    print(f"URL: {package['urls'][0]}")


if __name__ == "__main__":
    main()
