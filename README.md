# PS4 Android Platform

**Native Android 17 Desktop (API 37, x86-64 + ARM64) for PlayStation 4.**

PS4 Android Platform turns a PlayStation 4 into a full hardware-accelerated Android 17 desktop PC powered by a mainline **Linux `7.3.0`** kernel, **Mesa RADV Vulkan 1.3 / RadeonSI OpenGL ES**, **Ruby Desktop** (multi-window shell, taskbar, Task Manager, Linux Terminal VM), **SELinux Enforcing**, **Verified Boot (`green`)**, and **A/B Over-the-Air (OTA) updates** via `ps4-abl 2.0`.

> **[Install & Flash](FLASHING-README.md)** · **[Documentation Hub](docs/README.md)** · **[Build from Source](reproduce/README.md)** · **[Engineering Handoff](docs/HANDOFF.md)** · **[Payload Source](payload/README.md)**

---

## Quick Start (Users)

1. **Flash an external USB SSD** using the step-by-step [Flashing Guide](FLASHING-README.md) and the cross-platform [Python SSD Flasher](tools/flash_ps4_ssd.py). On Windows, use the installer `flash_ps4_ssd.exe` from the [latest release](https://github.com/theJetsetlife/ps4-android-platform/releases/latest); it needs no Python.
2. **Send the matching bootloader payload (`googlebook-loader.elf`)** from Orbis OS (via nexHEN / `elfldr` on port `9021`).
3. **Stay updated over-the-air:** Once booted, install future updates right from **Settings → System → System update** — A/B slots and `update_verifier` keep your previous working slot safe automatically.
4. **If using a capture card be sure to disable HDCP & Device Link as Video Output will possible be broken or buggy for now.

> **Note:** PS4 USB ports are host-only, so `adb` and `fastboot` run over Ethernet or Wi-Fi rather than a USB cable. Be sure to only use NextHen rather than GoldenHen as NextHen has various payload calls required for this operating system to work properly. 

---

## Console Compatibility

| Model | Southbridge / Radio | Status | Notes |
| --- | --- | --- | --- |
| **PS4 Fat** (`CUH-1115A` / Aeolia) | Marvell SD8797 / SD8897 | **Physically validated** | Full desktop, HDMI audio, Wi-Fi, Bluetooth, hands-free Wi-Fi kexec (`r5.3.1`), A/B OTA, EAP key carry. Marvell `btmrvl_sdio` supports SCO-over-SDIO (`r5.5` auto-HFP planned). |
| **PS4 Slim** (`CUH-2215B` / Baikal) | MediaTek MT7668 SDIO | **Physically validated** | Full desktop (`r5.4.2` / Kernel `#44`), Gigabit Ethernet, Wi-Fi, BT A2DP stereo + USB mic VoIP, Task Manager, 12 desktop hotkeys, KVM/Linux Terminal, A/B OTA. *(See Bluetooth note below.)* |
| **PS4 Pro** (Belize / Gladius) | Marvell 88W8897 SDIO | **Physically validated, released with `r5.5`** | Desktop in 4K at 60 Hz, restarts, all recovery menus, 1 GB of DDR3 as swap. `r5.5` is not released yet. |

---

## What Works Today

| Area | Status | Highlights |
| --- | --- | --- |
| **Graphics & Display** | Physically validated | Mesa 26.1 **RADV Vulkan 1.3** (exact 3,072 MiB VRAM heap) + **RadeonSI GLES 3.2**, 1080p60 HDMI via Composer3 + DRM/KMS, headless HDMI unplug standby, 720p/1080p hardware/Codec2 screen recording. |
| **Desktop & Apps** | Physically validated | **Ruby Desktop** (launcher, taskbar, app drawer, multi-window freeform, drag-and-drop, Desktop Switcher, Task Manager with live CPU/RAM/process telemetry), x86-64 + **Digitalis/Berberis ARM64** native bridge (non-FMA3 Jaguar JIT). |
| **Boot, Kexec & OTA** | Physically validated | **`ps4-abl 2.0`** bootloader, physical A/B slots, **AVB `green` + dm-verity + SELinux Enforcing**, `update_engine` + `update_verifier` + RSA-4096 signed manifests, exclusive Linux→Linux `kexec` reboot (never resets to Orbis), EAP HDD key carry in RAM. |
| **Networking** | Physically validated | Gigabit Ethernet (`sky2` / `ps4_mts` with Kernel `#44` Baikal `RX_EMPTY` IRQ storm fix), dual-band Wi-Fi (`mwifiex` / `mt7668`). |
| **Audio, Camera & BT** | Physically validated | Clean 44.1 kHz HDMI audio, **USB webcam hotplug + USB mic**, **Bluetooth A2DP stereo headphones** (AAC/SBC) + **Discord/VoIP with USB mic** (A2DP stereo stays active even if the USB mic is unplugged mid-call), HID controllers/keyboards/mice, BLE. |
| **Linux VM & DRM** | Physically validated | `/dev/kvm` + `/dev/vhost-vsock` + Android Virtualization Framework Linux Terminal (`Meta + Ctrl + T`), ClearKey AIDL DRM (`IDrmFactory/clearkey`), 65 °C automatic fan control, power button short/long press. |

> **Bluetooth Headset Mic Note (PS4 Slim / Pro):** Live HCI probing on the Slim's built-in **MediaTek MT7668 SDIO** radio confirmed that MT7668 routes HFP/SCO voice audio exclusively to hardware PCM/I2S pins that are unwired on PS4 motherboards (0 RX/TX `HCI_SCODATA_PKT` frames over SDIO). On Slim/Pro, HFP AG is disabled by default so Bluetooth headphones stay in high-quality **A2DP stereo** alongside a USB mic/webcam. Native HFP auto-enable for **PS4 Fat (Marvell)** and USB Bluetooth dongle support (`CONFIG_BT_HCIBTUSB=y`) for Slim/Pro are queued for **`r5.5`**.

---

## Desktop Keyboard Shortcuts

| Shortcut | Action |
| --- | --- |
| `Alt + F4` | Close focused window |
| `Ctrl + Shift + Esc` / `Meta + Shift + Esc` | Open Task Manager |
| `Meta + Left` / `Meta + Right` | Snap window left / right |
| `Meta + Up` / `Meta + Down` | Maximize / minimize window |
| `Meta + Ctrl + T` | Open Linux Terminal |
| `Meta + E` / `Meta + C` / `Meta + P` / `Meta + F` | Open Gmail / Calendar / Contacts / Files |
| `Meta + Esc` | Back |

---

## Navigating This Repository

### For Users & Testers
- **[Flashing Guide](FLASHING-README.md)** — Flash an SSD, send `googlebook-loader.elf`, and capture boot logs.
- **[Boot Log Tester Guide](docs/BOOT-LOG-TESTER-GUIDE.md)** — Collect `/mnt/ps4-bootlog` reports for bug triage.
- **[Netconsole & ADB Guide](docs/NETCONSOLE-ADB.md)** — Live kernel log streaming and network ADB setup.
- **[Local OTA Testing](docs/LOCAL-OTA-TESTING.md)** — Serve and test signed OTA updates over `adb reverse`.

### For Developers & Builders
- **[Documentation Hub](docs/README.md)** — Full index of architecture, graphics, DRM, bootloader, and Ruby Desktop docs.
- **[Current Checkpoint & Handoff](docs/HANDOFF.md)** — Latest release digests, console test results, and next milestones.
- **[Rebuild from Source](reproduce/README.md)** & **[Product 38 Kit](reproduce/product38/README.md)** — Pinned sources, kernel/Android patch locks, and replay scripts.
- **[Build Guide](BUILDING.md)** — Incremental NVMe builds, output layout, and troubleshooting.
- **[Engineering Requirements](requests.md)** & **[Contributor Workflow](AGENTS.md)** — Standing rules and verification standards.

### Repository Layout

```text
device/sony/ps4/      Android 17 product definition, overlays, sepolicy, kernel prebuilt, Ruby staging
hardware/ps4/         PS4 Mesa (RADV/RadeonSI), minigbm, Composer3, and hardware HALs
patches/android17/    Ordered AOSP 17 patches (audio, BT, Ruby desktop, hotkeys, virtualization)
patches/kernel/       Ordered Linux 7.3.0 PS4 kernel patches (Aeolia/Baikal, GPU, kexec, Wi-Fi/BT)
payload/              ps4-abl 2.0 bootloader & Orbis ELF loader sources
reproduce/            Reproducible build manifests & SHA-256 locks (Product 35–38)
tools/                SSD flasher, OTA signing/verification, Ruby app staging, unit tests
docs/                 Architecture, hardware bring-up, handoff, and historical test logs
```

---

## Quick Verification (Host)

From the repository root on Linux with Git and Python 3.11+:

```sh
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
python3 -B -m unittest discover -s tools/tests
```

These checks require no console or private assets — they validate the build manifest, all patch SHA-256 locks, documentation links, and host unit tests.

## Credits

- **Windows installer (`flash_ps4_ssd.exe`):** Amara Fazackerley
- **Several PS4 kernel drivers (fan, LED, buzzer, random numbers, CPU frequency, GPU power control, Slim Ethernet) and the Bluetooth pairing capture:** Armandas Kvietkus (rmux), author of [Strawberry](https://gitlab.com/rmuxnet/linux)
- **PS4 Pro DDR3 register protocol:** Debarshi (Deb) S.
- **ARM64 translator:** [Digitalis](https://github.com/DigitalisX64) by utzcoz and contributors
- **Desktop, translator port and several fixes:** [OpenBook](https://github.com/Mhsbrian/OpenBook)
- **Bluetooth fixes:** [android_device_pc_x86_64](https://github.com/mateusseiboth/android_device_pc_x86_64) by Mateus Seiboth

## Public Repository Policy

This repository is **public**. Ruby desktop assets and hardware firmware references are permitted; **personal data** (accounts, tokens, local IPs/MACs, operator SSH/ADB keys, raw userdata dumps) and **private signing keys** (AVB/OTA/release keys) must never be committed or uploaded.
