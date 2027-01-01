#!/usr/bin/env python3
"""Check that ps4-abl accepts the key a vbmeta image is signed with.

ps4-abl is in the loader payload, in Android and in recovery. A console whose
copy does not know the key refuses the image, so check every copy that will
have to load it: also the one in the release users update from.
"""

import argparse
import hashlib
from pathlib import Path
import struct
import sys

KEYS = Path(__file__).resolve().parents[2] / "payload/ps4-abl/keys"
TEST_KEY = "aosp-testkey_rsa4096"


def vbmeta_key(image):
    """The public key inside a vbmeta image. avbtool checks the signature."""
    header = image[:256]
    if len(header) != 256 or header[:4] != b"AVB0":
        raise ValueError("not a vbmeta image")
    authentication, = struct.unpack_from(">Q", header, 12)
    offset, size = struct.unpack_from(">QQ", header, 64)
    start = 256 + authentication + offset
    key = image[start:start + size]
    if not size or len(key) != size:
        raise ValueError("vbmeta is not signed")
    return key


def key_name(key):
    for path in sorted(KEYS.glob("*.avbpubkey")):
        if path.read_bytes() == key:
            return path.stem
    raise ValueError(f"vbmeta is signed by an unknown key, sha1 {hashlib.sha1(key).hexdigest()}")


def check(vbmeta, loaders=(), *, release=False):
    key = vbmeta_key(Path(vbmeta).read_bytes())
    name = key_name(key)
    test_key = (KEYS / f"{TEST_KEY}.avbpubkey").read_bytes()
    if release and name == TEST_KEY:
        raise ValueError("vbmeta is signed by AOSP's public test key")
    for path in loaders:
        data = Path(path).read_bytes()
        if key not in data:
            raise ValueError(f"{path} does not accept {name}")
        if release and test_key in data:
            raise ValueError(f"{path} still accepts AOSP's public test key")
    return name


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("vbmeta", type=Path)
    parser.add_argument("loader", type=Path, nargs="*", help="files with ps4-abl in them, uncompressed")
    parser.add_argument("--release", action="store_true", help="refuse the AOSP test key everywhere")
    args = parser.parse_args()
    try:
        name = check(args.vbmeta, args.loader, release=args.release)
    except (OSError, ValueError) as error:
        sys.exit(f"AVB key check failed: {error}")
    print(f"AVB key check passed: {name}, accepted by {len(args.loader)} loaders")


if __name__ == "__main__":
    main()
