# googlebook-loader-elf

The Googlebook PS4 Linux loader built as an ELF payload with the ps-payload-dev
PS4 SDK. It is not a raw BIN and has no legacy BIN entry path.

## Build

```sh
make                       # SDK defaults to ~/opt/ps-payload-sdk/ps4
make PS4_PAYLOAD_SDK=/opt/ps-payload-sdk/ps4
```

Output: `build/googlebook-loader.elf` and its `.sha256`.

The release loader enables wired netconsole by default. Use the
[receiver instructions](../../FLASHING-README.md#capture-kernel-logs).
Build with `NETCONSOLE=` to opt out or set a private unicast destination.
The make target relinks when invoked so a previous destination cannot persist.

## Send

```sh
nc -q0 PS4_IP 9021 < build/googlebook-loader.elf                 # elfldr
curl --data-binary @build/googlebook-loader.elf http://PS4_IP:9090/payload   # binldr forwards ELFs to elfldr
```

## What it does

1. Detects firmware (libc.sprx SCE header, falling back to the kernel's
   version) and southbridge, then picks the offsets and kexec blob.
2. Gives its own process root credentials and the real root directory, so it
   does not depend on the loader process being jailbroken already.
3. Selects an Android slot on the external SSD with ps4-abl, verifies the AVB
   boot set and assembles its command line. The loader uses the console's wired
   IPv4 address for netconsole. The kernel handles the splash and silent HDMI.
4. Runs the ring-0 stage through the HEN's `kexec` syscall (11).
5. Starts the reboot thread and calls `kexec_load` (syscall 153).

Each step posts a notification starting with `Googlebook:` and writes the same
line to the kernel log, so a stop shows which step it was.

## Shared sources

`src/fw_offsets.h`, `src/fw_detect.[ch]`, `src/sb_detect.h`,
`src/aio_types.h` and `kexec/<fw>/kexec.bin` are copied unchanged from
`googlebook-loader-v4` (kexec blobs built 2026-12-13, same build as
`googlebook-loader-kdest.bin`).
