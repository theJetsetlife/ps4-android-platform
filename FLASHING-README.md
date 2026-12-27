# PS4 Android 17 SSD image

This major modification is installed only by flashing a complete whole-disk
`.raw` image to the target SSD. It is not an OTA update and must not be applied
from Settings. This restriction is specific to this major modification; the
Settings updater remains available for later compatible updates. The GitHub
release may store that raw image as numbered
`ps4-android17-cp2a-eng.raw.zst.partNN` files to fit release asset limits; the
flasher joins and decompresses them while writing the raw image to the SSD.
Download every numbered part and the matching `.raw.zst.sha256` file.

## Flash with the Python utility

Use Python 3.11 or newer and the matching
[`flash_ps4_ssd.py`](tools/flash_ps4_ssd.py). For `.zst` input, use Python 3.14+
or install the `zstandard` Python package or the `zstd` command-line utility.

```sh
python3 tools/flash_ps4_ssd.py /path/to/ps4-android17-cp2a-eng.raw.zst.part00
```

The utility joins the numbered parts, verifies the compressed image against
the adjacent checksum when present, checks the source GPT, then prompts for a
target drive and `userdata` size. It can also download the release asset and
its split parts with `--download --release-tag TAG`.

Do not pass an individual part other than `.part00`. Keep all parts together
until reassembly completes. The original parts are preserved by the explicit
`.part00` workflow.

`sha256.json` records package hashes and `reproducibility.json` records the
inputs and packaging details. The [local OTA test guide](docs/LOCAL-OTA-TESTING.md)
only covers isolated testing of the existing updater; it is not a delivery
path for this modification.
