# Documentation Hub

[← Back to Project Overview](../README.md) · [Current Checkpoint](HANDOFF.md) · [Flashing Guide](../FLASHING-README.md)

---

## 1. Users & Testers

| Goal | Guide |
| --- | --- |
| Flash an external SSD & boot PS4 Android | [Flashing Guide](../FLASHING-README.md) · [Python SSD Flasher](../tools/flash_ps4_ssd.py) |
| Collect boot & crash logs from a PS4 | [Boot Log Tester Guide](BOOT-LOG-TESTER-GUIDE.md) |
| Stream live kernel logs & connect ADB | [Netconsole and ADB Guide](NETCONSOLE-ADB.md) |
| Test `ps4.r5.5` on the Pro, Slim and Fat | [r5.5 Hardware Test](R5.5-HARDWARE-TEST.md) |
| See why restarts fail on the PS4 Pro and how fixes are tested | [Restart Audit](RESTART-AUDIT.md) |
| Read the draft notes for `ps4.r5.5` and what must exist before release | [r5.5 Release Notes](R5.5-RELEASE-NOTES.md) |
| Test a signed OTA locally over `adb reverse` | [Loopback OTA Test Server](LOCAL-OTA-TESTING.md) |

---

## 2. Platform Architecture

| Subsystem | Guide |
| --- | --- |
| End-to-end system architecture | [Architecture](ARCHITECTURE.md) |
| OpenBook desktop, Linux 7.3, AVF & USB UVC | [OpenBook & Linux 7.3 Integration](OPENBOOK-7.3-INTEGRATION.md) |
| Ruby Desktop, launcher, Task Manager & hotkeys | [Ruby Desktop](RUBY-DESKTOP.md) |
| Bootloader (`ps4-abl 2.0`), kexec & disk layout | [Boot Integration](BOOT-INTEGRATION.md) · [OTA, Bootloader, Recovery & Fastboot](OTA-AND-BOOTLOADER.md) |
| Graphics, RADV Vulkan, RadeonSI & HDMI KMS | [Display Integration](DISPLAY-INTEGRATION.md) · [GPU Firmware](PS4-GPU-FIRMWARE.md) · [Mesa & minigbm](../hardware/ps4/graphics/mesa/patches/README.md) |
| Wi-Fi & Bluetooth radio bring-up | [Wi-Fi Bring-up](WIFI-BRINGUP.md) |
| ClearKey AIDL DRM & media capabilities | [DRM Integration](DRM-INTEGRATION.md) |
| Planned x86-64 Steam integration | [DroidDeck on PS4](DROIDDECK-PS4.md) |
| ARM64 Binder native-bridge experiments | [ARM64 Binder](../tools/arm64_binder/README.md) |

---

## 3. Building & Reproducing

| Task | Guide |
| --- | --- |
| Rebuild from a clean checkout | [Replay Guide](../reproduce/README.md) · [Product 38 Kit](../reproduce/product38/README.md) |
| Resume or run incremental NVMe builds | [Build Guide](../BUILDING.md) · [NVMe Resume](../BUILDING.md#nvme-resume) · [Incremental Images](../BUILDING.md#incremental-image-build) |
| Inspect Android & kernel patch sets | [Android 17 Patches](../patches/android17/README.md) · [Kernel Patches](../patches/kernel/README.md) |
| Historical product baselines | [Product 35](../reproduce/product35/README.md) · [Product 36](../reproduce/product36/README.md) · [Product 37](../reproduce/product37/README.md) · [Product 38](../reproduce/product38/README.md) |
| Compiler & deprecation diagnostics | [Build Deprecations](BUILD-DEPRECATIONS.md) |

---

## 4. Engineering & Archives

- **[Current Checkpoint & Handoff](HANDOFF.md)** — Latest release digests, console test matrices, and open work.
- **[Engineering Requirements](../requests.md)** & **[Contributor Workflow](../AGENTS.md)** — Standing product direction and workflow rules.
- **[Bring-up Checklist](../.agents/skills/aosp-bringup/SKILL.md)** — Hardware bring-up and verification checklist.
- **[Test Archive](HISTORY.md)** & **[BOOT28 Legacy Tool Inventory](LEGACY-TOOL-INVENTORY.md)** — Historical console bring-up records and legacy tools.
