# Engineering handoff

## Current checkpoint

**December 24, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#19` · ps4-abl**

This build changes how the console boots. The nexHEN ELF payload now carries
**ps4-abl**, our own Android bootloader, instead of loading a loose `bzImage`
from `EFI-SYSTEM`. ps4-abl reads the SSD's GPT, `misc` and the A/B slot
metadata, verifies the slot with AVB (unmodified AOSP `libavb`), and boots
`boot` + `init_boot`, or `recovery`, through kexec. The image now includes a
recovery with `adbd` and `fastbootd` over TCP. See
[Boot integration: ps4-abl](BOOT-INTEGRATION.md#bootloader-ps4-abl).

| Status | What |
| --- | --- |
| Built, image-checked and flashed | Flashed to the development SSD with `tools/flash_ps4_ssd.py` (primary and backup GPT verified; `boot_a`, `init_boot_a`, `recovery_a` and `vbmeta_a` read back identical; `misc` empty). Android images below; `recovery.img` is a v4 image without a kernel, 32 MiB; its ramdisk has `recovery`, `fastbootd`, `adbd`, `init.recovery.android-desktop.rc` and a fstab with `misc`; 65/65 Ruby apps installed |
| Host-tested | ps4-abl against these images: AVB pass and tamper rejection, A/B tries and fallback, `bootonce-bootloader`, `boot-recovery`, `boot-recovery --fastboot`, lock change with wipe; stock `fastboot` client against the bootloader's fastboot TCP server |
| Not yet tested on a PS4 | ps4-abl raw SSD access and `misc` writes under Orbis, controller input in the bootloader menu, recovery networking, kernel patches 7-9 |

| Artifact (development image; not a public release) | SHA-256 |
| --- | --- |
| `ps4-android17-cp2a-eng.raw` | `d929455193637b872d913556b347ad6b9f473e1e1a1dc355dddf0fdaf5e80f67` |
| `boot_a` (`boot.img`) | `7d7843b4cfe6cdc32ef0e42d070d0b4f73273924298bbb92f34d84b1baa45ccf` |
| `init_boot_a` (`init_boot.img`) | `81540611672596d56a6a0acd8ef90ee86717f7040210abe1f0e7b0dadfa2c4a5` |
| `recovery_a` (`recovery.img`) | `232ba1a6e46ab083dcee98a38b7cfcaac0c4b1a6ebe0d388ed910c75597059e5` |
| `vbmeta_a` (8 MiB padded) | `569bb5c273182f66950cdbd8f593e1dba9a61167fac4b12fce1dbe3a01539514` |
| `super` | `a78fee59bb14c1d0ff35e50250eebb6cb7e87e897ef04df1d29b3ce6ffe7455f` |
| Linux `7.3.0-ps4-boot-test+` `#19` `bzImage` (patches 1-9) | `937269de30b1a3e5b37f277fa3d84c13944ee620720603962a2b9330d34c823e` |

### Changes since the December 23 checkpoint

- **Bootloader and recovery**: `PRODUCT_BUILD_RECOVERY_IMAGE := true` with the
  recovery module set, `BOARD_EXCLUDE_KERNEL_FROM_RECOVERY_IMAGE` (the 32 MiB
  `recovery_a/b` partitions cannot hold the 19 MB kernel),
  [init.recovery.ps4.rc](../device/sony/ps4/init.recovery.ps4.rc) (adbd on 5555,
  `fastbootd.protocol=tcp`), `misc` in `fstab.android-desktop` and
  `file_contexts`, and `recovery_a` (partition 27) in
  [package_ps4.py](../tools/package_ps4.py).
- **Kernel `#19`**: patches 7-9 (Aeolia sky2 PHY interrupt storm, xHCI debugfs
  names, early `ps4-trng` registration). See [kernel patches](../patches/kernel/README.md).
- **Setup low-battery warning**: the health HAL now answers `getCapacity()` the
  same way as `getHealthInfo()` on a console with no battery.
- **Browser video**: software AV1 decoders are disabled
  ([media_codecs.xml](../device/sony/ps4/media_codecs.xml)) and Chrome/WebView get
  a GPU memory budget ([init.ps4-browser-flags.rc](../device/sony/ps4/init.ps4-browser-flags.rc)),
  so YouTube serves VP9 that the Jaguar CPU decodes without dropping frames.
- **Ruby preinstalled apps**: [stage_ruby_apps.py](../tools/stage_ruby_apps.py)
  stages Ruby 17068098's preinstalled apps and features from a SHA-256 lock
  (`device/sony/ps4/ruby/apps/`); APKs are installed as prebuilt modules. AOSP
  builds `computercontrol` from source, so Ruby's copies are left out.
- **SELinux**: AOSP's `recovery` domain is exempt from the PS4 identity-partition
  guard in [ps4_vold.te](../device/sony/ps4/sepolicy/ps4_vold.te); the recovery
  policy grants it every block device, and the guard must not contradict it.

### Next physical checks

1. Fat (CUH-1115A, Aeolia) with the new payload: ps4-abl finds the SSD and proves
   `misc` writable, then boots slot `_a` with `verifiedbootstate=green`.
2. `adb reboot bootloader` → bootloader menu and `fastboot -s tcp:<console ip> getvar all`.
3. `adb reboot recovery` and `adb reboot fastboot` → recovery with adbd on 5555
   and fastbootd on 5554.
4. eth0 interrupt rate near zero on Aeolia; `ps4-trng` registered before
   `prng_seeder`; no xHCI debugfs collisions.

## Universal SSD flashing

End users can flash the precompiled, pre-signed `ps4-android17-cp2a-eng.raw` (or `.raw.zst`)
to any external USB 3.0 SSD (`>= 24 GB`, 512B sectors) on Linux, macOS, or Windows using
[tools/flash_ps4_ssd.py](../tools/flash_ps4_ssd.py), which detects physical drives (hiding OS
and image-host drives), prompts for custom `userdata` capacity (`2 GiB` up to full SSD), and
rewrites CRC32-verified Primary and Backup GPT tables in pure Python.

## Reproducibility & verification

Run from the repository root:

```bash
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
python3 -B -m unittest discover -s tools/tests
```

See [reproduce/README.md](../reproduce/README.md) and
[reproduce/product38/README.md](../reproduce/product38/README.md) for the full
source replay instructions and pinned patch checksums.

[Full history](HISTORY.md) · [Documentation index](README.md)
