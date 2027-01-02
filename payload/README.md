# PS4 Android Bootloader Payload Source (`googlebook-loader-elf` + `ps4-abl` + `ps4-kexec-common`)

Complete source tree for the Orbis/nexHEN ELF payload that boots PS4 Android 17
from an external SSD through `ps4-abl 2.0` (AVB verification, A/B slot selection,
bootconfig generation, dynamic CPUID `SVM` detection, recovery/bootloader modes,
and Orbis→Linux `kexec`).

## Layout

- [`googlebook-loader-elf/`](googlebook-loader-elf/README.md): Orbis ELF payload
  harness built with `ps-payload-dev` (`orbis-clang`), embedding `ps4-abl`,
  unmodified AOSP `libavb`, firmware/southbridge detection (`5.05`–`14.05`), and
  the ring-0 `kexec.bin` blobs.
- [`ps4-abl/`](ps4-abl/DESIGN.md): `ps4-abl 2.0` core Android bootloader
  (`src/`), Orbis platform backend (`platform/orbis/`), Linux kexec & OEM
  bootloader backends (`platform/linux/`), pinned AOSP `libavb`
  (`third_party/avb/`), public AVB test key (`keys/aosp-testkey_rsa4096.avbpubkey`),
  and host conformance/end-to-end test suite (`tests/`).
- `ps4-kexec-common/`: Ring-0 Orbis→Linux `kexec` trampoline and hardware
  quiescing source (`linux_boot.c`, `linux_thunk.S`, ACPI/MTRR/VRAM setup).
- `magic.h`: the Orbis kernel addresses for each firmware, used by the `kexec`
  source. Firmware 6.00-6.51 comes from
  [ArabPixel/ps4-linux-loader](https://github.com/ArabPixel/ps4-linux-loader).

## DualShock 4 pairings

**The loader here does not capture pairings.** That step is not published, so the
kernel and Android parts find nothing to import and do nothing. The rest of this
section describes the design.

**Release order** — Ship the kernel with `ps4-bt-bonds` first. Older kernels
can leave sensitive pairing data in the recovery ramdisk. Keep the previous
loader until every bootable slot, including rollback, has a compatible kernel.
From the repository root, check the release files before a manual rollout.

```sh
python3 tools/release/check_loader_compat.py googlebook-loader.elf boot_a.img boot_b.img
```

Supply only the boot images for bootable slots. Recovery uses the corresponding
`boot.img` kernel. The OTA builder checks `IMAGES/boot.img` in the target and
every supplied `--prev-target-files` archive, including in manifest-only mode.
It cannot determine which other slots a full OTA recipient has. Omit
`--loader-elf` for a mixed or unknown fleet.

The host check looks for the file name in the current ELF format and both
driver strings in the embedded zstd-compressed kernel. It requires `zstd`.
This is a build compatibility check. Validate recovery cleanup on hardware
before release without reading or logging pairing data.

The capture code (by Armandas Kvietkus, in
[ArabPixel/ps4-linux-loader](https://github.com/ArabPixel/ps4-linux-loader))
reads the controller pairings from the Orbis registry, so a controller that
works in the PS4 system software also works in Android without pairing it again.

1. The loader adds `/bt_bonds.bin` in front of Android's initramfs. Bootconfig
   must stay at the very end of the initramfs, so it cannot go behind it.
2. The kernel deletes the file and offers its contents to root once in
   `/sys/firmware/ps4-bluetooth/bonds`.
3. `device/sony/ps4/bt-bonds` adds new pairings to Android's pairing file
   before Bluetooth starts. The record layout comes from `bond_sync.c` in
   [loreps/initramfsps4-loreps-v.](https://github.com/loreps/initramfsps4-loreps-v.)

A pairing is imported once. If the controller is paired again in Android, or
removed there, Android keeps that until the controller is paired again in the
PS4 system software. Firmware 6.00-6.51, 6.70, 6.71, 14.04 and 14.05 have no
registry address yet and start without this. Not tested on a console yet.

## Rebuilding the `kexec.bin` blobs

```sh
payload/ps4-kexec-common/build-all.sh          # rebuild all blobs
payload/ps4-kexec-common/build-all.sh --check  # compare with the stored ones
```

The stored blobs were built with GCC 16.2.1 and rebuild byte for byte.

## Building `googlebook-loader.elf`

```sh
make -C payload/googlebook-loader-elf PS4_PAYLOAD_SDK=~/opt/ps-payload-sdk/ps4
```

The default release build sends kernel logs over wired IPv4 multicast to
`239.255.66.66` on UDP 6666. Start [the receiver](../FLASHING-README.md#capture-kernel-logs)
before boot. Set `NETCONSOLE=` to opt out. For a private unicast build, replace
both placeholders with the wired receiver's addresses and keep that ELF private.

```sh
make -C payload/googlebook-loader-elf \
    PS4_PAYLOAD_SDK=~/opt/ps-payload-sdk/ps4 \
    NETCONSOLE=6666@<HOST_IP>/<HOST_MAC>
```

The built ELF is written to `payload/googlebook-loader-elf/build/googlebook-loader.elf`
(along with `.sha256`) and can be sent via nexHEN `elfldr` (TCP 9021) or placed
in `/data/nexHEN/payloads/`.
