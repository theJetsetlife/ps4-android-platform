"""Automated release tooling, manifest signature, replay/downgrade, and HTTP Range resume tests."""

import base64
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.request
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile

REPO = Path(__file__).resolve().parents[2]
GEN_KEYS = REPO / "tools/release/generate_release_keys.py"
BUILD_OTA = REPO / "tools/release/build_release_ota.py"
VERIFY_OTA = REPO / "tools/release/verify_ota_artifact.py"


def _make_mock_target_files(path: Path, fp: str, build_utc: int, display: str):
    with ZipFile(path, "w", compression=ZIP_DEFLATED) as zf:
        bp = (
            f"ro.build.fingerprint={fp}\n"
            f"ro.system.build.fingerprint={fp}\n"
            f"ro.build.display.id={display}\n"
            f"ro.build.date.utc={build_utc}\n"
            f"ro.build.version.security_patch=2026-06-05\n"
            f"ro.product.device=ps4\n"
            f"ro.product.name=ps4_android\n"
            f"ro.product.cpu.abi=x86_64\n"
        )
        zf.writestr("SYSTEM/build.prop", bp)


def _make_mock_ota_zip(path: Path, payload_bytes: bytes):
    file_hash = base64.b64encode(hashlib.sha256(payload_bytes).digest()).decode("ascii")
    props = (
        f"FILE_HASH={file_hash}\n"
        f"FILE_SIZE={len(payload_bytes)}\n"
        f"METADATA_HASH={file_hash}\n"
        f"METADATA_SIZE=64\n"
    )
    meta = (
        "ota-type=AB\n"
        "post-build=Android/ps4_android/ps4:17/CP2A.260605.016/2:userdebug/release-keys\n"
        "post-timestamp=1798000000\n"
    )
    with ZipFile(path, "w") as zf:
        zf.writestr("payload.bin", payload_bytes, compress_type=ZIP_STORED)
        zf.writestr("payload_properties.txt", props, compress_type=ZIP_DEFLATED)
        zf.writestr("META-INF/com/android/metadata", meta, compress_type=ZIP_DEFLATED)


class ReleasePipelineAndHttpResumeTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="ps4-release-test-"))

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_refuses_generating_keys_inside_git_repo(self):
        r = subprocess.run(
            [sys.executable, "-B", str(GEN_KEYS), str(REPO / "work/forbidden-keys-test")],
            capture_output=True, text=True,
        )
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("REFUSED", r.stderr + r.stdout)

    def test_signing_replaces_every_public_key(self):
        sys.path.insert(0, str(BUILD_OTA.parent))
        import build_release_ota
        args = build_release_ota.signing_args(Path("/k"), Path("/avb.pem"), Path("in.zip"), Path("out.zip"))
        for name in ("bluetooth", "nfc"):
            self.assertIn(f"build/make/target/product/security/{name}=/k/{name}", args)
        self.assertEqual(args[args.index("--avb_vbmeta_key") + 1], "/avb.pem")
        # Only vbmeta: the tool stops on a key for a partition that is not chained.
        self.assertEqual([a for a in args if a.endswith("_key")], ["--avb_vbmeta_key"])

    def test_release_keys_manifest_signing_and_tamper_rejection(self):
        keys_dir = self.tmp / "keys"
        out_dir = self.tmp / "release"
        out_dir.mkdir()
        subprocess.run([sys.executable, "-B", str(GEN_KEYS), str(keys_dir)], check=True)
        self.assertTrue((keys_dir / "manifest_rsa4096.pem").is_file())
        self.assertTrue((keys_dir / "manifest_rsa4096_pub.pem").is_file())
        self.assertTrue((keys_dir / "releasekey.x509.pem").is_file())

        prev_tf = self.tmp / "prev_target_files.zip"
        new_tf = self.tmp / "new_target_files.zip"
        _make_mock_target_files(
            prev_tf,
            "Android/ps4_android/ps4:17/CP2A.260605.016/1:userdebug/release-keys",
            1797000000,
            "ps4_android-r1",
        )
        _make_mock_target_files(
            new_tf,
            "Android/ps4_android/ps4:17/CP2A.260605.016/2:userdebug/release-keys",
            1798000000,
            "ps4_android-r2",
        )
        full_ota = out_dir / "ps4_android-ota-full-17.0-r2.zip"
        inc_ota = out_dir / "ps4_android-ota-inc-r1-to-r2.zip"
        _make_mock_ota_zip(full_ota, b"CrAU" + b"\x00\x00\x00\x02" + b"F" * 4096)
        _make_mock_ota_zip(inc_ota, b"CrAU" + b"\x00\x00\x00\x02" + b"I" * 1024)

        subprocess.run([
            sys.executable, "-B", str(BUILD_OTA),
            "--aosp-host-bin", str(self.tmp),
            "--target-files", str(new_tf),
            "--prev-target-files", str(prev_tf),
            "--out-dir", str(out_dir),
            "--keys-dir", str(keys_dir),
            "--channel", "stable",
            "--sequence", "42",
            "--release-version", "17.0-ps4-r2",
            "--release-notes", "Full A/B OTA + Baikal kexec support",
            "--gdrive-full-id", "1AbCdEfGhIjKlMnOpQrStUvWxYz",
            "--ia-item", "ps4-android17-ota-r2",
            "--mirror", "https://mirror.example.org/ps4-ota",
            "--manifest-only",
            "--full-ota", str(full_ota),
            "--inc-ota", str(inc_ota),
        ], check=True)

        mf = out_dir / "manifest-stable.json"
        payload_doc = json.loads(json.loads(mf.read_text())["payload"])
        self.assertEqual(
            payload_doc["full_package"]["urls"][0],
            "https://archive.org/download/ps4-android17-ota-r2/ps4_android-ota-full-17.0-r2.zip",
        )
        self.assertEqual(
            payload_doc["full_package"]["urls"][1],
            "https://drive.usercontent.google.com/download?id=1AbCdEfGhIjKlMnOpQrStUvWxYz&export=download&confirm=t",
        )
        # Valid manifest + valid OTA zips pass verification
        subprocess.run([
            sys.executable, "-B", str(VERIFY_OTA),
            "--manifest", str(mf),
            "--pubkey", str(keys_dir / "manifest_rsa4096_pub.pem"),
            "--artifacts-dir", str(out_dir),
            "--min-sequence", "42",
            "--ota-zip", str(full_ota),
        ], check=True)

        # Replay protection: min-sequence 43 must reject sequence 42
        r_replay = subprocess.run([
            sys.executable, "-B", str(VERIFY_OTA),
            "--manifest", str(mf),
            "--pubkey", str(keys_dir / "manifest_rsa4096_pub.pem"),
            "--min-sequence", "43",
        ], capture_output=True, text=True)
        self.assertNotEqual(r_replay.returncode, 0)
        self.assertIn("Replay detected", r_replay.stderr + r_replay.stdout)

        # Tampered manifest payload must fail RSA signature verification
        tampered = out_dir / "manifest-tampered.json"
        env = json.loads(mf.read_text())
        env["payload"] = env["payload"].replace("17.0-ps4-r2", "17.0-ps4-evil")
        tampered.write_text(json.dumps(env))
        r_tamper = subprocess.run([
            sys.executable, "-B", str(VERIFY_OTA),
            "--manifest", str(tampered),
            "--pubkey", str(keys_dir / "manifest_rsa4096_pub.pem"),
        ], capture_output=True, text=True)
        self.assertNotEqual(r_tamper.returncode, 0)
        self.assertIn("signature verification FAILED", r_tamper.stderr + r_tamper.stdout)

    def test_http_range_resume_simulation(self):
        payload = bytes((i * 31) & 0xFF for i in range(65536))
        expected_sha = hashlib.sha256(payload).hexdigest()

        class RangeHandler(BaseHTTPRequestHandler):
            def do_GET(self):
                rng = self.headers.get("Range")
                if rng and rng.startswith("bytes="):
                    start = int(rng.split("=", 1)[1].split("-", 1)[0])
                    part = payload[start:]
                    self.send_response(206)
                    self.send_header("Content-Range", f"bytes {start}-{len(payload)-1}/{len(payload)}")
                    self.send_header("Content-Length", str(len(part)))
                    self.end_headers()
                    self.wfile.write(part)
                else:
                    # Simulate interrupted first transfer (send first 16384 bytes only)
                    self.send_response(200)
                    self.send_header("Content-Length", str(len(payload)))
                    self.end_headers()
                    self.wfile.write(payload[:16384])

            def log_message(self, *args):
                pass

        srv = ThreadingHTTPServer(("127.0.0.1", 0), RangeHandler)
        t = threading.Thread(target=srv.serve_forever, daemon=True)
        t.start()
        try:
            url = f"http://127.0.0.1:{srv.server_port}/ota.zip"
            # Part 1: interrupted download gets 16384 bytes
            partial = bytearray()
            try:
                with urllib.request.urlopen(url, timeout=5) as resp:
                    partial.extend(resp.read(16384))
            except Exception:
                pass
            self.assertEqual(len(partial), 16384)
            # Part 2: Range resume fetches remaining 49152 bytes with HTTP 206
            req = urllib.request.Request(url, headers={"Range": f"bytes={len(partial)}-"})
            with urllib.request.urlopen(req, timeout=5) as resp:
                self.assertEqual(resp.status, 206)
                self.assertTrue(resp.headers["Content-Range"].startswith("bytes 16384-"))
                partial.extend(resp.read())
            self.assertEqual(len(partial), len(payload))
            self.assertEqual(hashlib.sha256(partial).hexdigest(), expected_sha)
        finally:
            srv.shutdown()
            srv.server_close()


if __name__ == "__main__":
    unittest.main()
