# PS4 Android Platform

Android 17 (`ps4_android-cp2a-eng`, API 37) runs on a PlayStation 4 Slim with
the fused OpenBook + Googlebook Ruby desktop and a mainline Linux `7.3.0` PS4
kernel. The console boots from an external SSD and displays hardware-accelerated
Android over HDMI with SELinux Enforcing and AVB/dm-verity active.[^hardware]

[Documentation](docs/README.md) · [Rebuild from source](reproduce/README.md) · [Continue development](docs/HANDOFF.md) · [Test history](docs/HISTORY.md)

## What works today

**Product 38 (OpenBook + Linux 7.3 + Digitalis ARM64) is boot-validated on the PS4 Slim.**
The latest build (`bzImage #17` + pre-signed `ps4-android17-cp2a-eng.raw`) includes
clean external HDMI audio (`AUDIO_DEVICE_OUT_HDMI` driven by `EXTCON_DISP_HDMI` at
`44100 Hz` with calibrated Liverpool `DENTIST` VCO), MT7668 Bluetooth bring-up,
Composer3 `INTERNAL` display with headless HDMI unplug standby, 32-bit native bridge
binder trampolines, HDMI line-0 VSYNC resync, Ruby Desktop drag-and-drop/`ClipData`/user
switcher fixes, stay-awake power defaults, and the universal Python SSD flasher
([tools/flash_ps4_ssd.py](tools/flash_ps4_ssd.py)).[^product38]

| Area | Physically validated on PS4 Slim | Notes |
| --- | --- | --- |
| Kernel | Linux `7.3.0` (`#17`) with SAMU/JailStation CCP, 7.3.4 GPU backports, `EXTCON_DISP_HDMI`, calibrated Liverpool audio DTO (`3,192,374 kHz`), HDMI line-0 VSYNC resync, `ia32_emulation=true`, KVM/vsock | `sha256: 1dc52bde...` |
| Graphics & Display | Hardware-accelerated RADV Vulkan 1.3 + RadeonSI GLES with Liverpool GCN2 fixes (smooth 3D Minecraft Bedrock); Composer3 `INTERNAL` display with headless HDMI unplug standby & zero top-line wrap | 0 SurfaceFlinger crashes |
| Apps & ABI | x86-64 + Digitalis `arm64-v8a` native bridge (+ ARM32 `libbinder_ndk` trampolines & opt-in 32-bit native bridge config); default-enabled AVF Linux Terminal (`crosvm`) | Full Play Store feature set |
| Desktop | OpenBook + Ruby Home, taskbar, app drawer, `IDesktopMode` 13-20, drag-and-drop (`DragEvent.getInputSource`/`getMetaState`, `ClipData.containsContentUri`), `UserProperties` switcher, Login `knownSigner`, stay-awake timeout | Zero Launcher / Login crashes |
| Audio, BT & SELinux | Crystal-clear external HDMI audio (`ROUTE_ID_HDMI` / `External Device` @ `44100 Hz` on TV & capture card), Bluetooth (`hci0` UP, `0` `SNIFF_SUBRATING` crashes, A2DP/HID/GATT/BLE), SELinux `Enforcing` + AVB `Flags: 0` | `sysfs_extcon` + `ps4_bluetooth.te` |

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
