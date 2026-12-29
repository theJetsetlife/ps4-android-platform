#!/usr/bin/env python3
"""Host tests for EAP-key internal payload OTA support and manifest loader_payload."""

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "release"))

import ps4_eap_payload  # noqa: E402
import verify_ota_artifact  # noqa: E402


class TestEapPayloadOta(unittest.TestCase):
    def test_stage_and_atomic_overwrite(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            elf = d / "googlebook-loader.elf"
            elf.write_bytes(b"\x7fELF" + b"\x02\x01\x01\x00" + b"ps4-loader-payload-test" * 64)
            digest = hashlib.sha256(elf.read_bytes()).hexdigest()

            stage_dir = d / "efi"
            pending = ps4_eap_payload.stage_for_orbis(elf, digest, stage_dir)
            self.assertTrue(pending.is_file())
            self.assertEqual(ps4_eap_payload.sha256_file(pending), digest)
            sha_txt = (stage_dir / "googlebook-loader.elf.sha256").read_text(encoding="utf-8")
            self.assertIn(digest, sha_txt)

            # Atomic overwrite into simulated /user/data/nexHEN/payloads
            dst = d / "user" / "data" / "nexHEN" / "payloads" / "googlebook-loader.elf"
            dst.parent.mkdir(parents=True)
            dst.write_bytes(b"\x7fELFold")
            out_digest = ps4_eap_payload.atomic_overwrite(elf, dst, digest)
            self.assertEqual(out_digest, digest)
            self.assertEqual(dst.read_bytes(), elf.read_bytes())

    def test_reject_non_elf_and_bad_sha(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            bad = d / "not-elf.bin"
            bad.write_bytes(b"NOT_AN_ELF")
            digest = hashlib.sha256(bad.read_bytes()).hexdigest()
            with self.assertRaises(ValueError):
                ps4_eap_payload.validate_elf_and_sha(bad, digest)

            elf = d / "good.elf"
            elf.write_bytes(b"\x7fELFtest")
            with self.assertRaises(ValueError):
                ps4_eap_payload.validate_elf_and_sha(elf, "0" * 64)

    def test_dm_crypt_table_and_key_length(self):
        key = bytes(range(32))
        table = ps4_eap_payload.build_dm_crypt_table(1024, "/dev/block/sda27", key)
        self.assertEqual(
            table,
            f"0 1024 crypt aes-xts-plain64 {key.hex()} 0 /dev/block/sda27 0",
        )
        with self.assertRaises(ValueError):
            ps4_eap_payload.build_dm_crypt_table(1024, "/dev/block/sda27", b"short")

    def test_manifest_with_loader_payload(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            tf = d / "target_files.zip"
            with ZipFile(tf, "w") as zf:
                zf.writestr(
                    "SYSTEM/build.prop",
                    "\n".join([
                        "ro.system.build.fingerprint=Android/ps4_android/ps4:17/CP2A/ps4.r5.3:eng/test-keys",
                        "ro.build.display.id=ps4.r5.3",
                        "ro.build.date.utc=1798536000",
                        "ro.build.version.security_patch=2026-06-05",
                        "ro.product.system.device=ps4",
                        "ro.product.system.name=ps4_android",
                        "ro.product.cpu.abi=x86_64",
                    ]),
                )
            ota = d / "out" / "ps4_android-ota-full-ps4.r5.3.zip"
            ota.parent.mkdir()
            ota.write_bytes(b"fake-ota-zip-data")
            elf = d / "googlebook-loader.elf"
            elf.write_bytes(b"\x7fELF" + b"\x00" * 128)
            elf_sha = hashlib.sha256(elf.read_bytes()).hexdigest()

            subprocess.run([
                sys.executable, "-B", str(ROOT / "tools/release/build_release_ota.py"),
                "--aosp-host-bin", str(d),
                "--target-files", str(tf),
                "--out-dir", str(ota.parent),
                "--channel", "dev",
                "--sequence", "2026122901",
                "--release-version", "ps4.r5.3",
                "--mirror", "https://example.invalid/ota",
                "--manifest-only",
                "--full-ota", str(ota),
                "--loader-elf", str(elf),
            ], check=True)

            mf = ota.parent / "manifest-dev.json"
            payload = verify_ota_artifact.verify_manifest(mf, None, ota.parent, 2026122901)
            self.assertIn("loader_payload", payload)
            self.assertEqual(payload["loader_payload"]["sha256"], elf_sha)
            self.assertEqual(
                payload["loader_payload"]["internal_path"],
                "/data/nexHEN/payloads/googlebook-loader.elf",
            )


if __name__ == "__main__":
    unittest.main()
