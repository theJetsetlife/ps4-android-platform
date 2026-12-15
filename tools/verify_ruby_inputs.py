#!/usr/bin/env python3
"""Read-only verification of the pinned Googlebook Ruby 17068098 inputs."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
from typing import Any


REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_LOCK = REPOSITORY_ROOT / "device/sony/ps4/ruby-17068098.lock.json"
LOCK_FORMAT = "PS4-Ruby-source-lock-v1"
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
CHUNK_BYTES = 8 * 1024 * 1024


def is_within(path: Path, parent: Path) -> bool:
    try:
        path.relative_to(parent)
        return True
    except ValueError:
        return False


def validate_record(record: Any, label: str) -> dict[str, Any]:
    if not isinstance(record, dict):
        raise ValueError(f"{label}: expected an object")
    filename = record.get("filename")
    size = record.get("size_bytes")
    digest = record.get("sha256")
    if not isinstance(filename, str) or not filename or Path(filename).name != filename:
        raise ValueError(f"{label}: filename must be a plain file name")
    if isinstance(size, bool) or not isinstance(size, int) or size <= 0:
        raise ValueError(f"{label}: size_bytes must be a positive integer")
    if not isinstance(digest, str) or not SHA256_RE.fullmatch(digest):
        raise ValueError(f"{label}: sha256 must be a lowercase SHA-256 digest")
    return {"filename": filename, "size_bytes": size, "sha256": digest}


def load_lock(path: Path) -> dict[str, Any]:
    lock = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(lock, dict) or lock.get("format") != LOCK_FORMAT:
        raise ValueError(f"unsupported Ruby source lock: {path}")
    source = lock.get("source")
    if not isinstance(source, dict) or not isinstance(source.get("build"), str):
        raise ValueError("lock is missing Ruby source/build identity")
    archive = validate_record(source.get("recovery_archive"), "recovery_archive")
    if not isinstance(source.get("recovery_url"), str) or not source["recovery_url"].startswith("https://"):
        raise ValueError("lock is missing the HTTPS recovery source URL")
    gbvendor = validate_record(lock.get("gbvendor"), "gbvendor")
    partitions = lock.get("partitions")
    if not isinstance(partitions, list) or not partitions:
        raise ValueError("lock must contain a non-empty partitions list")
    checked_partitions = [validate_record(item, "partition") for item in partitions]
    names = [item["filename"] for item in checked_partitions]
    if len(names) != len(set(names)):
        raise ValueError("lock contains duplicate partition filenames")
    if archive["filename"] != "recovery.zip" or gbvendor["filename"] != "GBVENDOR.img":
        raise ValueError("lock has unexpected recovery archive or GBVENDOR filename")
    return {
        "source": {**source, "recovery_archive": archive},
        "gbvendor": gbvendor,
        "partitions": checked_partitions,
    }


def resolve_external_file(value: Path, label: str, repository_root: Path) -> Path:
    original = value.expanduser()
    if not original.is_absolute():
        original = Path.cwd() / original
    lexical = original.absolute()
    resolved = original.resolve(strict=True)
    root = repository_root.resolve()
    if is_within(lexical, root) or is_within(resolved, root):
        raise ValueError(f"{label}: input files must remain outside the Git worktree")
    if original.is_symlink():
        raise ValueError(f"{label}: symlink inputs are not accepted")
    if not resolved.is_file():
        raise ValueError(f"{label}: not a regular file")
    return resolved


def hash_file(path: Path) -> tuple[int, str]:
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as stream:
        while True:
            block = stream.read(CHUNK_BYTES)
            if not block:
                break
            size += len(block)
            digest.update(block)
    return size, digest.hexdigest()


def compare_file(path: Path, record: dict[str, Any], label: str) -> list[str]:
    actual_size, actual_digest = hash_file(path)
    errors = []
    if actual_size != record["size_bytes"]:
        errors.append(f"{label}: size mismatch (expected {record['size_bytes']}, got {actual_size})")
    if actual_digest != record["sha256"]:
        errors.append(f"{label}: SHA-256 mismatch")
    return errors


def verify_inputs(
    lock: dict[str, Any],
    archive_path: Path,
    partitions_dir: Path,
    gbvendor_path: Path,
    repository_root: Path = REPOSITORY_ROOT,
) -> list[str]:
    errors: list[str] = []
    inputs: list[tuple[str, Path, dict[str, Any]]] = [
        ("recovery.zip", archive_path, lock["source"]["recovery_archive"]),
        ("GBVENDOR.img", gbvendor_path, lock["gbvendor"]),
    ]
    partitions_dir_original = partitions_dir.expanduser()
    if not partitions_dir_original.is_absolute():
        partitions_dir_original = Path.cwd() / partitions_dir_original
    try:
        partitions_dir_resolved = partitions_dir_original.resolve(strict=True)
        root = repository_root.resolve()
        if (is_within(partitions_dir_original.absolute(), root)
                or is_within(partitions_dir_resolved, root)):
            raise ValueError("partition directory must remain outside the Git worktree")
        if partitions_dir_original.is_symlink() or not partitions_dir_resolved.is_dir():
            raise ValueError("partition path must be a non-symlink directory")
    except (OSError, ValueError) as error:
        errors.append(f"partitions: {error}")
        partitions_dir_resolved = None

    for label, path_value, record in inputs:
        try:
            path = resolve_external_file(path_value, label, repository_root)
            errors.extend(compare_file(path, record, label))
        except (OSError, ValueError) as error:
            errors.append(f"{label}: {error}")

    if partitions_dir_resolved is not None:
        for record in lock["partitions"]:
            label = record["filename"]
            try:
                path = resolve_external_file(partitions_dir_resolved / label, label, repository_root)
                errors.extend(compare_file(path, record, label))
            except (OSError, ValueError) as error:
                errors.append(f"{label}: {error}")
    return errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True, help="local recovery.zip outside the Git worktree")
    parser.add_argument("--partitions", type=Path, required=True, help="directory containing the extracted partition images")
    parser.add_argument("--gbvendor", type=Path, required=True, help="local GBVENDOR.img outside the Git worktree")
    parser.add_argument("--lock", type=Path, default=DEFAULT_LOCK, help="source lock (defaults to the 17068098 lock)")
    args = parser.parse_args(argv)
    try:
        lock = load_lock(args.lock.expanduser().resolve(strict=True))
    except (OSError, ValueError, json.JSONDecodeError) as error:
        print(f"unusable source lock: {error}", file=sys.stderr)
        return 2
    errors = verify_inputs(lock, args.archive, args.partitions, args.gbvendor)
    if errors:
        for error in errors:
            print(f"FAIL {error}", file=sys.stderr)
        return 1
    print(
        f"Verified Ruby build {lock['source']['build']}: recovery archive, "
        f"{len(lock['partitions'])} partition images, and GBVENDOR."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
