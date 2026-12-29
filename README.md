# PS4 Android Platform

Android 17 (`ps4_android-cp2a-eng`, API 37) runs on a PlayStation 4 Slim with
the fused OpenBook + Googlebook Ruby desktop and a mainline Linux `7.3.0` PS4
kernel. The console boots from an external SSD and displays hardware-accelerated
Android over HDMI with SELinux Enforcing and AVB/dm-verity active.[^hardware]

[Documentation](docs/README.md) · [Rebuild from source](reproduce/README.md) · [Payload source](payload/README.md) · [Continue development](docs/HANDOFF.md) · [Test history](docs/HISTORY.md)

Release image instructions: [FLASHING-README.md](FLASHING-README.md). This
major modification is delivered as a full-disk raw image flashed to an SSD;
it has no OTA installation path. This restriction applies to this modification
only; the Settings updater remains available for later compatible updates.

R5 pairs the SSD image with `googlebook-loader.elf`. Its default netconsole
destination is wired multicast. [Start the receiver](FLASHING-README.md#capture-kernel-logs)
before boot. Kernel output stays off HDMI while the splash is displayed.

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
signing tooling (`tools/release/`). On the original PS4 (`CUH-1115A`, Aeolia),
kernel `#24` boots Android 17 to the Ruby desktop with `SELinux=Enforcing`,
`dm-verity`, `verifiedbootstate=green`, `flash.locked=1`, `IBootControl`
slot `_a` success marking, `IOemLock`, `Ps4SystemUpdater`, ClearKey DRM,
exact 3,072 MiB RADV VRAM reporting, RadeonSI `-ENOMEM` `u_trace_fini` NULL
protection, Berberis non-FMA3 ARM64 JIT (zero Jaguar FMA3 interpreter traps),
and 1080p HDMI screen recording. Because a PS4 hardware reset only returns to
the PS4 system, every kernel transition goes exclusively through `ps4-abl` on
Linux and `kexec`; kernel `#22` removes hardware-reset fallback, kernel `#23`
adds Baikal southbridge kexec quiescing, and kernel `#24` (patch 14) hardens
the Linux→Linux kexec handoff (`< 0x7efe8000` low-RAM segment cap, early GPU
IH/CP/RLC/MEC/SDMA halt + `0x30005` GRBM reset before `disable_iommus()`,
preserved PCI Bus Master on root/GPU/southbridge, `sky2` D0 retention,
Aeolia/Baikal HPET shutdown, and drained ICC LED reply). Live hardware
validation of the full 4×4 kexec transition matrix on kernel `#24` and PS4
Slim (`CUH-2215B`) testing remain open. See the
[current checkpoint](docs/HANDOFF.md#current-checkpoint),
[OTA & Bootloader architecture](docs/OTA-AND-BOOTLOADER.md),
[ps4-abl](docs/BOOT-INTEGRATION.md#bootloader-ps4-abl),
[reboot](docs/BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux), and
[DRM integration](docs/DRM-INTEGRATION.md).

| Area | Physically validated on PS4 | Notes |
| --- | --- | --- |
| Boot & OTA | `ps4-abl 2.0` payload (dynamic CPUID SVM detection, A/B slot `_a` AVB, Android, recovery, bootloader mode), `IBootControl` + `update_verifier` slot `_a` marking, `IOemLock` + FRP, `update_engine` + `Ps4SystemUpdater`, `ps4-abl-kexec` shutdown AVB + `kexec_file_load` (PS4 Fat CUH-1115A) | Full 4×4 kexec transition matrix on kernel `#24`, `ps4-abl-bootloader` TCP Fastboot (`is-userspace=no`), FastbootD (`is-userspace=yes`), end-to-end A/B OTA reboot, and release tooling: built & host-tested; live `#24` kexec matrix & Slim testing open |
| Kernel | Linux `7.3.0` (`#17` on Slim, `#18`–`#24` on Aeolia) with SAMU/JailStation CCP, 7.3.4 GPU backports, `EXTCON_DISP_HDMI`, calibrated Liverpool audio DTO (`3,192,374 kHz`), HDMI line-0 VSYNC resync, `ia32_emulation=true`, KVM/vsock, `CONFIG_KEXEC_FILE=y` | `#24` (`sha256: a675a50f...`, patches 1–14) boot-validated on Aeolia (`CUH-1115A`); `#24` live kexec reboot & Slim (`CUH-2215B` Baikal) hardware tests open |
| Graphics & Display | Hardware-accelerated RADV Vulkan 1.3 (exact 3,072 MiB VRAM heap, zero-leak x86_64/ARM64 Vulkan probes) + RadeonSI GLES (`u_trace_fini` NULL fix, Liverpool GCN2 fixes); Composer3 `INTERNAL` display with headless HDMI unplug standby, zero top-line wrap, and 1080p AVC screen recording | 0 SurfaceFlinger crashes; 0 `bootanim` AVCs |
| Apps & ABI | x86-64 + Digitalis/Berberis `arm64-v8a` native bridge with non-FMA3 Jaguar JIT (0 FMA3 JIT breaks), nullable Vulkan proxy guard, and ARM32 `libbinder_ndk` trampolines | Dynamic `ro.boot.hypervisor.vm.supported` (`0` on Aeolia where SVM is fused off; `1` on Baikal/Slim) |
| Desktop | OpenBook + Ruby Home, taskbar, app drawer, `IDesktopMode` 13-20, drag-and-drop, `UserProperties` switcher, Login `knownSigner`, stay-awake timeout | Ruby preinstalled apps staged from a SHA-256 lock |
| Audio, BT, DRM & SELinux | External HDMI audio (`ROUTE_ID_HDMI` / `External Device` @ `44100 Hz` on TV & capture card), Bluetooth (`hci0` UP, A2DP/HID/GATT/BLE), ClearKey AIDL DRM (`IDrmFactory/clearkey`), SELinux `Enforcing` + AVB `Flags: 0` | `sysfs_extcon`, `ps4_bluetooth.te`, `hal_drm_clearkey.te` |

**USB:** the PS4's USB controllers are host-only, so adb and fastboot run over
the network, not a USB cable.

**Public repository & upload policy:** This repository is **public**. Ruby
desktop apps/assets and proprietary hardware/firmware blobs are permitted.
The **only** upload restrictions are:
1. **Personal data** — never commit or upload personal accounts, credentials/tokens,
   local network IPs/MACs, operator ADB/SSH keys, raw userdata dumps, or private logs.
2. **Private signing keys** — never commit or upload AVB, OTA, or platform release
   private signing keys (keep production signing keys strictly local).[^images]

## Start here

- **Taking over the project?** Read the [current checkpoint](docs/HANDOFF.md#current-checkpoint).
  It identifies the latest built images, digests, verified behavior, and next physical checks.
- **Building on another machine?** Follow the [replay guide](reproduce/README.md)
  and [Product 38 kit](reproduce/product38/README.md) for pinned sources, patch locks,
  required private files, and verification commands.
- **Working on graphics?** Start with the [display guide](docs/DISPLAY-INTEGRATION.md).
  Vulkan uses RADV and OpenGL ES uses RadeonSI. Both share minigbm buffers
  with Android's compositor, which presents through Composer3 and DRM/KMS.
- **Testing an OTA locally?** Use the [loopback OTA test guide](docs/LOCAL-OTA-TESTING.md).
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
