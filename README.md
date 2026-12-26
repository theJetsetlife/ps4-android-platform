# PS4 Android Platform

Android 17 (`ps4_android-cp2a-eng`, API 37) runs on a PlayStation 4 Slim with
the fused OpenBook + Googlebook Ruby desktop and a mainline Linux `7.3.0` PS4
kernel. The console boots from an external SSD and displays hardware-accelerated
Android over HDMI with SELinux Enforcing and AVB/dm-verity active.[^hardware]

[Documentation](docs/README.md) · [Rebuild from source](reproduce/README.md) · [Continue development](docs/HANDOFF.md) · [Test history](docs/HISTORY.md)

## What works today

**Product 38 (OpenBook + Linux 7.3 + Digitalis ARM64) is boot-validated on the PS4 Slim**,
and kernel `#18` booted on the original PS4 (CUH-1115A, Aeolia) with HDMI audio.
It includes clean external HDMI audio (`AUDIO_DEVICE_OUT_HDMI` driven by
`EXTCON_DISP_HDMI` at `44100 Hz` with calibrated Liverpool `DENTIST` VCO),
MT7668 Bluetooth, Composer3 `INTERNAL` display with headless HDMI unplug standby,
32-bit native bridge binder trampolines, HDMI line-0 VSYNC resync, Ruby Desktop
fixes, stay-awake power defaults, and the universal Python SSD flasher
([tools/flash_ps4_ssd.py](tools/flash_ps4_ssd.py)).[^product38]

**New in the current build:** the console boots through **ps4-abl 2.0**, the
project's own Android bootloader, with physical A/B slots (`boot`, `init_boot`,
`recovery`, `system`, `vbmeta`), AVB verification, a Linux-hosted OEM
bootloader UI & TCP Fastboot (`is-userspace=no`), native recovery with adbd and
FastbootD (`is-userspace=yes`), `IOemLock` HAL + FRP-enforced OEM unlocking,
native A/B OTA (`com.android.hardware.boot`, `update_engine`, `update_verifier`,
`Ps4SystemUpdater` in Settings with Internet Archive `@android-ota-updates` +
Google Drive fallback mirrors), ClearKey AIDL DRM, and official AOSP release
signing tooling (`tools/release/`). On the original PS4 (December 25) Android
boots to the Ruby desktop in under 40 seconds, recovery shows its menu, and
bootloader mode answers fastboot. Because a PS4 hardware reset only returns to
the PS4 system, every kernel transition goes exclusively through `ps4-abl` on
Linux and `kexec`; kernel `#22` removes hardware-reset fallback and kernel
`#23` adds Baikal (PS4 Slim) southbridge kexec quiescing. The full 4×4 kexec
transition matrix and A/B OTA lifecycle are built and host-tested, with
physical hardware kexec/OTA validation pending on CUH-1115A and CUH-2215B. See
the [current checkpoint](docs/HANDOFF.md#current-checkpoint),
[OTA & Bootloader architecture](docs/OTA-AND-BOOTLOADER.md),
[ps4-abl](docs/BOOT-INTEGRATION.md#bootloader-ps4-abl),
[reboot](docs/BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux), and
[DRM integration](docs/DRM-INTEGRATION.md).

| Area | Physically validated on PS4 | Notes |
| --- | --- | --- |
| Boot & OTA | ps4-abl in the nexHEN ELF payload: A/B slot `_a` with AVB, Android, recovery and bootloader mode (original PS4) | `ps4-abl 2.0` Linux OEM bootloader UI, TCP Fastboot (`is-userspace=no`), FastbootD (`is-userspace=yes`), `IOemLock` HAL, A/B OTA (`update_engine`/`Ps4SystemUpdater`), and release tooling: built and host-tested |
| Kernel | Linux `7.3.0` (`#17` on Slim, `#18` on Aeolia) with SAMU/JailStation CCP, 7.3.4 GPU backports, `EXTCON_DISP_HDMI`, calibrated Liverpool audio DTO (`3,192,374 kHz`), HDMI line-0 VSYNC resync, `ia32_emulation=true`, KVM/vsock | `#20`/`#21`/`#22` booted on Aeolia; `#23` (`sha256: 79376622...`) adds Baikal southbridge MSI/bus-master kexec quiesce (built, pending Slim test) |
| Graphics & Display | Hardware-accelerated RADV Vulkan 1.3 + RadeonSI GLES with Liverpool GCN2 fixes (smooth 3D Minecraft Bedrock); Composer3 `INTERNAL` display with headless HDMI unplug standby & zero top-line wrap | 0 SurfaceFlinger crashes |
| Apps & ABI | x86-64 + Digitalis `arm64-v8a` native bridge (+ ARM32 `libbinder_ndk` trampolines & opt-in 32-bit native bridge config); default-enabled AVF Linux Terminal (`crosvm`) | Full Play Store feature set |
| Desktop | OpenBook + Ruby Home, taskbar, app drawer, `IDesktopMode` 13-20, drag-and-drop, `UserProperties` switcher, Login `knownSigner`, stay-awake timeout | Ruby preinstalled apps staged from a SHA-256 lock |
| Audio, BT & SELinux | External HDMI audio (`ROUTE_ID_HDMI` / `External Device` @ `44100 Hz` on TV & capture card), Bluetooth (`hci0` UP, A2DP/HID/GATT/BLE), SELinux `Enforcing` + AVB `Flags: 0` | `sysfs_extcon` + `ps4_bluetooth.te` |

**USB:** the PS4's USB controllers are host-only, so adb and fastboot run over
the network, not a USB cable.

**Development only.** This is an engineering build with private inputs (Ruby
17068098 signed APKs, firmware blobs, and optional operator ADB public key).
There is no qualified public download.[^images]

## Start here

- **Taking over the project?** Read the [current checkpoint](docs/HANDOFF.md#current-checkpoint).
  It identifies the latest built images, digests, verified behavior, and next physical checks.
- **Building on another machine?** Follow the [replay guide](reproduce/README.md)
  and [Product 38 kit](reproduce/product38/README.md) for pinned sources, patch locks,
  required private files, and verification commands.
- **Working on graphics?** Start with the [display guide](docs/DISPLAY-INTEGRATION.md).
  Vulkan uses RADV and OpenGL ES uses RadeonSI. Both share minigbm buffers
  with Android's compositor, which presents through Composer3 and DRM/KMS.
- **Changing the platform?** Read the [engineering requirements](requests.md)
  and [contributor workflow](AGENTS.md). Keep the checkout separate from AOSP.

## Quick check

From the repository root on Linux with Git and Python 3.11 or newer, run

```sh
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
python3 -B -m unittest discover -s tools/tests
```

These checks need no console or signed Android apps. They validate the manifest,
Product 35-38 patch locks, documentation links, and platform unit tests.

[^hardware]: See the [Slim test record](docs/HANDOFF.md) and [earlier hardware tests](docs/HISTORY.md). The hardware targets share a product definition.
[^product38]: See [Product 38](reproduce/product38/README.md) and [OpenBook & Linux 7.3 integration](docs/OPENBOOK-7.3-INTEGRATION.md).
[^images]: [Product 36 hashes](reproduce/product36/reference-images.json) identify the historical baseline. [Product 38](reproduce/product38/README.md) tracks the active unified build.
