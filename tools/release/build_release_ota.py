#!/usr/bin/env python3
"""Build, sign, and package official AOSP A/B OTA releases for PS4 Android.

Wraps official AOSP releasetools:
  1. sign_target_files_apks  (optional when --keys-dir is provided)
  2. ota_from_target_files   (full OTA + optional incremental OTAs from retained target_files)
  3. Signed manifest-<channel>.json with SHA-256 checksums, Internet Archive
     download URLs, fallback mirrors, and replay/downgrade protection metadata.

Does NOT upload or publish any artifacts.
"""

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZipFile

if __package__:
    from .check_loader_compat import check_loader
else:
    from check_loader_compat import check_loader


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def read_target_files_props(tf_zip: Path) -> dict:
    props = {}
    with ZipFile(tf_zip, "r") as zf:
        for candidate in ("SYSTEM/build.prop", "SYSTEM/etc/build.prop"):
            if candidate in zf.namelist():
                text = zf.read(candidate).decode("utf-8", errors="replace")
                for line in text.splitlines():
                    line = line.strip()
                    if not line or line.startswith("#") or "=" not in line:
                        continue
                    k, v = line.split("=", 1)
                    props[k.strip()] = v.strip()
    return props


def sign_manifest_payload(payload_str: str, priv_key: Path | None) -> tuple[str, str]:
    if not priv_key:
        return "SHA256withRSA", ""
    with tempfile.TemporaryDirectory() as tmp:
        in_p = Path(tmp) / "payload.json"
        sig_p = Path(tmp) / "payload.sig"
        in_p.write_text(payload_str, encoding="utf-8")
        subprocess.run([
            "openssl", "dgst", "-sha256",
            "-sign", str(priv_key),
            "-out", str(sig_p),
            str(in_p),
        ], check=True)
        return "SHA256withRSA", base64.b64encode(sig_p.read_bytes()).decode("ascii")


def gdrive_direct_url(file_id: str) -> str:
    return f"https://drive.usercontent.google.com/download?id={file_id}&export=download&confirm=t"


def build_urls(filename: str, ia_item: str | None, mirrors: list[str],
               gdrive_id: str | None = None) -> list[str]:
    urls = []
    if ia_item:
        urls.append(f"https://archive.org/download/{ia_item}/{filename}")
    if gdrive_id:
        urls.append(gdrive_direct_url(gdrive_id))
    for m in mirrors:
        urls.append(m.rstrip("/") + "/" + filename)
    return urls


def run_releasetool(tool_bin: Path, args: list[str], extra_path: Path, cwd: Path | None = None):
    env = dict(os.environ)
    env["PATH"] = f"{extra_path}:{env.get('PATH', '')}"
    subprocess.run([str(tool_bin), *args], env=env, check=True, cwd=cwd)


def signing_args(keys: Path, avb_key: Path, source: Path, signed: Path) -> list[str]:
    """Arguments that replace every public AOSP key. One vbmeta covers all
    partitions, so only it takes an AVB key. -d does not cover Bluetooth and NFC."""
    public = "build/make/target/product/security"
    return ["-o", "-d", str(keys),
            "-k", f"{public}/bluetooth={keys}/bluetooth",
            "-k", f"{public}/nfc={keys}/nfc",
            "--avb_vbmeta_key", str(avb_key),
            "--avb_vbmeta_algorithm", "SHA256_RSA4096",
            str(source), str(signed)]


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--aosp-host-bin", type=Path, required=True,
                    help="Path to AOSP out/host/linux-x86/bin (contains ota_from_target_files, avbtool, etc.)")
    ap.add_argument("--aosp-top", type=Path,
                    help="Android source tree, required with --keys-dir: the signing tool finds "
                         "the modules' keys relative to it")
    ap.add_argument("--target-files", type=Path, required=True,
                    help="Input unsigned (or pre-signed) target_files.zip")
    ap.add_argument("--out-dir", type=Path, required=True,
                    help="Output directory for release artifacts (keep outside Git)")
    ap.add_argument("--keys-dir", type=Path,
                    help="Offline release keys directory (from generate_release_keys.py)")
    ap.add_argument("--avb-key", type=Path,
                    help="Private AVB key of the channel (default: avb_rsa4096.pem in --keys-dir)")
    ap.add_argument("--manifest-key", type=Path,
                    help="Private manifest key (default: manifest_rsa4096.pem in --keys-dir)")
    ap.add_argument("--wipe-data", choices=("yes", "no"),
                    help="Required with --keys-dir. yes: the update erases all data. Needed when "
                         "the installed build has other app keys, or Android does not start")
    ap.add_argument("--prev-target-files", type=Path, action="append", default=[],
                    help="Retained previous signed target_files.zip for incremental OTA generation")
    ap.add_argument("--channel", choices=("stable", "beta", "dev"), default="dev")
    ap.add_argument("--sequence", type=int, required=True,
                    help="Strictly increasing manifest sequence number for replay protection")
    ap.add_argument("--release-version", required=True, help="Human-readable release version (e.g. 17.0-ps4-r1)")
    ap.add_argument("--release-notes", default="", help="Release notes text or @path/to/notes.txt")
    ap.add_argument("--gdrive-full-id",
                    help="Public Google Drive file ID for full OTA ZIP (e.g. from public OTA Drive folder)")
    ap.add_argument("--gdrive-inc-id", action="append", default=[],
                    help="Public Google Drive file ID(s) for incremental OTA ZIP(s), matching --prev-target-files order")
    ap.add_argument("--ia-item", help="Internet Archive item identifier (e.g. ps4-android17-ota-r1)")
    ap.add_argument("--mirror", action="append", default=[], help="Additional HTTPS mirror base URL")
    ap.add_argument("--manifest-only", action="store_true",
                    help="Skip releasetools execution and generate manifest from existing --full-ota")
    ap.add_argument("--full-ota", type=Path, help="Prebuilt full OTA zip (with --manifest-only)")
    ap.add_argument("--inc-ota", type=Path, action="append", default=[],
                    help="Prebuilt incremental OTA zip paired with --prev-target-files")
    ap.add_argument("--loader-elf", type=Path,
                    help="Matching googlebook-loader.elf payload to include in the signed manifest")
    ap.add_argument("--loader-internal-path",
                    default="/data/nexHEN/payloads/googlebook-loader.elf",
                    help="Target path on the PS4 internal HDD for googlebook-loader.elf")
    ap.add_argument("--gdrive-loader-id",
                    help="Optional Google Drive file ID for googlebook-loader.elf")
    args = ap.parse_args()

    out_dir = args.out_dir.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    host_bin = args.aosp_host_bin.resolve()

    notes = args.release_notes
    if notes.startswith("@"):
        notes = Path(notes[1:]).read_text(encoding="utf-8").strip()

    if not args.gdrive_full_id and not args.ia_item and not args.mirror:
        sys.exit("Provide at least --gdrive-full-id, --ia-item, or --mirror for OTA download URLs.")

    if args.keys_dir and not args.manifest_only and not args.wipe_data:
        sys.exit("State --wipe-data yes or no: new app keys need an update that erases the data.")
    top = args.aosp_top.resolve() if args.aosp_top else None
    if args.keys_dir and not args.manifest_only and not (
            top and (top / "build/make/target/product/security").is_dir()):
        sys.exit("--keys-dir needs --aosp-top, the Android source tree.")
    wipe = ["--wipe_user_data"] if args.wipe_data == "yes" else []
    if wipe and args.prev_target_files:
        sys.exit("An update that erases the data is a full update: leave out --prev-target-files.")
    mf_key = args.manifest_key or (args.keys_dir / "manifest_rsa4096.pem" if args.keys_dir else None)
    if mf_key and not mf_key.is_file():
        sys.exit(f"Missing manifest key: {mf_key}")

    signed_tf = args.target_files.resolve()
    if not args.manifest_only and args.keys_dir:
        keys = args.keys_dir.resolve()
        avb_key = (args.avb_key or keys / "avb_rsa4096.pem").resolve()
        if not avb_key.is_file():
            sys.exit(f"Missing AVB key: {avb_key}")
        signed_tf = out_dir / f"ps4_android-target_files-{args.release_version}-signed.zip"
        sign_args = signing_args(keys, avb_key, args.target_files.resolve(), signed_tf)
        run_releasetool(host_bin / "sign_target_files_apks", sign_args, host_bin, top)

    # Recovery uses the slot's boot kernel. Check the signed target and retained
    # source slots before creating any OTA, copying a loader or signing a manifest.
    if args.loader_elf:
        loader_src = args.loader_elf.resolve()
        try:
            loader = loader_src.read_bytes()
            check_loader(loader, [signed_tf, *args.prev_target_files], target_files=True)
        except (OSError, ValueError) as error:
            sys.exit(f"--loader-elf: {error}")

    props = read_target_files_props(signed_tf)
    fingerprint = props.get("ro.system.build.fingerprint") or props.get("ro.build.fingerprint", "")
    display = props.get("ro.build.display.id", args.release_version)
    build_utc = int(props.get("ro.build.date.utc", "0"))
    sec_patch = props.get("ro.build.version.security_patch", "")
    device = props.get("ro.product.system.device") or props.get("ro.product.device", "ps4")
    product = props.get("ro.product.system.name") or props.get("ro.product.name", "ps4_android")
    abi = props.get("ro.product.cpu.abi", "x86_64")

    if not fingerprint or build_utc <= 0:
        sys.exit(f"Could not read required build.prop metadata from {signed_tf}")

    full_ota = args.full_ota.resolve() if args.full_ota else (
        out_dir / f"ps4_android-ota-full-{args.release_version}.zip"
    )
    if not args.manifest_only:
        ota_args = ["-v", *wipe]
        if args.keys_dir:
            ota_args += ["-k", str(args.keys_dir.resolve() / "releasekey")]
        ota_args += [str(signed_tf), str(full_ota)]
        run_releasetool(host_bin / "ota_from_target_files", ota_args, host_bin)

    inc_entries = []
    for idx, prev_tf in enumerate(args.prev_target_files):
        prev_props = read_target_files_props(prev_tf.resolve())
        src_fp = prev_props.get("ro.system.build.fingerprint") or prev_props.get("ro.build.fingerprint", "")
        if not src_fp:
            sys.exit(f"Previous target_files missing fingerprint: {prev_tf}")
        if args.manifest_only and idx < len(args.inc_ota):
            inc_zip = args.inc_ota[idx].resolve()
        else:
            inc_zip = out_dir / f"ps4_android-ota-inc-{idx}-{args.release_version}.zip"
            inc_args = ["-v", "-i", str(prev_tf.resolve())]
            if args.keys_dir:
                inc_args += ["-k", str(args.keys_dir.resolve() / "releasekey")]
            inc_args += [str(signed_tf), str(inc_zip)]
            run_releasetool(host_bin / "ota_from_target_files", inc_args, host_bin)
        inc_gdrive_id = args.gdrive_inc_id[idx] if idx < len(args.gdrive_inc_id) else None
        inc_entries.append({
            "source_fingerprint": src_fp,
            "filename": inc_zip.name,
            "size_bytes": inc_zip.stat().st_size,
            "sha256": sha256_file(inc_zip),
            "urls": build_urls(inc_zip.name, args.ia_item, args.mirror, inc_gdrive_id),
        })

    payload_obj = {
        "schema_version": 1,
        "channel": args.channel,
        "sequence": args.sequence,
        "release_version": args.release_version,
        "build_display": display,
        "build_fingerprint": fingerprint,
        "build_utc": build_utc,
        "security_patch": sec_patch,
        "device": device,
        "product": product,
        "abi": abi,
        "release_notes": notes,
        "erases_data": bool(wipe),
        "full_package": {
            "filename": full_ota.name,
            "size_bytes": full_ota.stat().st_size,
            "sha256": sha256_file(full_ota),
            "urls": build_urls(full_ota.name, args.ia_item, args.mirror, args.gdrive_full_id),
        },
        "incremental_packages": inc_entries,
    }
    if args.loader_elf:
        loader_dst = out_dir / loader_src.name
        if loader_src != loader_dst:
            loader_dst.write_bytes(loader)
        elif loader_dst.read_bytes() != loader:
            sys.exit("--loader-elf changed during packaging")
        payload_obj["loader_payload"] = {
            "filename": loader_dst.name,
            "size_bytes": len(loader),
            "sha256": hashlib.sha256(loader).hexdigest(),
            "urls": build_urls(loader_dst.name, args.ia_item, args.mirror, args.gdrive_loader_id),
            "internal_path": args.loader_internal_path,
        }
    payload_str = json.dumps(payload_obj, sort_keys=True, separators=(",", ":"))
    sig_alg, sig_b64 = sign_manifest_payload(payload_str, mf_key)

    envelope = {
        "payload": payload_str,
        "signature_alg": sig_alg,
        "signature_b64": sig_b64,
    }
    manifest_path = out_dir / f"manifest-{args.channel}.json"
    manifest_path.write_text(json.dumps(envelope, indent=2) + "\n", encoding="utf-8")
    print(f"Release manifest written: {manifest_path}")
    print(f"  Full OTA: {full_ota.name} ({full_ota.stat().st_size} bytes, sha256={payload_obj['full_package']['sha256']})")
    print(f"  Incremental OTAs: {len(inc_entries)}")
    if "loader_payload" in payload_obj:
        lp = payload_obj["loader_payload"]
        print(f"  Loader ELF: {lp['filename']} ({lp['size_bytes']} bytes, sha256={lp['sha256']}, internal={lp['internal_path']})")


if __name__ == "__main__":
    main()
