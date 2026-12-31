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
