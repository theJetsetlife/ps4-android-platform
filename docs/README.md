# Documentation

[Project overview](../README.md) · [Current checkpoint](HANDOFF.md)

## Build and verify

| Task | Start here |
| --- | --- |
| Rebuild from a clean checkout | [Replay guide](../reproduce/README.md) |
| Understand each revision | [35 base](../reproduce/product35/README.md) · [36 desktop](../reproduce/product36/README.md) · [37 launcher](../reproduce/product37/README.md) · [38 OpenBook + Linux 7.3](../reproduce/product38/README.md) |
| Resume a build | [Job ownership](../BUILDING.md#nvme-resume) · [Output mapping](../BUILDING.md#output-directory-for-every-build) · [Incremental images](../BUILDING.md#incremental-image-build) |
| Test the updater locally | [Loopback OTA test server](LOCAL-OTA-TESTING.md) |
| Capture boot diagnostics | [Netconsole and ADB together](NETCONSOLE-ADB.md) |
| Have a remote tester collect boot logs | [Tester guide: collect Android boot logs](BOOT-LOG-TESTER-GUIDE.md) |
| Flash a release image | [Flashing guide](../FLASHING-README.md) · [Python flasher](../tools/flash_ps4_ssd.py) |
| Investigate a warning | [Compiler diagnostics](BUILD-DEPRECATIONS.md) · [Android patches](../patches/android17/README.md) · [Kernel patches](../patches/kernel/README.md) |
| Check the loader and disk | [Bootloader (ps4-abl)](BOOT-INTEGRATION.md#bootloader-ps4-abl) · [Reboot (kexec)](BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux) · [Boot integration](BOOT-INTEGRATION.md) · [Private packaging](BOOT-INTEGRATION.md#packaging-a-private-test-image) · [Universal SSD flasher](../tools/flash_ps4_ssd.py) |

## Understand the platform

- [OpenBook & Linux 7.3 integration](OPENBOOK-7.3-INTEGRATION.md) tracks the fused desktop overlays, AVF Linux Terminal, USB UVC camera, and Linux 7.3 kernel.
- [Architecture](ARCHITECTURE.md) explains how the Android product, kernel and graphics drivers fit together.
- [Ruby Desktop](RUBY-DESKTOP.md) covers setup, launcher contracts and service dependencies.
- [DroidDeck on PS4](DROIDDECK-PS4.md) is the plan for system-level x86-64 Steam (not started).
- [Display integration](DISPLAY-INTEGRATION.md) covers buffer ownership, fences and HDMI recovery.
- [DRM integration](DRM-INTEGRATION.md) documents Android 17 ClearKey AIDL DRM, media/HDMI capabilities, and Widevine L3 feasibility.
- [OTA, Bootloader, Recovery, Fastboot & OEM Unlocking](OTA-AND-BOOTLOADER.md) documents the exclusive-kexec 4x4 boot matrix, OEM bootloader UI/TCP Fastboot, A/B OTA lifecycle, `IOemLock` HAL, AVB trust boundaries, and release/signing workflow.
- [Mesa and minigbm](../hardware/ps4/graphics/mesa/patches/README.md) records source pins and driver changes.
- [GPU firmware](PS4-GPU-FIRMWARE.md) tracks kernel inputs and board selection.
- [ARM64 Binder experiments](../tools/arm64_binder/README.md) separates VM results from product support.

## Maintain the project

Read the [requirements](../requests.md), [workflow](../AGENTS.md) and
[bring-up checklist](../.agents/skills/aosp-bringup/SKILL.md).
Use the [test archive](HISTORY.md) to investigate a regression and the
[BOOT28 inventory](LEGACY-TOOL-INVENTORY.md) to trace older tools.
