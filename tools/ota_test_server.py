#!/usr/bin/env python3
"""Read-only, loopback-only HTTP server for PS4 OTA testing.

The server is intentionally limited to a dedicated staging directory and the
IPv4 loopback interface. The PS4 reaches it with `adb reverse`, so no LAN
address is embedded in the app or exposed by the server. It supports the
single byte-range requests used by the PS4 updater's resumable downloader.
"""

from __future__ import annotations

import argparse
import mimetypes
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit


DEFAULT_PORT = 8765
CHUNK_SIZE = 1024 * 1024


class Handler(BaseHTTPRequestHandler):
    server_version = "PS4-OTATest/1.0"

    def _reply(self, status: int, message: bytes = b"") -> None:
        self.send_response(status)
        self.send_header("Content-Length", str(len(message)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        if self.command != "HEAD" and message:
            self.wfile.write(message)

    def _file_path(self) -> Path | None:
        raw_path = unquote(urlsplit(self.path).path)
        if "\\" in raw_path or "\x00" in raw_path:
            return None
        parts = [part for part in raw_path.split("/") if part]
        if not parts or any(part in (".", "..") for part in parts):
            return None
        root: Path = self.server.root  # type: ignore[attr-defined]
        try:
            path = (root / Path(*parts)).resolve(strict=True)
            path.relative_to(root)
        except (OSError, ValueError):
            return None
        return path if path.is_file() else None

    def _serve_file(self) -> None:
        peer = self.client_address[0]
        if peer != "127.0.0.1":
            self._reply(403, b"client not allowed\n")
            return

        path = self._file_path()
        if path is None:
            self._reply(404, b"not found\n")
            return

        size = path.stat().st_size
        start, end, partial = 0, max(size - 1, 0), False
        range_header = self.headers.get("Range")
        if range_header:
            if not range_header.startswith("bytes=") or "," in range_header:
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{size}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            spec = range_header[6:].strip()
            left, separator, right = spec.partition("-")
            if not separator:
                start = size
            elif left:
                try:
                    start = int(left)
                    end = int(right) if right else max(size - 1, 0)
                except ValueError:
                    start = size
            elif right:
                try:
                    suffix = int(right)
                except ValueError:
                    suffix = 0
                if suffix > 0:
                    start = max(0, size - suffix)
            else:
                start = size
            if start >= size or end < start or size == 0:
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{size}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            end = min(end, size - 1)
            partial = True

        length = end - start + 1 if size else 0
        self.send_response(206 if partial else 200)
        self.send_header("Content-Type", mimetypes.guess_type(path.name)[0]
                         or "application/octet-stream")
        self.send_header("Content-Length", str(length))
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Cache-Control", "no-store")
        if partial:
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.end_headers()

        if self.command == "GET" and length:
            with path.open("rb") as stream:
                stream.seek(start)
                remaining = length
                while remaining:
                    chunk = stream.read(min(CHUNK_SIZE, remaining))
                    if not chunk:
                        break
                    self.wfile.write(chunk)
                    remaining -= len(chunk)

    def do_GET(self) -> None:  # noqa: N802
        self._serve_file()

    def do_HEAD(self) -> None:  # noqa: N802
        self._serve_file()

    def do_POST(self) -> None:  # noqa: N802
        self._reply(405, b"read-only test server\n")

    def do_PUT(self) -> None:  # noqa: N802
        self._reply(405, b"read-only test server\n")

    def log_message(self, fmt: str, *args: object) -> None:
        print(f"{self.client_address[0]} - {fmt % args}", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    args = parser.parse_args()

    root = args.root.resolve()
    root.mkdir(parents=True, exist_ok=True)
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    server.root = root  # type: ignore[attr-defined]
    print(f"Serving read-only OTA test files from {root}", flush=True)
    print(f"Listening on http://127.0.0.1:{args.port}/ (loopback only)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
