#!/usr/bin/env python3
"""Capture PS4 R5 kernel logs on Ethernet before Android starts. No ADB needed."""

import argparse
from datetime import datetime
from ipaddress import IPv4Address
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import time

GROUP = "239.255.66.66"
PORT = 6666
SOURCE_PORT = 6665


def interfaces():
    """Find local IPv4 addresses without making any outbound connection."""
    found = {}

    def add(address, name):
        ip = IPv4Address(address)
        if not (ip.is_loopback or ip.is_multicast or ip.is_unspecified):
            found[str(ip)] = name

    try:
        if sys.platform.startswith("linux"):
            result = subprocess.check_output(
                ["ip", "-j", "-4", "address", "show", "up"], timeout=4)
            for link in json.loads(result):
                if "MULTICAST" in link.get("flags", []):
                    for addr in link.get("addr_info", []):
                        if addr["family"] == "inet":
                            add(addr["local"], link["ifname"])
        elif sys.platform == "darwin":
            result = subprocess.check_output(["/sbin/ifconfig", "-a"], text=True, timeout=4)
            for block in re.split(r"\n(?=\S)", result):
                if "status: inactive" not in block and "MULTICAST" in block:
                    for addr in re.findall(r"\binet ([0-9.]+)", block):
                        add(addr, block.split(":")[0])
        elif sys.platform == "win32":
            result = subprocess.check_output(
                ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
                 "Get-NetIPConfiguration | ForEach-Object {"
                 "foreach ($a in $_.IPv4Address) { $a.IPAddress + ' ' + $_.InterfaceAlias }}"],
                text=True, errors="replace", timeout=8)
            for line in result.splitlines():
                ip, _, name = line.partition(" ")
                add(ip, name)
    except (OSError, subprocess.SubprocessError, ValueError, KeyError):
        pass
    if not found:
        try:
            for addr in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
                add(addr[4][0], "IPv4")
        except OSError:
            pass
    return list(found.items())


def choose(choices):
    if len(choices) == 1:
        return choices[0][0]
    if not choices or not sys.stdin.isatty():
        raise SystemExit("Pass this PC's Ethernet IPv4 address after the script name.")
    while True:
        try:
            number = int(input("Select the Ethernet interface number > "))
            if 1 <= number <= len(choices):
                return choices[number - 1][0]
        except ValueError:
            pass
        except EOFError:
            raise SystemExit("No interface selected.")
        print("Choose a number from the list.")


def receiver(local_ip):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
        sock.bind(("", PORT))
        membership = socket.inet_aton(GROUP) + socket.inet_aton(str(local_ip))
        sock.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, membership)
        return sock
    except Exception:
        sock.close()
        raise


def self_test(sock, host):
    """Test the selected interface and port. TTL zero keeps the probe local."""
    message = b"PS4 local multicast test " + os.urandom(12)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as tx:
        tx.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(host))
        tx.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 0)
        # Windows uses the receiving socket for this setting.
        for endpoint in (tx, sock):
            endpoint.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_LOOP, 1)
        tx.sendto(message, (GROUP, PORT))
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            sock.settimeout(max(0.01, deadline - time.monotonic()))
            try:
                data, _ = sock.recvfrom(65535)
            except socket.timeout:
                break
            if data == message:
                print(f"PASS  Local multicast works on {host}. The PS4 and LAN are untested.")
                return
    raise SystemExit("No local multicast reply. Check the selected adapter and UDP 6666.")


def display(data):
    # Preserve raw bytes on disk. Never execute escape sequences in the terminal.
    return "".join(c if c.isprintable() or c in "\n\t" else "?"
                   for c in data.decode(errors="replace"))


def capture(sock, host, source, output, quiet):
    sock.settimeout(1)
    fd = os.open(output, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
    count = total = 0
    last = time.monotonic()
    reminded = False
    peers = set()
    with os.fdopen(fd, "wb", buffering=0) as log:
        print(f"Listening on {GROUP} UDP {PORT} via {host}", flush=True)
        print(f"Log  {output.resolve()}\nStart the PS4 loader now. Press Ctrl+C to stop.", flush=True)
        try:
            while True:
                try:
                    data, (address, port) = sock.recvfrom(65535)
                except socket.timeout:
                    if not reminded and time.monotonic() - last > 15:
                        if count:
                            print(f"Idle  {count} packets saved. Still listening.", flush=True)
                        else:
                            print("Waiting for packets. Check wired IPv4, the R5 loader, "
                                  "multicast and inbound UDP 6666.", flush=True)
                        reminded = True
                    continue
                if port != SOURCE_PORT or (source and address != str(source)):
                    continue
                if log.write(data) != len(data):
                    raise OSError("Incomplete log write")
                if address not in peers:
                    peers.add(address)
                    print(f"Receiving from {address}", flush=True)
                last = time.monotonic()
                reminded = False
                count += 1
                total += len(data)
                if not quiet:
                    line = display(data)
                    print(line, end="" if line.endswith("\n") else "\n", flush=True)
        except KeyboardInterrupt:
            pass
        finally:
            print(f"\nSaved {count} packets, {total} bytes to {output.resolve()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host_ip", nargs="?", type=IPv4Address, help="PC Ethernet IPv4 (auto-detected by default)")
    parser.add_argument("--list", action="store_true", help="list local interfaces and exit")
    parser.add_argument("--self-test", action="store_true", help="test local multicast and exit without recording")
    parser.add_argument("--source", type=IPv4Address, help="only save packets from this PS4 IPv4 address")
    parser.add_argument("--output", type=Path, help="new log path (existing files are never overwritten)")
    parser.add_argument("--quiet", action="store_true", help="save raw packets without printing their contents")
    args = parser.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    print("PS4 Android 17   /   Netconsole")
    if args.list or not args.host_ip:
        choices = interfaces()
        for i, (ip, name) in enumerate(choices, 1):
            print(f"  {i:>2}   {ip:<16} {display(name.encode())}")
        if args.list:
            if not choices:
                print("No active IPv4 interface detected. Connect Ethernet or pass an address manually.")
            return
        host = choose(choices)
    else:
        host = str(args.host_ip)
    output = args.output or Path(datetime.now().strftime("netconsole-%Y%m%d-%H%M%S-%f.log"))
    with receiver(host) as sock:
        if args.self_test:
            self_test(sock, host)
        else:
            capture(sock, host, args.source, output, args.quiet)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nCapture stopped.")
    except FileExistsError:
        sys.exit("Log already exists. Use a new --output path or omit --output.")
    except OSError as error:
        sys.exit(f"Cannot capture netconsole ({error}). Check Ethernet IPv4, "
                 "folder permissions and whether another receiver is using UDP 6666.")
