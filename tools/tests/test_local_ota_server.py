"""Loopback OTA test server and unsigned dev manifest preparation tests."""

import hashlib
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from zipfile import ZipFile

from tools.ota_test_server import Handler
from tools.prepare_local_ota import prepare_local_ota


class QuietHandler(Handler):
    def log_message(self, fmt: str, *args: object) -> None:
        pass


class LocalOtaTestServerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="ps4-local-ota-test-"))

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _start_server(self):
        server = ThreadingHTTPServer(("127.0.0.1", 0), QuietHandler)
        server.root = self.tmp
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(server.server_close)
        self.addCleanup(thread.join, 2)
        self.addCleanup(server.shutdown)
        return server.server_address[1]

    def test_range_head_and_traversal(self):
        payload = b"local-ota-server-range-check\n"
        (self.tmp / "sample.zip").write_bytes(payload)
        port = self._start_server()
        base = f"http://127.0.0.1:{port}"

        with urllib.request.urlopen(urllib.request.Request(
                base + "/sample.zip", headers={"Range": "bytes=6-13"})) as response:
            self.assertEqual(response.status, 206)
            self.assertEqual(response.headers.get("Content-Range"),
                             f"bytes 6-13/{len(payload)}")
            self.assertEqual(response.read(), payload[6:14])

        with urllib.request.urlopen(urllib.request.Request(
                base + "/sample.zip", method="HEAD")) as response:
            self.assertEqual(response.status, 200)
            self.assertEqual(response.headers.get("Accept-Ranges"), "bytes")
            self.assertEqual(int(response.headers["Content-Length"]), len(payload))

        with self.assertRaises(urllib.error.HTTPError) as error:
            urllib.request.urlopen(base + "/%2e%2e/etc/passwd")
        self.assertEqual(error.exception.code, 404)
        error.exception.close()

        request = urllib.request.Request(base + "/sample.zip", data=b"bad", method="PUT")
        with self.assertRaises(urllib.error.HTTPError) as error:
            urllib.request.urlopen(request)
        self.assertEqual(error.exception.code, 405)
        error.exception.close()

    def test_prepares_only_unsigned_dev_full_ota(self):
        ota = self.tmp / "candidate.zip"
        fingerprint = "Android/ps4_android/ps4:17/CP2A.260605.016/1:eng/test-keys"
        build_utc = 1798000000
        with ZipFile(ota, "w") as archive:
            archive.writestr("payload.bin", b"CrAUtest A/B OTA bytes")
            archive.writestr("META-INF/com/android/metadata", (
                "ota-type=AB\n"
                f"post-build={fingerprint}\n"
                f"post-timestamp={build_utc}\n"
                "pre-device=ps4\n"
            ))
        manifest = self.tmp / "manifest-input.json"
        payload = {
            "channel": "dev",
            "sequence": 8,
            "build_fingerprint": fingerprint,
            "build_utc": build_utc,
            "device": "ps4",
            "product": "ps4_android",
            "full_package": {
                "filename": ota.name,
                "size_bytes": 1,
                "sha256": "0" * 64,
                "urls": ["https://example.invalid/candidate.zip"],
            },
            "incremental_packages": [{"filename": "old-to-new.zip"}],
        }
        manifest.write_text(json.dumps({
            "payload": json.dumps(payload),
            "signature_alg": "SHA256withRSA",
            "signature_b64": "",
        }), encoding="utf-8")
        output = self.tmp / "served"
        output.mkdir()
        (output / ota.name).symlink_to(ota)

        result = prepare_local_ota(manifest, ota, output)
        envelope = json.loads(result.read_text(encoding="utf-8"))
        prepared = json.loads(envelope["payload"])
        package = prepared["full_package"]
        self.assertEqual(package["size_bytes"], ota.stat().st_size)
        self.assertEqual(package["sha256"], hashlib.sha256(ota.read_bytes()).hexdigest())
        self.assertEqual(package["urls"], [
            f"http://127.0.0.1:8765/{ota.name}",
        ])
        self.assertEqual(prepared["incremental_packages"], [])
        self.assertEqual(envelope["signature_b64"], "")
        self.assertEqual((output / ota.name).read_bytes(), ota.read_bytes())
        self.assertFalse((output / ota.name).is_symlink())

    def test_refuses_signed_or_non_dev_manifest(self):
        ota = self.tmp / "candidate.zip"
        ota.write_bytes(b"test")
        for channel, signature in (("dev", "signed"), ("stable", "")):
            manifest = self.tmp / f"{channel}-{bool(signature)}.json"
            payload = {"channel": channel, "full_package": {"filename": ota.name}}
            manifest.write_text(json.dumps({
                "payload": json.dumps(payload), "signature_b64": signature,
            }), encoding="utf-8")
            with self.assertRaises(ValueError):
                prepare_local_ota(manifest, ota, self.tmp / "served")


if __name__ == "__main__":
    unittest.main()
