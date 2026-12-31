# PS4 Android 17 SSD image

This major modification is installed only by flashing a complete whole-disk
`.raw` image to the target SSD. It is not an OTA update and must not be applied
from Settings. This restriction is specific to this major modification; the
Settings updater remains available for later compatible updates. The GitHub
release may store that raw image as numbered
`ps4-android17-cp2a-eng.raw.zst.partNN` files to fit release asset limits; the
flasher joins and decompresses them while writing the raw image to the SSD.
Download every numbered part and the matching `.raw.zst.sha256` file.

## Flash with the Windows installer

Windows installer by Amara Fazackerley. It needs no Python and no arguments.

1. Connect the target SSD to the PC.
2. Download `flash_ps4_ssd.exe` from the release.
3. Right-click it and choose **Run as administrator**.
4. It downloads the latest release and asks for the target SSD and the size of
   the Android user data. Everything on the chosen SSD is erased.

To flash an image you already have, give its path as an argument.

## Flash with the Python utility

Use Python 3.11 or newer and the matching
[`flash_ps4_ssd.py`](tools/flash_ps4_ssd.py). For `.zst` input, use Python 3.14+
or install the `zstandard` Python package or the `zstd` command-line utility.

```sh
python3 flash_ps4_ssd.py ps4-android17-cp2a-eng.raw.zst.part00
```

The utility joins the numbered parts, verifies the compressed image against
the adjacent checksum when present, checks the source GPT, then prompts for a
target drive and `userdata` size. Without an
image argument it downloads the latest release; `--release-tag TAG` chooses
another one.

Do not pass an individual part other than `.part00`. Keep all parts together
until reassembly completes. The original parts are preserved by the explicit
`.part00` workflow.

This release uses the matching **googlebook-loader.elf** after flashing. The
standard loader includes netconsole. No separate diagnostic payload is
required. Use the image and loader from the same release. Verify the download
in the directory containing all the parts and scripts before selecting the SSD.

```sh
sha256sum -c SHA256SUMS
```

## First start

The first start takes about 4 minutes on an original PS4 (CUH-1115A). A still
splash picture stays on the TV for part of that time while Android finishes
first-boot initialization. It looks frozen, but it is not. **Do not switch the
PS4 off.** Wait at least 15 minutes before you treat it as a fault. Later
restarts take under a minute.

## Capture kernel logs

Connect the PS4 and computer by Ethernet to the same LAN. Confirm the console
has a wired IPv4 address before starting the loader. The loader reads that
address when it runs. If the console has no address, it skips network logging.
The kernel hides the HDMI console and displays a 1080p splash on a compatible
framebuffer. Kernel messages still go to the wired interface.

1. Download **`receive_netconsole.py`** from the draft. It needs Python 3.11+
   and uses only the standard library. Open a terminal in a writable folder
   containing the script. No admin rights or ADB connection are needed.
2. Run the first command below to check local multicast. If several adapters
   appear, enter the number beside the PC's wired Ethernet address. A PASS
   checks the local socket only. Run the second command to start recording.
3. Wait for **Listening**, then launch the matching loader on the console.
   The receiver prints **Receiving from** with the sender address and
   displays the kernel log. For authorized ADB logging, start the ADB
   watcher in a second terminal while the receiver stays open.
4. Leave the receiver running through restarts. Press Ctrl+C to finish.
   It prints the path to the timestamped log, packet count and byte count.
   Each session uses a new file. Review logs for personal details before sharing.

Linux or macOS

```sh
python3 receive_netconsole.py --self-test
python3 receive_netconsole.py
```

Windows Terminal or PowerShell

```powershell
py -3 receive_netconsole.py --self-test
py -3 receive_netconsole.py
```

Use `--list` to see detected adapters. If detection misses Ethernet, supply
the PC's wired IPv4 address directly. Replace both capitalized placeholders
in this optional example. Use `--quiet` for file-only logging during busy boots.

```sh
python3 receive_netconsole.py REPLACE_WITH_PC_WIRED_IPV4 --source REPLACE_WITH_CONSOLE_IPV4 --output first-boot.log --quiet
```

The receiver joins IPv4 multicast group `239.255.66.66` on UDP port `6666`.
Messages are unencrypted and can contain device and network identifiers.
Use a trusted LAN. Any subscriber on that multicast network can read them.
If no packets arrive, check the wired interface, UDP firewall rules and
multicast support on the switch. Use `--source REPLACE_WITH_CONSOLE_IPV4` to
select one console when testing several. A custom unicast build is also
available from source. Keep logs and custom receiver settings private.

`sha256.json` records the complete raw image and partition hashes.
`SHA256SUMS` covers the downloadable files, including the numbered parts.
