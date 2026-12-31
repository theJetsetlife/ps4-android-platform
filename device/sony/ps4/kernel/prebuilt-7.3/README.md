# PS4 Linux 7.3 kernel prebuilt

`bzImage`, `mwifiex.ko` and `mwifiex_sdio.ko` are PS4 Linux
`7.3.0-mainline-ps4-boot-test+`, build `#56`. The kernel was built on December
30, 2026; the two modules are unchanged since build `#45`. `wifi-kernel.json` records the kernel's name and the three
hashes. Every product build checks them with
[check_wifi_modules.py](../../../../../tools/kernel/check_wifi_modules.py).

- **`bzImage` SHA-256**: `0f206aaa5e1e7f9bb341f0aa74f31cd591bc048190d86a47c0b84bc9e9ba0776`
- **Source**: base commit `d43da64c7ce678a14384409d1625556551df93d1` plus the 33
  patches in [patches/kernel](../../../../../patches/kernel/README.md), in order.
- **Config**: `../ps4-mainline-7.3.config` plus `../ps4-r5-wifi.config`, which
  checks that the two Marvell drivers are modules. No embedded initramfs.
- **Compiler**: Android clang 20 (`r547379`), `ARCH=x86_64 LLVM=1 LLVM_IAS=1`.
- **Name**: `-mainline-` comes from `CONFIG_LOCALVERSION`. Without it Android 17's
  build rejects kernel 7.3.

Build both modules together with `bzImage`. They load only on a kernel with
exactly the same name.

## Status

Kernel `#56` adds patches 26–33 to `#44`: the restart to Orbis OS, the PS4 Pro
shader, 4K and restart fixes, high-resolution timers on every PS4, and the PS4
Pro's DDR3. On the PS4 Pro it cold-booted, the timers and the DDR3 passed their
tests, and Android ran normally. An Android-to-Android restart is proven up to
`#55`. Not tested on the PS4 Slim and Fat yet. See the
[handoff](../../../../../docs/HANDOFF.md) for test coverage.

Android's boot image supplies the ramdisk, and `BoardConfig.mk` the command line.
When the patch series changes, rebuild all three files and update
`wifi-kernel.json` and this page.

## Earlier builds

| Build | Patches | SHA-256 of `bzImage` | Recorded result |
| --- | --- | --- | --- |
| `#44` | 1-25 | `3e6ac32de24c546182c1fc35c0f272017a269723aed33bf1a5b6141d3ab9354d` | Shipped in `ps4.r5.4.3`; fixed the Slim's Ethernet interrupt storm after a restart |
| `#43` | 1-24 | `b99b33edfad7eb71b309bb697bf2c859c933fc35b64239a6803a6c25b2e8f89a` | Shipped in `ps4.r5.3.1` on Fat & Slim; Fat cable-out Wi-Fi kexec passed; Slim Baikal `mts` RX_EMPTY IRQ storm observed after kexec |
| `#42` | 1-23 | `ab05747b09d286d8ce4a2db7950ee4e36f74039d38e5013d19cdbe385e0d881e` | Fresh-flashed on original PS4: booted in 3m38s; Wi-Fi kexec passed 2/2 once `eth0` closed |
| `#41` | 1-22 | `7727cf89b8f8f6d326a292a0aeab5790e27551e6ff3dad987391e4992e1b9a28` | Built (never booted; superseded by `#42`) |
| `#39` | 1-21 | `e1c3cf50533fd874331c3636183e936a0d6a07c3b7d7d2de6a6cf10e285b2275` | R5 / r5.1 / r5.2 on original PS4: Ethernet kexec OK; Wi-Fi kexec powered off |
| `#33` | 1-16 | `6037a9ef6d0e9fa0487b141b00bccaed86c44dcf93adc2ad2ecf2dd3829fa86c` | R5 on the original PS4: Android started, networking locked up |
| `#28` | 1-15 | `35d41ccc670c2e846ccb210896f046c524bf1e9990ae215ce8ab935e3ead7593` | Booted on the original PS4 from an over-the-air update |
| `#24` | 1-14 | `a675a50f613edb83704eb66f1e3455869ecb9cd32c28bda075a1f6c1c878065b` | Booted on the original PS4 |
| `#23` | 1-13 | `79376622ceb95e85d479fb8a270122a33e5b9651ba0b4b10fc9f00612720ba85` | Booted on the original PS4 |
| `#22` | 1-12 | `8992af3932073716e8b7f3c7c5c6a9d16e5202a1c586befe5c10485306390579` | |
| `#21` | 1-11 | `9b1d1310e9aabbb622a14dcd06e3bf46498c222f48168ba151dfbe525c968552` | Booted on the original PS4 |
| `#20` | 1-10 | `1cdd2b1f4fe19d7f5e082dc90ea061658b6ddb9bda3be198e25edd470dc2253c` | Booted Android and recovery |
| `#19` | 1-9 | `937269de30b1a3e5b37f277fa3d84c13944ee620720603962a2b9330d34c823e` | Booted on the original PS4 |
| `#18` | 1-6 | `04332607c5cdf3133fa295958e5c0fea76147773d79695329fc4d3baff4a06fb` | Booted on the original PS4 with HDMI audio |
| `#17` | 1-5 | `1dc52bdef43e91bd714b8dfa3368b5b531aa04d9ef34c7a62644c3aee7ce0d62` | Validated on PS4 Slim CUH-2215B |

`#32` was never qualified: no build log or clean source snapshot was kept for
it. [The handoff](../../../../../docs/HANDOFF.md) has the details.
