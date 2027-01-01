#!/usr/bin/env python3
"""Generate offline Android 17 release signing keys for the PS4 Android Platform.

Creates a restricted (0700) key directory OUTSIDE Git containing:
  - AOSP APK/OTA keys (releasekey, platform, shared, media, networkstack,
    sdk_sandbox, bluetooth, nfc, verity) as RSA-4096 .x509.pem + .pk8
  - AVB RSA-4096 private key (avb_rsa4096.pem) and extracted public key
    (avb_rsa4096.avbpubkey) for ps4-abl
  - OTA manifest RSA-4096 keypair (manifest_rsa4096.pem / manifest_rsa4096_pub.pem)

NEVER commit private keys to Git. This script refuses to write inside a Git repo.
"""

import argparse
import os
from pathlib import Path
import subprocess
import sys

APK_KEYS = (
    "releasekey",
    "platform",
    "shared",
    "media",
    "networkstack",
    "sdk_sandbox",
    "bluetooth",
    "nfc",
    "verity",
)


def is_inside_git_repo(path: Path) -> bool:
    cur = path.resolve()
    for parent in (cur, *cur.parents):
        # A worktree has a .git file. An empty .git folder is not a repository.
        if (parent / ".git").is_file() or (parent / ".git/HEAD").exists():
            return True
    return False


def run(cmd):
    subprocess.run(cmd, check=True)


def generate_x509_and_pk8(out_dir: Path, name: str, subject: str, days: int):
    pem_key = out_dir / f"{name}.private.pem"
    x509 = out_dir / f"{name}.x509.pem"
    pk8 = out_dir / f"{name}.pk8"
    run([
        "openssl", "genpkey", "-algorithm", "RSA",
        "-pkeyopt", "rsa_keygen_bits:4096",
        "-out", str(pem_key),
    ])
    os.chmod(pem_key, 0o600)
    run([
        "openssl", "req", "-new", "-x509", "-sha256",
        "-key", str(pem_key),
        "-out", str(x509),
        "-days", str(days),
        "-subj", subject,
    ])
    run([
        "openssl", "pkcs8", "-topk8", "-nocrypt",
        "-in", str(pem_key),
        "-outform", "DER",
        "-out", str(pk8),
    ])
    os.chmod(pk8, 0o600)
    pem_key.unlink()


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir", type=Path, help="New offline directory outside Git")
    ap.add_argument("--subject", default="/CN=PS4 Android Platform Release/O=PS4 Android/C=US")
    ap.add_argument("--days", type=int, default=10000)
    ap.add_argument("--avbtool", type=Path, help="Optional path to AOSP avbtool to extract .avbpubkey")
    ap.add_argument("--allow-in-tmp", action="store_true",
                    help="Allow generation in a temporary directory for automated tests")
    args = ap.parse_args()

    out = args.out_dir.resolve()
    if is_inside_git_repo(out):
        sys.exit(f"REFUSED: {out} is inside a Git repository. Keep private keys outside Git.")
    if out.exists() and any(out.iterdir()):
        sys.exit(f"REFUSED: {out} already exists and is non-empty.")
    out.mkdir(parents=True, mode=0o700, exist_ok=True)
    os.chmod(out, 0o700)

    for key_name in APK_KEYS:
        generate_x509_and_pk8(out, key_name, args.subject, args.days)

    avb_priv = out / "avb_rsa4096.pem"
    run(["openssl", "genpkey", "-algorithm", "RSA",
         "-pkeyopt", "rsa_keygen_bits:4096", "-out", str(avb_priv)])
    os.chmod(avb_priv, 0o600)
    if args.avbtool and args.avbtool.exists():
        run([str(args.avbtool), "extract_public_key",
             "--key", str(avb_priv),
             "--output", str(out / "avb_rsa4096.avbpubkey")])

    mf_priv = out / "manifest_rsa4096.pem"
    mf_pub = out / "manifest_rsa4096_pub.pem"
    run(["openssl", "genpkey", "-algorithm", "RSA",
         "-pkeyopt", "rsa_keygen_bits:4096", "-out", str(mf_priv)])
    os.chmod(mf_priv, 0o600)
    run(["openssl", "pkey", "-in", str(mf_priv), "-pubout", "-out", str(mf_pub)])

    print(f"Generated offline release keyset in {out}")
    print(f"  APK/OTA keys: {', '.join(APK_KEYS)}")
    print(f"  AVB key:      {avb_priv.name}")
    print(f"  Manifest pub: {mf_pub.name} (embed into Ps4SystemUpdater ota_manifest_pubkey_pem)")


if __name__ == "__main__":
    main()
