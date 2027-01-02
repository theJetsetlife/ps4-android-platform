# Engineering handoff

> **Hard rule for whoever continues:** every investigation starts with the AOSP
> MCP server (`aosp-rag`) and the Android CLI (`android`), before any local
> search, device shell or log. Record here what both answered.
> [The steps are in AGENTS.md](../AGENTS.md#hard-rule-start-with-the-aosp-mcp-server-and-the-android-cli).

## Current checkpoint

**January 2, 2027 · `ps4.r5.5` candidate built · release kernel `#94` · not released**

This block is the current state. Older entries below are history.

#### Start here

- **Branch:** `ps4-r5.5`. `main` does not have r5.5 yet; merge it at the release.
- **Candidate:** `ps4.r5.5.20270102`, a `user` build of the Stable channel with
  kernel `#94`, signed with the Stable keys. `verify_product.py` passed at 8:00 AM. The
  full image was written to an erased SSD and read back without a difference. **It has
  not been started on a console yet.** SHA-256:
  - image (`.raw`): `aa0672d111e155abc812d82a5415a924c20d2a45b412d86a5b0eede9855ef644`
  - full update: `d8a5f10dd231e803be6b090eac10958261b45747d70163a84fac7b8d1e65671a`. It asks recovery to erase the data. Not uploaded.
  - loader: `126ea10eabbb04f846c5bda40a6fe34538c224db7bf94da299b1c18ff825eee9`
- **Release gate:** nothing is published without a direct yes from the project
  owner. The exact image must first pass a first start on a PS4, and the same
  build needs a live update. See the [release notes draft](R5.5-RELEASE-NOTES.md).
- **The owner wants the key change without a data wipe** before r5.5 goes public.
  The candidate does not have it. This is the next work item:
  [plan and state](OTA-AND-BOOTLOADER.md#planned-change-the-keys-without-a-wipe).

#### Next steps, in this order

1. Start the candidate once on a PS4 with the new loader. Older loaders do not
   know the Stable key. Allow 15 minutes: the first start takes about 7.
2. On that start, check what never ran on a console: Task Manager with SELinux
   enforcing, Esc in rescue mode, Reboot to Orbis in the power menu, the loader's
   yellow and red warnings, and `#94` itself.
3. Key handover without a wipe, then build again.
4. 4K on the Slim with the test kernel below, on a TV. A capture card may stop at 4K30.
5. HDMI replug on the Slim and the Pro, and a move between two screens.
6. 30 restarts in a row on the Pro and the Fat.
7. The rest of the [hardware test](R5.5-HARDWARE-TEST.md), then the release.

#### Known problems of the candidate

- **Public module keys:** Android's own modules (APEX files such as ADB, Wi-Fi and
  media) are still signed with the public keys from AOSP. `sign_target_files_apks`
  can replace them (`--extra_apks`, `--extra_apex_payload_key`). Do it together
  with the key handover.
- **Stale build name (fixed):** the first signed image was refused, because
  `misc_info.txt` still named the previous build. Android does not rebuild that file
  when only the build number changes, and the signing tool copies the names from it.
  `build_release.sh` now removes it first and checks it afterwards.
- **File name:** the image is now called `ps4-android17-cp2a-user.raw.zst`, but
  `flash_ps4_ssd.py --download` and the release notes still expect `-eng`.
- **Play certification steps** in the release notes use `adb root`, which a `user`
  build refuses. Another way to read the ID is needed.
- **Three open questions to the owner:** a power button in quick settings, Sleep and
  Lock in the power menu, and no Bug report there in Stable.

#### Results

- **Restarts:** the power-off is fixed on the Pro and the Fat by leaving bus
  mastering on. Results for all consoles are in the
  [restart audit](RESTART-AUDIT.md#results-on-all-three-consoles-january-1-and-2-2027).
- **Menus:** recovery, fastbootd, rescue and the bootloader were seen on the
  Pro, Slim and Fat.
- **HDMI after a replug:** two kernel faults, both fixed. The Fat never asked
  the power controller for cable messages (`ps4-aeolia-hdmi-events`). And after
  a replug the same mode only swapped the framebuffer, so the HDMI chip was
  never set up again (`ps4-hdmi-replug-modeset`). On the Fat with `#93` the
  picture came back by itself, 0.25 s after the plug. In recovery and the other
  menus a replug still leaves the screen black.
- **Task Manager:** the process list was empty because two Googlebook services
  were missing. `ps4-procfs-reader` provides both. Tried by hand on the Fat with
  SELinux permissive: three cold starts, all apps listed, no error. It is built
  into the candidate.
- **GPU load and clock:** `#94` adds both readings. The same change worked on the
  Fat as test kernel `#95`.
- **Keys:** Stable, Beta and Dev each have their own Verified Boot key. The private
  keys are not in this repository.
- **Kernel source:** `#94`, tree `7745cc98d914af5d01f9a631cb201cc3b9c59af3`, 44 patches
  ([series](../reproduce/product38/kernel-series.txt)), built with
  [kernel.sh](../reproduce/product38/kernel.sh) without warnings. Test kernels
  `#89`, `#91`, `#93` and `#95` added the last four changes one by one.
- **Source check:** `check_android.py --compare` matched the Android tree before
  the build.
- **Known:** the Slim's Wi-Fi uses a generic MAC address.

#### Written, but not in the candidate

| Item | State | What is missing |
| --- | --- | --- |
| [4K on the Slim](../patches/kernel/android-mainline-7.3.0-ps4-slim-4k.patch) | Compiled as test kernel `#98` | Never started. The log line `Slim 4K: link up to` shows what the link can do; 4K60 needs 540000 kHz x 4 |
| [OpenGL program binaries](../patches/android17/mesa3d-program-binary-units.patch) | Own [test program](../tools/graphics/program_binary_units.c) passes on the Fat with it and fails without it | No game tried. It may be the cause of the missing ground in Genshin Impact; that is not proven |
| HiZ in Vulkan | One line in `radv_physical_device.c`: drop `CHIP_LIVERPOOL` from the `use_hiz` exception. 32 [test scenes](../tools/graphics/vulkan_hiz.c) identical on the Fat, hidden layers 34.6 to 3.8 ms | Real games, the Slim, and a separate test on the Pro |
| Multi-generational LRU, transparent huge pages | Test kernel `#97` ran on the Fat; 3DMark result unchanged | About 1.1 GB went to zram with 2.5 GB free. Find out why first |
| [KeyMint key handover](../patches/android17/keymint-key-handover-draft.patch) | Draft, not compiled | Everything; see the plan |

- **Online games:** never read the memory of an online game, attach probes to it or
  copy its graphics buffers. Genshin Impact's protection reacted to that on January
  2, 2027. Use own test programs, screenshots and our driver's log.
- **Tools:** AOSP MCP server: package signature checks and how KeyMint binds keys
  to the boot key; nothing on Mesa, HiZ or the HDMI chip. Android CLI: only general
  pages on app signing.

### Planned for r5.6

- **Video decoding on the graphics chip (not started).** All video is decoded on
  the processor today. The PS4's separate video decoder (UVD) can take over some
  of it.
  - *Known:* on the Pro the kernel log shows UVD 5.0 (firmware 1.152) and VCE
    starting, but nothing in Android uses them. The Fat's log on January 2, 2027
    showed no UVD line, so the Fat and the Slim need their own check.
  - *Expected:* H.264 should work. HEVC is unclear. VP9 and AV1 are not
    supported by this generation, so 4K YouTube stays on the processor.
  - *Step 1:* build Mesa's VA-API driver, which our Mesa build lacks, and run
    `vainfo` on the Pro. Stop here if it does not offer H.264.
  - *Step 2:* decode one H.264 file on the Pro and compare the picture and the
    processor load with the software decoder.
  - *Step 3:* add a Codec2 service.
    [mateusseiboth/android_device_pc_x86_64](https://github.com/mateusseiboth/android_device_pc_x86_64)
    (Apache-2.0, Android 17) has one in `codec2/`, through its forks of
    cros-codecs, cros-libva and Mesa, tested on newer Radeons. Keep its
    copyright headers and credit it. VP9 and AV1 keep the software decoder.
  - *Step 4:* repeat on the Fat and the Slim.
  - AOSP MCP server: only the software and emulator decoders. Android CLI: only
    general codec pages.
- **Hardware pointer (measured, not written).** On the Fat's desktop (January 2,
  2027, `#93`) the processor was 0.6% busy at rest and 12.4% with a simulated
  125 Hz mouse. Every move composes the whole screen again.
  - Per thread, in percent of one core: SurfaceFlinger about 22, the composer 6,
    kernel buffer workers about 11. A hardware pointer can save most of these 40.
    Input handling in `system_server`, the launcher and SystemUI stays.
  - *Composer:* accept one `CURSOR` layer, copy it into a 64x64 ARGB buffer and
    use the legacy cursor calls. `dce_v8_0` has them, with a limit of 64x64 on
    Liverpool and Gladius. Anything larger, rotated or scaled stays `CLIENT`.
  - *SurfaceFlinger:* needed as well. In Android 17 a move is a `Geometry`
    change, which is in `kMustComposite`, and `setCursorPosition` only queues a
    command until the next composition.
  - *Test:* pointer shape and edges, hide and show, screenshots, HDMI replug,
    sleep, 1080p and 4K.
  - AOSP MCP server: `updateCursorAsync` and `writeCursorPositionToHWC`.
    Android CLI: not used, the console was measured directly.
- **Other Linux systems.** `ps4-abl` starts Android images only. Support for a normal
  Linux boot entry would open A/B systems such as Vanilla OS. An idea, not started.
- **Wi-Fi in recovery, fastbootd and the bootloader menu.** They need a network
  cable today.

### Before January 2, 2027

**December 30, 2026 · R5.4.3 (`ps4.r5.4.3.20261230`) · Product 38 · Android 17 · kernel #44**

`ps4.r5.4.3.20261230` (built, `verify_product.py` passed, signed OTA ZIP verified, currently staged for Slim live validation) builds on the physically validated **`ps4.r5.4.2.20261229`** + **Kernel `#44`** baseline on PS4 Slim (Baikal):

- **Kernel `#44` (`android-mainline-7.3.0-ps4-mts-baikal-kexec-rx-storm.patch`):**
  - Fixes the Baikal `mts` Gigabit Ethernet `RX_EMPTY` 145k/s IRQ storm and adds kexec/shutdown quiesce; physically validated on Slim (`eth0` 1000 Mbps full duplex, 0 errors/drops).
- **Task Manager & Ruby Desktop (`ps4.r5.4.2` — physically validated on Slim):**
  - Added missing companion priv-app `com.android.desktop.serviceability` (`system_ext/priv-app`, re-signed with platform key in `tools/stage_ruby_apps.py`) alongside `vendor.google.desktop.serviceability`, plus `levelFrom=user` (`seapp_contexts`) and `proc_asound` (`serviceability.te`). Launches via `Ctrl+Shift+Esc` / `Meta+Shift+Esc` with 0 crashes and live CPU/RAM/process telemetry.
  - Enabled Desktop Switcher, taskbar customization/clicks, overview drag-and-drop, Cue Bar, Quick Insert, and Note-taking aconfig flags.
- **12 Fixed Desktop/PC Keyboard Shortcuts (`ps4-desktop-keyboard-shortcuts.patch` — physically validated on Slim):**
  - `Alt+F4` (close focused window), `Ctrl+Shift+Esc` / `Meta+Shift+Esc` (Task Manager), `Meta+Left/Right/Up/Down` (Snap Left / Snap Right / Maximize / Minimize; `Meta+Esc` stays Back), `Meta+Ctrl+T` (Linux Terminal), and direct `Meta+E/C/P/F` (Gmail / Calendar / Contacts / Files without duplicate AOSP picker).
- **Bluetooth Audio & VoIP Hardening (`ps4.r5.4.2` → `ps4.r5.4.3`):**
  - `audio-aidl-bt-amsco-hfp-fix.patch`: leaves `Bluetooth::mScoConfig.isEnabled` unset (`std::nullopt`) under AMSCO, adds a `DevicePortProxy::standby()` no-op for active streams, and lowers `kMaxWaitingTimeMs` to `1500 ms` with a `STANDBY` fallback — eliminated `audioserver` 5 s `TimeCheck` watchdog crashes (0 tombstones on Slim).
  - `audiopolicy-voip-a2dp-independent-mic.patch`: keeps BT A2DP stereo output active in VoIP (`AUDIO_MODE_IN_COMMUNICATION`) both with a USB mic attached and when `txDevice == nullptr` (USB mic unplugged mid-call) so Discord audio and headphone volume never drop to TV HDMI or silence.
  - **MT7668 SDIO SCO Hardware Proof (measured live via `HCI_CHANNEL_USER` on Slim `hci0`):** MT7668 rejects all `0x043d` variants (`0x20`), connects legacy `0x0428` eSCO (CVSD `0x0060` & mSBC `0x0063`, default and four `0xfc72` payloads), yet returns `rx_sco=0` and `tx_completed(EVT 0x13)=0` across 24 transmitted `HCI_SCODATA_PKT` frames. MT7668 SDIO routes SCO to unwired motherboard PCM/I2S pins; `ps4.r5.4.3` sets `bluetooth.profile.hfp.ag.enabled=false` by default to prevent dead SCO takeover on Slim/Pro.
- **Power button short/long press & USB webcam hotplug + Power HAL FMQ SELinux fix:** Physically validated on Slim.

#### Release artifact hashes (`ps4.r5.4.3.20261230` — built & verified, pending live Slim sign-off)

- Full OTA `.zip` (`2,864,093,320` bytes): `a4f93fbfe9c0eb983cba29d9cdd99cf7ed16016290935d514602f73c86ec236c`
- Release `googlebook-loader.elf` (`634,728` bytes): `36fb1c33f4e506c86af8bd0c61d930f519aa15d104f6df536999613703208441`
- Kernel `#44` `bzImage`: `3e6ac32de24c546182c1fc35c0f272017a269723aed33bf1a5b6141d3ab9354d`

#### `ps4.r5.5` preparation (branch `ps4-r5.5`)

- **Merged from the dev channel (`ps4.r5.4.4-dev.20261230`):** the Reboot to Orbis OS app, the `1orbis` request in `ps4-abl-kexec`, and the kernel's `orbis` restart. Physically validated on the Slim and the PS4 Pro.
- **PS4 Pro (Belize, Gladius):** the shader power-up is boot-tested from kernel `#47` on. Without it, a cold boot from the Orbis home screen hangs every shader.
- **PS4 Pro 4K picture (fixed in `#53`, measured at 4K30):** the picture settled 384 px too far left, with a strip repeated at the right edge. The DP encoder measured the Mvid/Nvid ratio over `0x8000` link symbols, and the result varied by about 60 ppm. Over `0x80000` symbols it varies by 2 ppm. On one kernel, switching the setting back brought the fault back within 12 seconds, and restoring it cured it. `#53` held a correct picture for 13 minutes on a capture card, and a TV shows it correctly too.
- **PS4 Pro 4K at 60 Hz (physically validated on a TV, January 1, 2027):** the kernel set 3840x2160 at 60 Hz with a 594 MHz pixel clock (VIC 97), Android reported 3840x2160 at 60.00 Hz, and the picture was correct. This is the display mode, not a promise that every app draws 60 frames per second: a 4K60 YouTube video in the browser dropped 253 of 5052 frames (5%), because the processor decodes it. Open: a move between screens with different refresh rates on the r5.5 build. On the older dev build Android stayed at 30 Hz after such a move until the composer was restarted.
- **PS4 Pro restart audit (January 1, 2027):** the [restart audit](RESTART-AUDIT.md) replaces the older theories below. Test kernels `#76` to `#80` are clean `#58` plus one change each. `#76` puts the GPU reset back to the last step and failed its first restart. `#79` leaves bus mastering on for every device instead of using the Fat's list: six restarts out of six worked. Ten in a row, the Fat and the Slim are open, so it is [outside the default series](../patches/kernel/README.md#outside-the-default-series). `#45` cannot serve as a comparison: it has no shader power-up.
- **PS4 Pro restart (display wait in `#54`, power-off still open)** — Two of the first three recorded Android-to-Android restarts ended with the console powered off. Restoring the text console sets the display mode again, and that was still running when the devices were shut down. Kernel `#54` waits for it. Four normal restarts in a row brought Android back in about 40 seconds each; the kernel log shows it waited about 0.3 seconds. A restart from `#53` with the display already idle worked as well. Netconsole loses the last lines before the jump, so it cannot show exactly where the power-offs happened.
- **System update:** the endpoint button is removed (implemented, not built).
- **Bootloader unlock and data wipe:** after an unlock, `fastboot boot`, a rewritten `misc`, a new reboot request or "Start" in the payload's bootloader could start Android with the old data. The shared boot code now refuses all of them until recovery has erased the data. Host tests pass; an unlock with a wipe on a console is still open.
- **Reboot to Orbis on the desktop:** the app adds its icon once for every user, new or updated, through the launcher's provider. An icon that the user removes stays removed. Placement is host-tested; the first start on a console is still open.
- **Reproduction:** `apply.sh` and `kernel-series.txt` now include the r5.4 patches they missed.
- **High-resolution timers (`#56`):** Linux trusted the TSC only on Baikal. On the PS4 Pro every sleep was rounded to 4 ms steps; now a 1 ms sleep takes 1.07 ms and a 16.67 ms sleep 16.78 ms. The same code applies to the Fat, where it is not tested. The effect on games is not measured.
- **PS4 Pro Boost Mode:** the CPU runs at 2.09 GHz with it on or off, and the same hashing test takes the same time within 2 %. The graphics clock is not measured. Android starts normally with it on.
- **PS4 Pro restart hang (`#58`):** on 2026-12-30 at 11:02 PM a normal restart from `#56` stopped inside `ps4_kexec_quiesce_gpu()`. Netconsole shows CPU 0 taking one interrupt after the other between the writes that switch off the graphics chip's interrupt ring and its interrupts. `/data` was already unmounted. `android-mainline-7.3.0-ps4-kexec-gpu-interrupts.patch` switches the interrupts off first and keeps local interrupts off meanwhile. All three consoles run this code, and `#57` still has the fault. `#58` was installed and started from Orbis at 11:37 PM; restarts from it are not reliable yet, see below. While the running kernel has this fault, use Reboot to Orbis instead of a normal restart. That the graphics chip sent the interrupts is likely, not proven. `#58` also has `CONFIG_BT_HCIBTUSB` with the RTL8761B, BU and CU firmware for USB Bluetooth adapters.
- **PS4 Pro restart power-off (`#58`, open, blocks r5.5):** the first idle restart from `#58` worked (43 s, 11:39 PM). The second, at 11:41 PM, ended with the console powered off: the splash disappeared, the light was blue, then it went out.
  - Netconsole shows the old kernel's shutdown exactly as in the good restart, up to its last line (`mwifiex ... PREP_CMD`). Nothing from the new kernel arrived. `/data` had been unmounted.
  - A good new kernel sends its first network packet about 8.5 s after the old kernel's last one (packet capture). Its netconsole starts at 4.1 s of its own clock, but logs only once the link is up, at about 7.0 s. The new kernel's splash comes later still, at 8.9 to 9.7 s.
  - The light went blue and then out. Both kernels can change the LED. Its color alone cannot tell which kernel was running or how far it got.
  - A missing network packet or `GBLOG` folder cannot prove a failed jump. Netconsole needs a working link and `ps4-bootlog` starts only at `post-fs`.
  - The GPU reset sequence remains a hypothesis for the power-off. The `#56` watchdog trace shows a GPU hang on that build only.
  - AOSP MCP server: init's `reboot.cpp` only, nothing on kexec. Android CLI: `docs search` has nothing on it. Until this is fixed, restart the Pro through Orbis.
- **Build state, December 31** — The focused Android build passed and the full build resumed on `ps4-r5.5` at `91f0c44` with kernel `#56`. That build predates the feature branch fixes below. Check the running job before starting another build.
- **`/data` was not closed properly at restarts:** AOSP gives `eng` builds no time to shut down (`SHUTDOWN_ZERO_TIMEOUT`), and ours is one. Apps were killed at once and `/data` got one try. On the Pro that try mostly failed, because the last thread of `system_server` was still restoring the text console's picture (`drm_release`). Android then writes everything out and locks the file system, so the journal is replayed at the next start; no damage was seen. `init-eng-clean-shutdown.patch` gives the normal 6 s (written, not built). Expect restarts to take a few seconds longer.
- **Clean-room rebuild:** `reproduce/product38/check_android.py` recreates all 32 patched Android projects from public commits and this repository and verifies their locked trees. Run with `--compare` after integrating the feature patches. It found what existed only on the build PC: the whole ARM64 translator, a Camera2 fix and a different Jaguar feature list. The wrapper also left out the Ruby apps without an error, expected kernel `#56` and called `verify_product.py` wrongly. All fixed. A complete build on a clean host has not been run.
- **PS4 Pro DDR3 (`#56`):** the southbridge's memory is a second swap device behind zram (`init.ps4-ddr3.rc`). The upper 768 MB passed a full data check and three 500 MB swap rounds without errors. `#57` extends the driver to the full 1 GB. On 2026-12-30 at 11:20 PM it started on the Pro and all 1024 MiB passed: 0 wrong words in the full check and in three 500 MB swap rounds, 863 MB/s written, 968 MB/s read. The first 256 MB are not reserved for the southbridge's processor, as this file said before: Sony's 14.05 kernel clears `0xc0000000`-`0xcbbfffff` (188 MB) at boot and uses it as a disc cache, and the other 68 MB were still in their power-on state after four hours of Android. A pattern written to all 256 MB through function 6, BAR 2 read back without errors. Give zram the higher `swapprio`: the kernel uses areas of equal priority in turns. Android's own setup at boot is built, not tested.
- **PS4 Pro restart, still open after `#61`:** `#54` failed its first idle restart on 2026-12-31 too, so the fault is older than `#56`. `#59` and `#60` were attempts that made it worse and are withdrawn. `#61` also stops the video encoder and decoder before the GPU is halted; its first restart (4:26 AM) failed the same way: a normal shutdown up to `PREP_CMD`, then nothing from the new kernel. `#62` is a test kernel, not for release. Its light is orange while SATA and USB start (2.0 to 4.0 s), blue at 4.1 s, then changes every half second (orange, white, blue) until about 10 s, so a video of the light shows when the new kernel stops.
- **Freeze 45 s after a start on the Pro (`#54`, fix written, not tested):** on 2026-12-31 the Wi-Fi chip did not answer its first command (`0xa9`). `mwifiex` removed the adapter and then tried to reset the card, and init sets `panic_on_oops=1`, so the console stopped. One of 14 recorded starts. `android-mainline-7.3.0-mwifiex-failed-init.patch` prevents the crash. The module is part of the Android image, so a new boot image alone does not contain the fix. Open: why the chip did not answer, and bringing Wi-Fi back without a restart. AOSP MCP server and Android CLI: nothing on this driver.
- **Loader memory fix:** the loader now loads Linux in blocks of at most 4 MB and shuts the PS4 system down only after that worked. Three starts out of three on a Pro with firmware 13.52; see the [audit](RESTART-AUDIT.md#starts-from-the-ps4-system).
- **DualShock 4 carried over from Orbis (written, not tested on a console):** the capture step is not part of this repository's loader, so this has no effect yet. As designed, the loader reads the pairings from the Orbis registry, kernel patch `android-mainline-7.3.0-ps4-bt-bonds.patch` offers them once, and `device/sony/ps4/bt-bonds` adds them to `bt_config.conf` before Bluetooth starts. See [the loader notes](../payload/README.md#dualshock-4-pairings).
  - Checked on the PC: 38 of 39 registry addresses against the retail kernels, the capture code on a retail 11.50 image, 10 tests of the import, and the SELinux rules in the full policy with all neverallow checks.
  - Open: whether Android uses the same Bluetooth address as Orbis on each console (the controller only answers that one), and the HID attributes, which are written from the DualShock 4's known values.
  - AOSP MCP server: `btif_storage_load_bonded_hid_device` needs `HidAttrMask` and the report descriptor, and link keys are stored reversed. Android CLI: `docs search` has nothing on it.
- **Play Store certification** — The [r5.5 notes](R5.5-RELEASE-NOTES.md) already include registration instructions. Hardware step 9.2 remains open.
- **December 31 review on `ps4-r5.5-features` (base `540c047`)**
  - Camera admission now requires streaming and a usable MJPEG or YUYV size before claiming a node. An infrared-only node leaves the slot free. Failed HDMI writes wait only for the playback time left after retries.
  - All three changed C++ files compiled with the Android 17 x86-64 vendor flags. A host harness using simulated V4L2, ALSA and time passed 16/16 checks, up from 8/16. All 32 Android projects reproduced from the pinned revisions. Physical checks 3.4 and 4.6 remain open.
  - [Loader compatibility](../payload/README.md#dualshock-4-pairings) is checked against the signed target and each supplied previous build before OTA creation. Nine release tests passed. Only `#62` of `#58`, `#62`, `#64` and `#65` contained both driver markers. It is diagnostic only. Keep the previous release loader until every bootable slot is compatible.
  - AOSP MCP located `ExternalCameraProvider::deviceAdded`, `StreamAlsaMonoPipe::outputIoThread` and init's `sys.powerctl` handler contract. Android CLI docs covered generic camera, TV audio and Direct Boot topics. Neither covered PS4 loader compatibility or the final kexec handoff.
- **Pro restart diagnostics, still blocking r5.5** — The `#50` traces and LED observations cannot identify a failed handoff. The `#63` change to skip console restore remains unproven. On `#64`, two restarts reached Android with new boot IDs in 49 and 50 seconds. Ethernet ended at WLAN checkpoints 01 and 02 even on those successes. These are capture limits. The failure remains unlocalized.
  - **December 31, 7:57:35 AM, `#64` to `#65`** — The incoming cyan and lime HDMI markers were visible. The incoming kernel reported display restoration at 0.235835 s. At 8.399486 s the Gladius compute ring `comp_1.2.0` timed out in `gfx_v7_0_ring_test_ring` while waiting for a scratch-register write. AMDGPU probe failed with -110 at 8.409134 s. ADB came back on `#65` but `/dev/dri` was missing and minigbm kept restarting. Android failed to complete startup. Tests stopped on this failure. No outgoing `#65` test was run. The original hard power-off remains unexplained.
  - **December 31, #66 withdrawn.** The Pro cold-booted to Android. At 8:45:31 PM the first warm restart reached the next kernel. At 7.163314 s `comp_1.0.0` inherited `rptr=0x400` and dequeue returned -110 during setup. The new guard stopped GPU initialization before enabling the compute engines. ADB returned without a render node. The #65 timeout was later in the driver, during a live test.
  - **December 31, #67 failed entry.** It starts fresh Gladius queues with matching pointers and keeps the original tests after enabling the compute engines. Simulated compute resume passed 48/48, compared with 44/48 on #58 and #66. Both slot A images passed full readback. After the 8:53:54 PM restart from failed #66, 14 new-kernel packets arrived 8.602 s after the last #66 packet. All 3,299 HDMI frames were black. ADB stayed unavailable through 8:57:57 PM. The user observed a blue light. No #67-to-#67 trials ran. Keep #67 out of release builds.
  - **What the packets prove.** `drivers/net/netconsole.c` registers a late console with `CON_PRINTBUFFER` and replays the early boot log. #67 reached at least that point. Its linked `amdgpu_init` runs later. The last packet cannot identify the execution point or confirm GPU setup. AOSP MCP returned Android's `DoKernelLogcat` reader and generic reboot code. Android CLI covered Direct Boot and Vulkan. Neither documents this replay. Local Linux source, the built `System.map` and the packet capture establish the ordering.
  - **#68 diagnostic, flashed to slot A.** A separate instrumented kernel and verified boot pair are built. During the first 30 s the basic network sender tags short messages with its current stage and time, even during replay. Host tests passed 575 formatting cases and 48 simulated compute cases. After checking the prior #67 images and slot metadata, the direct SSD write and both full readbacks passed. No #68 boot yet. Keep this build outside product staging.
- **Next** — Testing is paused after the direct SSD flash. The next hardware step is a separately authorized cold boot with HDMI and Ethernet capture. Use the live Ethernet samples to narrow the stall before changing another driver. Keep the old non-pairing loader. Integrate the feature fixes only when the build tree is free, then follow the [r5.5 hardware test](R5.5-HARDWARE-TEST.md). The new Wi-Fi module still needs a product rebuild. No release packaging yet.

#### Queued for `ps4.r5.5` (Major Hardware & UX Release)

- **Native build:** `TARGET_ARCH_VARIANT := jaguar` and `berberis.pcache=on`. Smoother 4K at 60 Hz and faster games are not part of r5.5.
- **OpenBook update (patches written, not built):** upstream `main` is at `57b9ef2` (2026-12-12). The desktop files we share are current, and all 17 of its Arm translator patches are in. Added from it: `openbook-themed-typedarray-assets.patch` (launcher and SystemUI crash during a theme change), `openbook-wallpaper-preview-fullscreen.patch` (wallpaper crash), `openbook-systemui-shake-needs-strokes.patch`, two touchpad fixes for `frameworks/native`, and `mesa3d-radv-android-imports.patch` (YV12 video frames aborted SurfaceFlinger with RADV). Left out: its NVIDIA, installer, microG, Quire and dumb-buffer work, and the icon branch, which upstream has not merged.
  - `mesa3d-radv-android-imports.patch` refuses an image whose stride does not fit. Before, RADV ignored that. Check the desktop and a game on a console.
- **Bluetooth fixes from `android_device_pc_x86_64` (patches written, not built):** clones sold as CSR8510 USB adapters, stray command responses that aborted the stack, devices with several HID services, and a quiet restart when the Bluetooth HAL goes away.
- **Fullscreen window controls (written, not tested on a console):** `ps4-desktop-fullscreen-hides-controls.patch` hides the status bar over an app made fullscreen on the desktop. The window controls follow it, and the pointer at the top edge brings both back.
- **Headset calls on the Fat and Pro:** `init.ps4-bluetooth.rc` turns HFP AG on for Aeolia and Belize (both Marvell). Tried in a real call on a PS4 Pro (88W8897, `02df:912e`): call audio passes in both directions over HCI, so the `0xFC1D` routing from `btmrvl` survives Android's HCI reset. Not tried on the Fat yet. Three faults were found:
  - Android sends `BT_SCO=off` at start and never `on` when audio manages SCO, which mutes the headset. `audio-managed-sco-keeps-output-on.patch` stops sending it.
  - Between 0 and about 50 % of the microphone packets arrived marked as damaged, with Wi-Fi not connected, and CVSD played them as static. `bluetooth-sco-conceal-damaged-packets.patch` repairs them. On a PS4 Pro, bad packets at -6 dB no longer reach the app: long losses become silence instead of static. What was measured with Wi-Fi as the only connection (5 GHz):
    - The loss comes in waves of 20 to 60 seconds, from 0 to 100 %. In the worst 208 seconds it averaged 58 %. In the best window it was 0 % for 35 seconds.
    - Most bad packets are damaged, not missing, and their order shows no fixed rhythm. That fits a link too weak for the 2-EV3 packets in use better than a second device with its own timing. It is not proven.
    - The console's Wi-Fi traffic, its scans, the USB disk and another computer's Wi-Fi retries do not follow the loss. Heavy 2.4 GHz traffic from another computer added about 7 %.
    - The headset was not looking for another paired device either. A second Bluetooth radio with that device's address listened for 62 seconds, got no connection attempt, and the loss still reached 100 %.
    - `bluetooth-hfp-basic-rate-packets.patch` adds `bluetooth.hfp.basic_rate_packets.enabled` (off by default). It asks for basic rate EV3 packets, which carry half as much but survive a weaker signal. On the Pro the loss still reached about 100 % with it on, so it stays off. The headset link also timed out completely twice within three minutes (`HCI_ERR_CONNECTION_TOUT`), which points to the radio link itself.
    - AOSP MCP server: Android starts CVSD calls with S4 and uses the S1 settings only when the link fails to open, never when it is noisy. Only Google's own Bluetooth HAL extension sends the controller a channel map. Android CLI: `docs search` has nothing on SCO packet types.
  - With mSBC the microphone is silent: the controller delivers 120-byte packets and Android accepts only 60. The link itself carries 60 bytes. Android asks for the transparent format with 16-bit samples (`0x0063`), and no mSBC frame header was found in the 120 bytes. The likely reason is that the 88W8897 widens each byte to two.
    - The 8-bit setting (`0x0003`) is a dead end on the 88W8897 and its patch is removed. The chip then skips one byte in eight (12.5 %) in a repeating pattern, without marking a packet, also on a clean link (measured with `mloss`). With Android's 16-bit setting every byte arrives with a zero byte after it: 7560 values seen, all below 256.
    - `bluetooth-msbc-widened-bytes.patch` takes those zero bytes out and adds them to what is sent. Checked on the build PC with made-up packets only. Still open: the mSBC frame headers were not found at fixed places in the 16-bit data, but the sound server was restarting during that recording. CVSD stays the setting until it works on a console. Test it outside a call.
    - AOSP MCP server: AOSP relies on 60-byte packets from the HAL (`btm_sco_hfp_hal.cc`) and always sets the 16-bit size for these codecs. Android CLI: `docs search` has nothing on it. Linux defines both settings in `bluetooth.h`; its 16-bit one was added for controllers with an I2S port.
  - The microphone does not come back when a call starts, or goes on, without a headset. The console has no microphone, so the app cannot record, and Discord does not try again until the next call. `audio_policy_configuration.xml` now declares a silent default input, and `audio-silent-default-input.patch` makes it silent, because AOSP's stub driver delivers loud random noise. The driver runs on a PS4 Pro and lists the silent input. Still to test: start a call without any microphone, then connect the headset.
  - A USB microphone is found, but Android keeps the headset's as long as the app asks for the headset. Preferring a USB webcam's microphone for `VOICE_COMMUNICATION` through `AudioManager` moved a running Discord call to it at once, and the next call used it too. Two patches do this in the system (being built, not tried):
    - `audiopolicy-usb-mic-replaces-headset-mic.patch`: a USB microphone comes before the headset's in calls. Webcam microphones count, game controllers do not (their microphone is an often empty headset jack), and USB, wired and LE headsets keep their own.
    - `audio-usb-mic-keeps-headset-on-a2dp.patch`: with a USB microphone and A2DP connected, a VoIP call no longer opens the SCO link, so the headset keeps its stereo sound. Plugging the microphone in or out decides again.
  - Open: a USB microphone can stop for good during a call. ALSA reports `XRUN`, the driver keeps answering with 0 frames, and nothing opens it again. Seen three times on the Pro. The likely cause: an overrun shortens a read, `proxy_read_with_retries` reports `-EIO`, and `StreamUsb` allows one try only, so the stream stays in the error state. `audio-usb-capture-survives-overrun.patch` tries again and uses 40 ms of buffer instead of 10 (written, not tried).
  - Open: when a running call moves from the headset's microphone to another one, the SCO link closes although the sound still goes there, and the user hears nothing. Turning the headset's call profile off moves the sound to A2DP at once; turning it on again brought microphone and sound back within two seconds. AOSP MCP server: `HfpDecodingTransport::SuspendRequest` keeps the link while the other direction plays, `StopRequest` does not. `bluetooth-hfp-close-keeps-other-stream.patch` adds the check (written, not tried). Android CLI: `docs search` has nothing on it.
  - 15 seconds after a call asked the headset to pause A2DP, the Bluetooth stack closed the A2DP link, and it stayed closed for the rest of the call. The headset probably did not answer the request. Seen once on the Pro. Closed on 2026-12-30.
  - AOSP MCP server: `Engine::getDeviceForInputSource` takes the SCO microphone first when SCO is the call device, and falls back to `AUDIO_DEVICE_IN_STUB` when there is no other input. `UsbAlsaManager` blocks only the output of Sony controllers. Android CLI: `docs search` says that apps select the call device with `setCommunicationDevice()`, and nothing about the microphone order.
- **The Bluetooth headset link drops completely (open):** on the Pro on 2026-12-30 at 7:03:20, 7:05:44, 7:41:26 and 7:46:06 PM the headset stopped answering (`CONNECTION_TIMEOUT(0x08)`), which ends calls and music together. It was back after 9 s (7:41 PM) and 30 s (7:46 PM). The kernel log has no Bluetooth or Wi-Fi driver error in those minutes; whether the radio signal was weak is not measured.
  - More drops at 7:52:00, 7:55:27 and 8:10:38 PM. The last one came with the PS4 on the network cable (Wi-Fi disconnected) and the laptop next to it moved from 2.4 to 5 GHz, so neither Wi-Fi is the only cause. Wi-Fi scans do not match the drops. Next: headset right next to the PS4, another headset, a USB dongle.
  - mSBC with `bluetooth-msbc-two-frames-per-packet.patch` reached Discord as real sound for the first time (8:11 PM), but only 90 of 133 frames per second arrived (7054 of 8000 bytes/s) on a link that was nearly clean with CVSD. The PS4 also sent only about 48 packets of 120 bytes per second. Not usable yet; the Pro is back on CVSD.
  - Two more drops at 8:13:03 and 8:14:05 PM. Loss measurements with `callmon` between 8:14 and 8:38 PM: position matters most. Headset held next to the PS4: 1 %. Afterwards 59 %. Router beside the PS4, its 2.4 GHz confirmed off: still 69 %, so not the main cause. SSD (USB 3, holds `/data`) nearly idle or reading at 209-269 MB/s: 79 % both times; noise from the USB 3 link itself is not ruled out. Loss also reached 100 % while the screen was asleep.
  - From 8:26:53 PM the loss was 0-1 % for more than 11 minutes, while nobody wore the headset. The count comes from the controller's packet flags, not from the sound.
  - Sound server failures at 8:53 and 8:59 PM, after Bluetooth was switched off and on several times in a row:
    - `IAudioPolicyService::setDeviceConnectionState` hung, so TimeCheck aborted audioserver, twice. Open.
    - The effect service then died with SIGILL each time an app used Android's echo canceller or noise suppressor: `external/webrtc` was built with `-mavx2 -mfma` everywhere, and the PS4 has no AVX2. This affects every console. `webrtc-avx2-only-where-checked.patch` limits the flags to the three libraries that are only called after a processor check. Being built, not tried. On the Pro the effects are hidden until the next restart (`/data/local/tmp/audiofx/load.sh`).
    - `TARGET_ARCH_VARIANT` was still the generic `x86_64`. It is now `jaguar`, with the Product 35 kit for the compiler flags and `soong-jaguar-feature-list.patch` for the feature list (checked against `/proc/cpuinfo` on a Pro). ART did not know the name `x86_64` either and compiled all Java code without SSE4 or POPCNT; `art-jaguar-instruction-set.patch` adds `jaguar` with SSSE3, SSE4.1, SSE4.2 and POPCNT (AVX left off until tested). Not built yet: it recompiles nearly all native code. WebRTC was the only project found that used AVX2 without a check. After the full build, scan all libraries for AVX2, BMI2 and FMA code again.
    - **mSBC status:** with the padding removed the frames are intact, but the 88W8897 hands over only 6,000 of the 8,000 bytes/s agreed on air (interval 12 slots, 60 bytes, almost no flagged packets): 180 of every 240 bytes, in a fixed pattern. With basic rate packets (interval 6, 30 bytes) a transparent link delivers nothing. Fourteen requests with other voice settings, latencies, retransmission efforts and outgoing rates did not fix it; with effort 0 the frames arrive whole, but exactly every second one (counter steps of 2, 64 frames/s). The chip already runs the newest public firmware. `bluetooth-hfp-no-wideband-on-marvell.patch` therefore keeps Marvell controllers on CVSD (`bluetooth.hfp.marvell_wideband.enabled` turns wideband back on for tests); other controllers, such as USB dongles, still offer mSBC. Not tried: 3-EV3, EV5 and 2-EV5 packets.
    - **Sound server aborts when a call link goes quiet:** when the headset stops delivering call packets, a blocked microphone read holds the audio policy lock and TimeCheck aborts audioserver (9:47:37 PM and 9:57:04 PM on 2026-12-30, `clearDevicesRoleForStrategy`). The audio HAL must return silence instead of blocking. Must be fixed for r5.5. The crash reports show the exact place: the headset stream's writer waits in `BluetoothAudioPortAidl::start` with the stream's lock, and `StreamBluetooth::standby`, called by `resetAudioPatch`, waits for that lock. `audio-bluetooth-no-lock-while-waiting.patch` releases it (written, not built). AOSP MCP server: AOSP's older driver (`stream_apis.cc`, `out_write`) also releases its lock before it waits. Android CLI: `docs search` has nothing on it.
    - **Hardware video decoding:** moved to [r5.6](#planned-for-r56).
    - Afterwards the headset's SCO devices were missing from the audio policy until Bluetooth was switched off and on, and Discord did not open a microphone again until it was restarted. Open.
  - Messenger (`com.facebook.orca`) died with signal 11 at 8:26:58 PM, about 6 s after an incoming call ended; Discord kept running. Closed on 2026-12-30.
  - The mouse and keyboard (both on the hub at usb 1-1) reset without a disconnect at 7:44, 8:13, 8:28 (mouse only at 7:44 and 8:28) and 8:30 PM. Closed on 2026-12-30.
  - A USB microphone plugged in during such a gap found no music link. `audio-usb-mic-keeps-headset-on-a2dp.patch` checks again when A2DP becomes active, so r5.5 should switch to stereo by itself (read in the code, not tried).
  - The kernel log also shows no USB error during the webcam microphone stall, only at real unplugging. That points to the audio driver, which `audio-usb-capture-survives-overrun.patch` changes.
  - Use the kernel log (`dmesg -T` without the `audit(` and `servicemanager` lines, or the netconsole recording) when logcat does not explain a fault.
- **Camera and microphone that never go away (required for r5.5, camera and microphone message written, not tested):** an app must keep running when the webcam or microphone is missing or pulled out, and the user is told to plug one in.
  - Written on 2026-12-30: `camera-always-present.patch` adds one camera (ID 199) that is always listed. It shows the first webcam, or a picture with "Plug in a camera". An unplugged, stalled or failing webcam does not end the app's session, and the driver tries it again with pauses from 0.25 to 5 s. `dumpsys media.camera` counts the faults. The first webcam no longer has its own ID. A second one that was already plugged in does not take over when the first is pulled out.
  - `device/sony/ps4/mic-message` (`Ps4MicrophoneMessage`) shows one notification, "Plug in a microphone", for each recording that runs on the silent stand-in for 1.5 s, in the user who records. It goes away when a microphone takes over or the recording ends. Apps that Android already mutes in the background do not trigger it.
  - `audio-retry-bluetooth-after-restart.patch`: on 2026-12-30 at 8:53:45 PM a headset failed one reconnect after a sound restart, and Android dropped it as a call device. Android now keeps a Bluetooth device and tries it once a second, up to 10 times. Written, not tested.
  - Today: `ps4_core_hardware.xml` declares a camera and a front camera, but without a webcam `media.camera` lists none. Pulling the webcam out removes camera 100 from under the app. Discord survived that on the Pro; an app that expects a camera may not.
  - Camera: `ExternalCameraProvider` keeps one camera present from the start, with fixed sizes (640x480, 1280x720, 1920x1080 at up to 30 fps). `ExternalCameraDeviceSession` takes its frames from the webcam if there is one, and otherwise from a still picture that says "Plug in a camera". It opens the webcam when it appears and goes back to the picture when `VIDIOC_DQBUF` fails, without ending the session. A webcam that lacks the asked size needs scaling. Other webcams keep their own IDs.
  - Microphone: the silent default input already keeps the recording alive, and Android moves it to a microphone that is plugged in.
  - One system service watches all of it: microphones, cameras and sound outputs. Apps talk to stand-ins that always exist (silent microphone, still picture, sound output without a device), and the service moves them to real devices and back.
  - Failures it has to absorb, not only unplugging: a recording that stalls (`XRUN`, 0 frames), a camera that stops sending frames, a Bluetooth link that closes or never opens, a route that points to a closed link, and a crash or restart of the audio, effects, camera or Bluetooth process. For each: notice it within about a second, fall back to the stand-in, try the device again with growing pauses, tell the user only if that fails, and log the reason.
  - Seen on the Pro on 2026-12-30: the stalled recording, the Bluetooth link closing, and sound sent to a closed link. The audio effects process crashed in `libpreprocessingaidl.so` when the audio driver was restarted.
  - Recovery belongs in the drivers where possible. The service is the second line, and it must not hide a fault: each one is counted and shown in `dumpsys`.
  - Already in Android 17 (AOSP MCP server, 2026-12-30): `CameraManager.injectCamera` replaces the camera under a running app and `stopInjection` goes back. It needs `openInjectionSession` in the camera driver; `ExternalCameraDevice` answers `OPERATION_NOT_SUPPORTED`, and `CameraService::injectCamera` refuses virtual cameras. Compare it with switching the source inside `ExternalCameraDeviceSession` before writing either.
  - Also there: `AudioRecord::restoreRecord_l` reopens a recording (3 tries, 0.5 s apart), `AudioService.onAudioServerDied` restores devices after an audio crash, `CameraServiceWatchdog` watches for a hung camera, and `SensorPrivacyService.showSensorUseReminderNotification` is a model for the message. The searches found no stand-in camera, no "plug in" message and no single service that covers all of it.
  - Microphone errors (two patches written on 2026-12-30, not compiled or tried):
    - `audio-record-silence-while-input-fails.patch`: after a failed read, `RecordThread` and `FastCapture` sent the app nothing, so a blocking `read()` waited forever. They now send silence at the normal rate. `FastCapture` also never restarted a stuck input; after 1 s without data the thread now puts it into standby, which starts it again. The USB webcam microphone on the Pro uses `FastCapture`.
    - `aaudio-input-survives-microphone-change.patch`: AAudio ended a recording with `AAUDIO_ERROR_DISCONNECTED` when the microphone changed. It now goes on, because `AudioRecord` moves by itself. This differs from stock Android for every app that records with AAudio. The patch also sets a frame count that a failed read could leave undefined; a wrong one stops the audio server (`LOG_ALWAYS_FATAL_IF` in `FastCapture::onWork`).
    - Still open: opening or starting a recording that fails at once (3 tries, then the app gets the error), a driver stream in its permanent error state (standby does not clear it, it has to be opened again), AAudio with MMAP, and compressed recordings.
    - AOSP MCP server: `RecordThread::threadLoop`, `FastCapture::onWork`, `AudioStreamLegacy::onAudioDeviceUpdate`. Android CLI: `docs search` found the AAudio and shared input guides, nothing on hiding a failed input.
  - Message: a small system app shows "Plug in a microphone" or "Plug in a camera" once for each app that records without one, and removes it when the device appears.
  - Test: start and stop each with nothing connected, plug in and pull out during a Discord call and in the Camera app, for a webcam, a USB microphone and a Bluetooth headset. No app may close, and picture and sound must return without a restart.
  - AOSP MCP server: `ExternalCameraProvider::deviceRemoved` reports `NOT_PRESENT`, which disconnects the app; `AllocatedV4L2Frame` holds a frame without a V4L2 buffer. Android's `virtual_camera` service was considered, but its cameras come and go in the same way. Android CLI: `docs search` has the camera enumeration guide and nothing on keeping an app alive without a camera.
- **Background work on cores 0-3 (written, not measured):** `init.ps4-performance.rc`.
- **Translator's saved-code cache (`berberis.pcache`, still off):** it crashed an ARM64 app within three seconds. `pthread_exit` destroys C++ `thread_local` buffers before a guest's key destructors run, and those are translated too. `berberis-pcache-thread-exit.patch` keeps the buffers under pthread keys; a host test under AddressSanitizer fails with the old code and passes with the new. Test it on a console with `berberis.pcache=verify:<package>` before turning it on. Without the cache, translating took 1.1 s of the first 5 s and 3.2 s of the first 30 s.
- **HDMI sound delay (written, not tested on a console):** `audio-hdmi-paced-by-hardware.patch`. AOSP's primary output is written for an emulator: 4096-frame buffers (93 ms at 44.1 kHz), pacing by the system clock, and a whole buffer dropped whenever that clock gets ahead. The patch lets ALSA set the pace and uses 1024 frames. Listen for gaps during a game before keeping it.
- **USB Bluetooth dongles:** `bluetooth-prefer-usb-adapter.patch` makes the Bluetooth HAL take a USB adapter when one is plugged in; its check was run against a real adapter on a PC. The next kernel needs `CONFIG_BT_HCIBTUSB=y` and built-in `rtl_bt/rtl8761*` firmware, because the adapter starts before `/vendor` is mounted. Paired devices belong to one adapter, so they must be paired again after a change. Headset calls over USB also need the adapter's isochronous setting and are not covered.
- **Kernel `#45` & system polish:** Baikal `mts` cable-in kexec hard NIC/DMA/PHY quiesce (using live netconsole trace), `mt7668: TC4` dmesg rate-limit, dual-interface ARP flap fix (`arp_ignore=1` / `arp_announce=2`), `GBLOG` boot-log rotation, `InputManagerService.closeLightSession` NPE guard, and **PS4 Pro (Belize/Gladius)** physical bring-up.

---

### Previous checkpoint: December 29, 2026 · R5.3.1 (`ps4.r5.3.1.20261229`) · Product 38 · Android 17 · kernel #43

`ps4.r5.3.1.20261229` is the first public GitHub release and Cloudflare R2 OTA
on Product 38 (Android 17, API 37, Ruby Desktop 17068098, Linux `7.3.0` kernel
`#43`, `aosp-testkey_rsa4096`).

Key changes since the R5 draft (`ps4.r5.20261228`, kernel `#39`):

- **Automatic Wi-Fi / cable-out kexec (kernels `#42` & `#43`):**
  - Patch 23 (`android-mainline-7.3.0-ps4-kexec-sdio-wlan.patch`): adds
    `.shutdown` to `mwifiex_sdio` and `btmrvl_sdio`, resets `sdhci-pci` on
    `kexec_in_progress`, and calls `ps4sb_icc_wlan_power_off()` in Aeolia and
    Baikal southbridge shutdown.
  - Patch 24 (`android-mainline-7.3.0-ps4-kexec-sky2-no-carrier.patch`): in
    `sky2_shutdown()`, only defer `dev_close()` on Aeolia when `netif_carrier_ok(ndev)`
    is true; when Ethernet is unplugged (`carrier=0`), fall through to
    `dev_close()` + `netif_device_detach()` + D0 `B0_IMSK=0`. Fixes the
    blue→white→power-off failure on Wi-Fi kexec.
  - Patch 22 (`android-mainline-7.3.0-ps4-restart-from-kernel.patch`): routes
    kernel-initiated restarts (such as dm-verity corruption) through kexec.
- **Unproven-slot fallback & `update_verifier`:** `ps4-abl-kexec --fallback`
  keeps the previously working slot loaded until `boot_completed=1`, and
  `update_verifier` verifies `care_map.pb` blocks on newly updated slots before
  marking them successful.
- **65 °C boot-time fan target** (`temp1_crit=65000` automatic), **Bluetooth
  call audio / headset mic**, **unpacked APEX modules** (shorter first start),
  **5 s Ethernet `carrier_timeout`**, **Ruby taskbar fix**, **lock screen
  going-away fix**, and **signed RSA-4096 OTA manifests** with single-session
  locking.
- **EAP key & loader OTA foundation:** `ps4-abl-kexec` preserves the console's
  32-byte EAP HDD key in RAM-only `/mnt/ps4-eap/eap_hdd_key.bin` (`0400`) and
  re-injects `/key/eap_hdd_key.bin` before Android's `#BOOTCONFIG\n` trailer on
  kexec (`memfd_initrd_with_eap()`); `Ps4SystemUpdater` verifies and stages
  `googlebook-loader.elf.pending` alongside OTA manifests; kernel enables
  read-only `CONFIG_UFS_FS=y` (`# CONFIG_UFS_FS_WRITE is not set`).

#### Release artifact hashes (`ps4.r5.3.1.20261229`)

- Whole-SSD `.raw` (`19,858,980,864` bytes): `83d6ad5013df37d61725aee33a01067ee8c59d918ac97b92e6b00cd0b851b666`
- Compressed `.raw.zst` (`2.89 GiB`, split into `.part00` + `.part01`): `d7a116f311fab51aa8995471876be9c54697ad9e7ab991f713cd60a0e4af4983`
- Full OTA `.zip` (`2,872,008,584` bytes): `8a3deac750b8e83a11c22642283a37ed0ed9cbe565aa68f9328c3bb37d5da369`
- Release `googlebook-loader.elf` (`634,728` bytes, multicast netconsole + `carrier_timeout=5`): `36fb1c33f4e506c86af8bd0c61d930f519aa15d104f6df536999613703208441`
- Kernel `#43` `bzImage`: `b99b33edfad7eb71b309bb697bf2c859c933fc35b64239a6803a6c25b2e8f89a`

#### Console results for `ps4.r5.3.1.20261229` / kernel `#43`

**Fat CUH-1115A (Aeolia, FW 9.00, Marvell SD8797):**

| Check | Result |
|---|---|
| First start on empty SSD (`ps4.r5.3.20261229`, unpacked modules) | `boot_completed=1` at 218.4 s (3 min 38 s); `green`, slot `_a` marked successful |
| Settings OTA to `ps4.r5.3.1.20261229` over Wi-Fi (`adb reverse`) | Signed RSA-4096 manifest verified, `2,872,008,584`-byte ZIP + `care_map.pb` + `googlebook-loader.elf.pending` staged, `update_engine` `ErrorCode::kSuccess` (10 min 36 s apply) |
| First boot into updated slot `_b` (`reboot,ota`) | `green`, unproven-slot `--fallback` loaded slot `_a`, `update_verifier` checked `system` (`dm-2`) in 34.0 s, `boot_completed=1` at 86.6 s kernel time, slot `_b` marked successful, 0 SELinux denials |
| Hands-free Wi-Fi kexec on kernel `#43` (Ethernet unplugged, `eth0` `UP` + `NO-CARRIER`, zero manual steps) | Returned to desktop automatically (`boot_completed=1` at 44.6 s kernel time, ~54 s wall clock to Wi-Fi ping), `green`, `temp1_crit=65000`, 3/3 pings over Wi-Fi, 0 SELinux denials |
| EAP key across kexec on proven slots | Physically validated across 3 consecutive kexec restarts (`eap_hdd_key.bin` 32 bytes in RAM, `#BOOTCONFIG` intact) |
| Taskbar (`ruby-taskbar-recent-tasks.patch`) | Physically validated on CUH-1115A |

**Slim (Baikal, FW 13.52, MediaTek MT7668 `037A:7608` / `037A:7668`):**

| Check | Result |
|---|---|
| Cold boot with release `googlebook-loader.elf` (`36fb1c33...`), Ethernet unplugged | `boot_completed=1` at **40.7 s** kernel time; Verified Boot `green`, slot `_b`, 1080p60 HDMI (`HDMI=1`), `temp1_crit=65000`, 0 SELinux denials |
| Wi-Fi & Bluetooth (MT7668) | `wlan0` online with Ethernet unplugged (`3/3` pings, 0% loss); Bluetooth `ON` (`btmtksdio`) |
| EAP key capture | `ps4-abl: eap: captured console HDD key in RAM` (`/mnt/ps4-eap/eap_hdd_key.bin`, 32 bytes, `0400`) |

#### Known gaps and next-OTA items

- **Unproven-slot EAP capture ordering:** On the very first boot into an
  unproven OTA slot, `on post-fs` runs `ps4-abl-kexec --fallback` before
  `on boot` runs `--capture-eap-key`. Because `/sys/firmware/ps4/eap_hdd_key`
  is one-shot (`kfree_sensitive` on first read in `samu_eap.c`), `--fallback`
  consumes the sysfs key to arm the fallback initrd before `--capture-eap-key`
  copies it into `/mnt/ps4-eap/`. Normal (proven-slot) boots are unaffected.
  Fix in the next OTA by moving `/mnt/ps4-eap` mount + `--capture-eap-key` to
  `on post-fs` before `--fallback`.
- **Reproducibility script status:** `reproduce/build.sh 38` now invokes
  `reproduce/product38/kernel.sh` + `reproduce/product38/firmware.sha256`
  (reconstructing Linux 7.3.0 `#43` from public `android-mainline` commit
  `f560422e05b78b2bd66b55ff70e3a4de104e0c65` + `mainline-7.3-ps4-base.patch.xz`
  + all 24 kernel patches; exact git tree `05e6dcac...` verified by
  `reproduce/check.py --mainline`). A full start-to-finish clean-host
  `reproduce/build.sh 38` (`repo sync` + fresh AOSP build) has not yet been run.
- **Not yet tested on this build:** PS4 Pro; kexec restart on PS4 Slim
  (Baikal); Bluetooth LE 42 s disconnect (some BLE accessories; BLE regression
  test waived for this release); QEMU replay skipped for `ps4.r5.3.1` (physical
  Fat CUH-1115A and Slim Baikal validation used).
- **Planned post-release / future OTAs** (tracked in [requests.md](../requests.md#gate-2--android-product-and-boot-image-integration)):
  power button short-press sleep / long-press power+reboot+bugreport menu;
  missing Ruby 17068098 features (Quick Insert, Rambler, Gemini Notebook, Task
  Manager, full desktop switcher / virtual desks `IDesktopMode` wiring);
  safe internal UFS2 loader overwrite (`dmctl` support in `tools/ps4_eap_payload.py`);
  and an Orbis OS homebrew app (`.pkg`) showing `ps4-abl` boot terminal output.

---

### Previous checkpoint: December 28, 2026 · R5 · Product 38 · Android 17 · kernel #39

The original R5 image with #33 locked up networking. The Aeolia subsequently
booted #35 with two Wi-Fi fixes installed by hand. It passed 68/68 pings on
2.4 GHz Wi-Fi alone. One of two Android restarts powered it off. That SSD
also has a manually installed Wi-Fi APEX that overrides the packaged copy
if userdata is retained.

Kernel #39 includes the scan timestamp fix and restores the kexec PCI
bus-master exceptions for the northbridge and ICC. QEMU with PS4 boot
parameters completed six kernel starts including five kexec restarts.
Direct framebuffer tests alone missed a black screen in #38. Kernel #39
also reports the changed area so DRM copies the splash from RAM to the display.
Three QEMU VESA captures and two captures with a test-only Bochs DRM
configuration matched the 1080p artwork during kernel and tty0 writes.
A multicast receiver captured ten of ten
test messages and the splash log. QEMU cannot reproduce the console's
physical power sequence, HDMI bridge or wireless radio.

On #35, WifiService requested wlan0 before the driver was ready. R5 now
starts the module loader asynchronously on the Android init boot event.
The console results below cover this change.

The R5 release uses `ps4.r5.20261228`, authenticated ADB with no bundled
host key, and the standard multicast [loader and receiver](../FLASHING-README.md#capture-kernel-logs).
Use `out-ps4-r5` and `stage-r5-k39-20261228`. The final raw
image is 19,858,980,864 bytes with SHA-256
`b68b8f1f0195ae5e4d664e0ad40d7cda0559eba0740f4f02b02becfe0333109e`.
The boot harness verified slot A with the Android test key. The guest ran
adbd before Zygote and sent 223,450 bytes over multicast. Android init
started the Marvell loader on `boot`. It exited 0 in 0.277 s. No SELinux
denials for the Wi-Fi loader or boot logger appeared in the capture.
The VM lacks the PS4 GPU. Its graphics allocator exited 1 and SurfaceFlinger
and Zygote restarted, so the VM never reached the desktop.
The flasher resized the layout for 216 GiB of userdata. Both GPTs and
the full written payload passed device readback. The compressed image has
SHA-256 `3452ac6fd4110f8b390e29aff4d72527d816bd5f5d0760e2d72bf7f4af2010a1`.
Older milestones below refer to earlier candidates.

#### Console results for #39 (CUH-1115A, Aeolia)

| Check | Result |
|---|---|
| Splash over HDMI | Shown, without kernel text |
| First start on empty userdata | `boot_completed` about 7 minutes after the kernel started |
| Verified boot | Green, slot `_a`, marked successful |
| Wi-Fi with Ethernet unplugged | Connected on 2.4 GHz, 5 of 5 pings |
| Two consecutive Android restarts (kexec) | Both returned in 46 s |
| Wi-Fi after the second restart, Ethernet unplugged | Reconnected without user action |

The splash stays still for several minutes on the first start. apexd unpacks
the compressed modules during that time, and adbd and Zygote start after it. An
interrupted first start looks like a hang. Wait 15 minutes before collecting
GBLOG. While Ethernet supplies internet access, Android leaves Wi-Fi enabled
but unconnected.

#### OTA from R5 to `ps4.r5.1.20261228` (CUH-1115A, Aeolia)

`ps4.r5.1` is R5 with the lock screen fix and a regenerated vendor
`build.prop`. The kernel is still #39. The PS4 took it from a local server
through **Settings > System > System update** as a full OTA of 2,868,987,959 bytes
with an unsigned development manifest.

| Check | Result |
|---|---|
| Interrupted download | Resumed with HTTP Range after each lost connection |
| Install to the inactive slot | `ErrorCode::kSuccess`, about 12 minutes |
| Restart by the updater | kexec into slot `_b`, boot reason `reboot,ota` |
| Verified boot and slot | Green, slot `_b` marked successful |
| Build number | `ps4.r5.1.20261228` for system and vendor |
| Lock screen going-away animation | 0.28 s and 0.35 s on two `ps4.r5.1` starts, 113 s on the R5 start between them |
| Wi-Fi with Ethernet unplugged | Connected, internet reachable |
| Cold start of R5 before the update | `boot_completed` after 39 s with Ethernet connected |
| Restart from slot `_b` back to `_a` | R5 started, green, `_a` still successful, userdata intact |
| Restart from slot `_a` to `_b` | `ps4.r5.1` started, green, `_b` successful, desktop about 60 s after the request |

The packed modules were not unpacked again. Their versions match R5. Before both
slot changes `bootctl set-active-boot-slot` chose the slot, and a manual
`ps4-abl-kexec 1userrequested` run confirmed that its kernel verified and loaded
(`/sys/kernel/kexec_loaded` read 1).

During the 113 s on R5 the TV showed only the wallpaper and status bar. The login
activity had focus but stayed hidden. Measure this fault between
`Starts IRemoteAnimationRunner` and `Finish IRemoteAnimationRunner` in the
KeyguardService log. The `keyguardGoingAway` log line does not show it.

Open items:

- Without an Ethernet carrier the kernel waits two minutes for the network
  before the display starts. The loader passes `ip=` for netconsole, and the
  kernel's IP autoconfiguration waits 120 s for a carrier by default. The
  screen shows no progress during that time. Set `carrier_timeout` with `ip=`
  in the loader and in `ps4-abl-kexec`.
- Chrome stopped responding once in the first minutes after the update, while
  the system was busy. It opened normally afterwards.
- mwifiex repeats `CMD_RESP: cmd 0x23f error, result=0x2`. The cause is unknown.
- Recorder exits with `Cannot start Recorder on unsupported device`. Calendar
  crashed once on the first start with a CalendarProvider permission denial.
- The release loader's multicast netconsole did not reach a Wi-Fi receiver on
  the same network. GBLOG held the kernel log.
- The R5 image still reports `ps4.belize3.20261228` as its vendor build number.
  An earlier build in the same output directory wrote the vendor `build.prop`,
  and the incremental build did not regenerate it. `tools/verify_product.py`
  now requires the vendor build number to match the system's.
- PS4 Slim and Pro have not run #39.

**Standing rule — ELF loader (`googlebook-loader.elf`) and updates:**
Every release and OTA must account for `googlebook-loader.elf`
(`payload/googlebook-loader-elf`). Until internal payload updating is
implemented, OTAs update the SSD partitions only, not the ELF payload on the
PS4. Always keep OTAs cold-boot compatible with previously shipped loaders,
rebuild `googlebook-loader.elf` whenever `ps4-abl` / `abl_orbis.c` / boot args /
AVB keys / kexec handoff code change, ship the matching ELF with every whole-SSD
release, and note in release/OTA notes when users should update their ELF loader
on the PS4. Planned OTA capability (specified): support the console's EAP HDD
key (`/sys/firmware/ps4/eap_hdd_key`, injected by `ps4-kexec-common`) to safely
overwrite the internal `googlebook-loader.elf` payload on the PS4's internal HDD
during updates (requires verifying UFS2 write safety and preserving the key
securely without ever logging or leaking it).

### Stability audit — 2026-12-27

The initial audit examined kernel build `#32`, SHA-256
`94ec4455a0bf80a23931e5b6c50b63ebe8317189a2a8b35e297c06ff7f6716ce`; the
prebuilt README still records `#24`, while the checkpoint below records the
last Product 38 `#28` validation. A retained local output artifact is byte
identical. Its embedded config SHA-256 is
`f99d281c53015cc883da2098014d3873539a48e01acb0fa016713f6126eca3ea`; metadata
identifies Android Clang 20.0.0 based on r547379. The matching source worktree
is based on `d43da64c7ce678a14384409d1625556551df93d1` but has 49 tracked
changes and 13 untracked files. There is no #32 build log or clean, ordered
source snapshot connecting those changes to the image. This is partial
provenance evidence, not reproducibility or qualification; do not treat this
binary as the validated `#24` or `#28` image.
During read-only Kbuild inspection, a host-toolchain mismatch regenerated some
derived config files in that retained output directory. The `.config` file was
restored byte-for-byte to the config extracted from the image; do not use the
directory's other generated config headers as build evidence.

Host verification passed after syncing the mount verifier with the current
init memory settings: `python3 -B -m unittest discover -s tools/tests`
(155 tests, 7 skipped), `python3 -B tools/check_docs.py`, and
`python3 -B reproduce/check.py`. No ADB device was attached during this audit,
and the updater has no device exercise or physical validation. The targeted
`Ps4SystemUpdater` module build did complete successfully in the preserved
AOSP output; its APK is
`out/target/product/ps4/system/system_ext/priv-app/Ps4SystemUpdater/Ps4SystemUpdater.apk`
with SHA-256
`af7f9af87c33f73db6650a9228e7c4ad59b21aebf405f4bd2a87d383443cd584`.
This is a module-only host build, not an integrated Product 38 image build.
The eng product defaults to `ro.adb.secure=0`. Userdebug and user require
authentication. The shared product verifier now mirrors that eng default
and the exported `PS4_ADB_AUTH_REQUIRED` override, so building and packaging
use the same verification policy. It checks both the Soong eng flag and the
packed build type. The latest host suite passed 155 tests with 7 skips.
The integrated R5 image was built on December 28 (see below).
The kernel, Wi-Fi, graphics, and memory changes have no new integrated Product
38 build or physical validation. The `#32` kernel config
has `CONFIG_SYNC_FILE=y` but `CONFIG_SW_SYNC` disabled. The Composer KMS path
returns page-flip events rather than a sync-file out-fence, so it waits for
flip/vblank completion
before returning the HWC present fence. This is correct but can add one refresh
interval. The graphics C host suite passes 10/10; the Composer C++ target and
live frame pacing remain unverified.
The updater now reserves one operation at a time through the asynchronous
UpdateEngine completion callback, exposes cancellation as a separate state,
and checks staged-update state before honoring a reboot notification. Download
resume releases and reacquires its operation reservation; the scheduled-check
preference controls a persisted, network-constrained JobScheduler job and
cancels legacy alarms; failed UpdateEngine callback binding fails closed; and
callback-driven service notifications are marshalled to the main thread. The
app offers no automatic reboot path. These changes are source-reviewed but
have not been compiled or exercised on a device.
The next hardware checks apply to the clean #39 installation.

For R5, stage the current board sources in the Android tree and build into
`out-ps4-r5`. Keep older output directories separate.

`tools/build_product.sh` previously rejected Product 38's declared Linux 7.3
kernel because its guard expected historical ACK 6.18.21. The guard now
requires the 7.3.0 release prefix. `bash -n` and the script's x86 bzImage
release parser pass on the restored `#28` prebuilt. The older output tree is
129 GiB with 23 GiB free. The
targeted updater build completed successfully against that tree (209
Soong/Ninja steps; see `out/ps4-updater-build-resume.log`). A full product
build uses the separate R5 output with 273 GiB free at startup.

An Android 17 source audit found the configured `ro.hwui.*cache*` properties
have no consumers in the checked HWUI/framework source, so those eleven
entries were removed from `ps4_android.mk`. The configured SurfaceFlinger and
lmkd property names are present in the checked Android 17 source. Their
runtime effects remain unmeasured on PS4 hardware.

### Remote-tester boot logs (Belize)

For a remote tester whose Belize console has a fault. Eng and userdebug images
accept network ADB without a host key (`ro.adb.secure=0`,
`persist.adb.tcp.port=5555`) and use `loglevel=8`. An on-device collector
(`device/sony/ps4/bootlog`, SELinux domain `ps4_bootlog`) starts in `post-fs`,
before `/data` is mounted, and saves one folder per boot on the GBLOG partition,
including the driver bound to each southbridge function. The tester uses
`tools/tester/ps4-collect-logs.fish` and [the tester guide](BOOT-LOG-TESTER-GUIDE.md).

Two findings from the QEMU rehearsals shaped this:

- vold undoes what an unfinished boot wrote to `/data`, so logs of a boot that
  hung would vanish there. GBLOG keeps them.
- netd deletes the default routing rules, so ADB on the payload's static address
  answered only once the framework had set up Ethernet. The collector adds one
  rule that netd leaves alone.

Status: the collector and its policy ran in QEMU with SELinux enforcing, added by
hand to a running image; its logs survived a forced kernel crash up to about 4 s
before it. Host tests pass. Not yet run from a built image, and not on a console.
On the console, check `init.svc.ps4_bootlog=running`, no `ps4_bootlog` AVC
denials, and that `adbd` starts before `zygote` in the kernel log.

The #39 image includes [the VM stop callback fix](../patches/android17/README.md#vm-stop-callback-candidate). The #33 image predates it. Test a Linux
Terminal VM shutdown and restart before claiming runtime coverage. When syncing
`device/sony/ps4`, do not delete files that exist only in the AOSP tree
(`adbkey.pub` and the extracted `ruby/inputs`).

### The kernel's name and Android's version check

With kernels named `7.3.0-ps4-boot-test+`, `droid` (plain `m`) stops at
`check_vintf_compatible`. It did so on December 24 and again for R5, where it was
the only step that failed. Android 17's kernel list for this release has only
6.18.0. The `-mainline-` suffix keeps the compatibility check enabled. Kernel `#34` was tested with it, and
`tools/build_product.sh` refuses a kernel without it.

The same check was run by hand on R5's files four times:

| Kernel name given to `checkvintf` | Result |
| --- | --- |
| `7.3.0-ps4-boot-test+` (the real one) | incompatible |
| kernel rule left out | compatible |
| `7.3.0-mainline-ps4+` | compatible |
| `6.18.21` | compatible |

libvintf skips the version check for names that contain `-mainline-`
(`RuntimeInfo::kernelReleaseIsMainline`). The failure does not affect the
console: `verifyBuildAtBoot` leaves the kernel check out, and no image contains
the check's output. Building an OTA package from target files may apply the same
rule (seen in `check_target_files_vintf.py`, not tested).

The December 24 Product 38 build got past this by leaving `check-vintf-all`
out of its command. R5 was finished with `soong_ui.bash --make-mode -k droid`,
which still builds and checks everything else, then a separate build of the
image targets that had to succeed. Confirm in the log that nothing else failed.

### R5 image — 2026-12-28

Output `out-ps4-r5`, packaged in `stage-r5-k33-20261227` in the AOSP tree.
Build number `ps4.r5.20261227`, kernel `#33`.

| File | SHA-256 |
| --- | --- |
| `ps4-android17-cp2a-eng.raw` | `9db00c8abc583fbc4c52ff44e949e25e73e606fbe9ed9ebca123813650620bb8` |
| `bzImage` (`#33`) | `6037a9ef6d0e9fa0487b141b00bccaed86c44dcf93adc2ad2ecf2dd3829fa86c` |

`verify_product.py` and `package_ps4.py` passed, including AVB verification of
boot, init_boot, recovery and system. Reading the packaged raw image back
showed: both Marvell modules match `wifi-kernel.json`; `modules.load` is empty;
`init.ps4-wifi.rc` loads the driver after `sys.boot_completed=1`; neither
ramdisk contains a module; no boot image contains `initcall_blacklist`.
R5 contains neither the Belize boot-log files nor the VM stop callback fix.

Flashed to the test SSD (Crucial CT250MX500) on December 28 at 8:07 AM with
`tools/flash_ps4_ssd.py --userdata-gib max` (216 GiB). All 19,857,914,880 bytes
written after the partition table were read back and match the image, and both
partition tables are valid.

It was started twice on the original PS4 that day, with netconsole recording:

| Start | Android | Ethernet | Wi-Fi card |
| --- | --- | --- | --- |
| Cold, from the PS4 system | Finished starting | None: network lock stuck | Found (SDR50) |
| Restart from Android (kexec) | Finished in about 40 s | Worked, with ADB | `error -84`, no `wlan0` |

A private backup of the preceding installation matched all used blocks.
Keep device backups out of the repository and release assets.

### R5 Wi-Fi test candidate

R5 tests the Marvell Wi-Fi changes. The kernel base is the `#28`
series from `e3a5051`, with the additional R5 Wi-Fi patch and module config.
The retained `#28` prebuilt has SHA-256
`35d41ccc670c2e846ccb210896f046c524bf1e9990ae215ce8ab935e3ead7593`.
The candidate compiles `MWIFIEX` and `MWIFIEX_SDIO` as modules for loading
on the Android init boot event, preserves `wlan0`, and adds the 150 MHz
clock limit for the SD8897 common function `02df:912c`. The blacklist must
be absent when this candidate is packaged. Keep the release in draft until
hardware testing establishes the outcome. No Wi-Fi success is established.

Correction to the earlier source audit — the worktree named
`ps4-kernel-netconsole-20261222/source`, based on `d43da64c7`, contains the
`wlan%d` and PS4 uAP/P2P changes. Its adjacent `out-k22-nofallback` contains
the byte-matching `#32` binary. The earlier checkout without those changes
was the wrong source reference. The correct worktree still calls the same
station setup under `rtnl_lock`. Neither the rename nor the interface
selection establishes a fix for the hang.

The saved Aeolia log identifies an `iw`-triggered
`mtk_p2p_cfg80211_add_iface` crash on `#31` while the Marvell initcall was
blacklisted. Avoid interpreting the MediaTek wiphy as the Marvell radio.
Read the SDIO uevents on the console before testing.

The other reported console is **Belize B0**, southbridge value `0x20200`.
`googlebook-loader-elf` extracts `(sb_val >> 16) & 0xf`, so this value maps to
family `2` (`SB_BELIZE`); `ps4-abl` carries that as `belize`. The candidate
kernel worktree has explicit Belize PCI-ID matches in the southbridge and
xHCI drivers, while its early platform detector distinguishes Baikal from the
combined Aeolia-or-Belize path. No B0-specific branch is present in those
paths. This establishes source-level coverage for generic Belize handling,
but does not prove the `#32` kernel image contains the candidate code or boots
this Belize B0 console. Android 17 init queues the `shutdown` trigger before
its final reboot call, and the local PS4 rc binds that trigger to
`ps4-abl-kexec`; kexec-versus-poweroff still needs physical capture.

The reboot failure path is fail-stop: if `kexec_file_load` fails, the userspace
loader logs and returns, Android init continues to its reboot syscall, and the
candidate PS4 kernel restart hook halts when it finds no loaded image or a
failed kexec. That can leave HDMI dark and look like the console powered off;
it is not a successful Android reboot. Netconsole is needed to distinguish
that path from a successful handoff. The kernel candidate is unqualified, so
this remains source-level evidence.

The original PS4 (`CUH-1115A`, Aeolia, 9.00) is running **slot `_b`** updated
over-the-air from Internet Archive (`https://archive.org/download/ps4-android17-ota/`):
Android 17 (`7.3.0-ps4-boot-test+ #28`, `SELinux=Enforcing`, `slot=_b`,
`dm-verity` active on `system_b`, `ro.boot.verifiedbootstate=green`,
`ro.boot.flash.locked=1`, `ro.oem_unlock_supported=1`,
`ro.boot.hypervisor.vm.supported=0` via live CPUID SVM probing — confirmed
hardware-disabled on `CUH-1115A` `DG1002FGF84HT` even with `MSR 0xc0011005`
bit 34 = 1 and `MSR 0xc0010114` `SVMDIS=0`). `update_engine` streamed all
1,946 payload operations (`boot_b`, `init_boot_b`, `recovery_b`, `system_b`,
`vbmeta_b`), verified all 5 partition hashes + `otacerts.zip`, marked slot `_b`
active, and `update_verifier` marked slot `_b` successful (`b_succ=1`) at
`sys.boot_completed=1` (28 s boot). Mesa RADV **ASTC → BC3** hardware-compressed
transcoding (`mesa3d-radv-astc-bc3.patch`, `vulkan.radeon.so` SHA-256
`842103e31f5602a9a17bffdc0bdecf0113150f6af102b17be9a06c8c2649542b`) is live on
slot `_b`.

Rebooting and A/B OTA transitions are exclusively kexec-based
([OTA & Bootloader architecture](OTA-AND-BOOTLOADER.md),
[reboot path](BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux)). On live hardware
testing of `adb reboot bootloader` with kernel `#23`, Android `init` wrote
`bootonce-bootloader` to `misc`, `ps4-abl-kexec` verified AVB (`slot _a recovery: OK`)
and loaded the target kernel+ramdisk cleanly (`exited with status 0`), and the
kernel entered `ps4: restart: executing the kernel ps4-abl loaded`, before
powering off after `Synchronizing SCSI cache`. Kernel `#24`
([android-mainline-7.3.0-ps4-kexec-reliability.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-reliability.patch))
fixes all six root-caused handoff defects and is now flashed and boot-validated;
live kexec transition matrix testing on `#24` is the next physical check.

| Status | What |
| --- | --- |
| Physically validated on PS4 Fat (CUH-1115A, Aeolia) | `ps4-abl 2.0` payload with dynamic CPUID `SVM` detection (`androidboot.hypervisor.vm.supported=0` on 28nm Aeolia where AMD-V is silicon-fused off, `1` on Baikal/Slim); kernel `#24` Android 17 boot (`SELinux=Enforcing`, `dm-verity` verified, `slot=_a`, `verifiedbootstate=green`, `flash.locked=1`, 0 `bootanim` AVCs); `IBootControl` + `update_verifier` slot `_a` success marking; `IOemLock` + `OemLockService` + `PersistentDataBlockService`; `update_engine` + `Ps4SystemUpdater` (`u:r:ps4_updater_app:s0`, priority 100 over GMS, Internet Archive `@android-ota-updates` endpoint); `IDrmFactory/clearkey`; HDMI screen recording (`debug.stagefright.c2inputsurface=-1`, `1920x1080` AVC MP4); Mesa RADV exact 3,072 MiB `DEVICE_LOCAL` VRAM heap (`mesa3d-ps4-radv-vram-heap.patch`, zero leak on 40-iter `x86_64` & ARM64 Vulkan probes); Mesa RadeonSI `si_utrace_fini` / `u_trace_fini` NULL-deref fix (`mesa3d-radeonsi-utrace-fini-null.patch`, `libgallium_dri.so` live); Berberis `libberberis_proxy_libvulkan.so` NULL out-struct guard (`berberis-vulkan-nullable-holder.patch`) + quiet hot-path logging (`openbook_bridge_check` 4/4 PASS); Berberis ARM64 non-FMA3 (`!host_platform::kHasFMA`) JIT (`libberberis_arm64.so` live, zero FMA3 `0x1f......` JIT breaks); `ps4-abl-kexec` shutdown AVB verification + `kexec_file_load` + `frp_persist` AVC removal (`0e905c04...` live); `vendor_mesa_prop` + `vold` `super_block_device` SELinux cleanup |
| Built & host-tested (pending live `#24` kexec run) | Kernel `#24` Linux→Linux `kexec` handoff fixes (patch 14: `< 0x7efe8000` low-RAM kexec cap, early GPU IH/CP/RLC/MEC/SDMA halt + `0x30005` GRBM reset before `disable_iommus()`, preserved PCI Bus Master on `00:00.*`/`00:01.*`/`00:14.{4,6}`, `sky2` D0 retention, Aeolia/Baikal HPET shutdown, drained ICC LED reply) |
| Open hardware validation | Full live `kexec` transition matrix (`System ↔ Bootloader ↔ FastbootD ↔ Recovery ↔ Rescue`) on kernel `#24` (CUH-1115A), end-to-end live A/B OTA slot `_a → _b → _a` reboot, and PS4 Slim (`CUH-2215B` Baikal) hardware validation |

| Artifact (verified on live PS4 Fat slot `_b` via Internet Archive OTA `ps4-android17-ota`) | SHA-256 |
| --- | --- |
| Linux `7.3.0-ps4-boot-test+` `#28` `bzImage` (patches 1-15; live on slot `_b`) | `35d41ccc670c2e846ccb210896f046c524bf1e9990ae215ce8ab935e3ead7593` |
| `vulkan.radeon.so` (Mesa RADV ASTC→BC3 4x VRAM patch; live on slot `_b`) | `842103e31f5602a9a17bffdc0bdecf0113150f6af102b17be9a06c8c2649542b` |
| `boot_b` (`boot.img`, 128 MiB v4 + AVB hash footer; OTA slot `_b`) | `8a308ab47d2fdbc7bfd1376bfdcedf4532736b2078ae5ae22ab28fc7dfcad3de` |
| `vbmeta_b` (`vbmeta.img`, SHA256_RSA4096; OTA slot `_b`) | `c2b809255c39e10883ef30022108508cf7b0315866259921a7534b7dc26cb740` |
| `system_b` (`system.img`, 3.7 GiB EROFS + AVB hashtree; OTA slot `_b`) | `c683ebc1531e707cd541361b3eab50117c491643da60e4a5a14c494d38b369f8` |
| `init_boot_b` (`init_boot.img`, 16 MiB; OTA slot `_b`) | `4f1ab02dfc196f5d35edfdb1db3fcf459b0d0fb530d70acc3bd3eabe01022b05` |
| `recovery_b` (`recovery.img`, 32 MiB; OTA slot `_b`) | `91a05f704de59c39ca18f7a2daacc4f2044b28c81873b7c24dfd4daa735915d3` |
| Linux `7.3.0-ps4-boot-test+` `#24` `bzImage` (patches 1-14; superseded) | `a675a50f613edb83704eb66f1e3455869ecb9cd32c28bda075a1f6c1c878065b` |

### Changes since the December 24 checkpoint

- **Boot loop fixed**: Ruby's `DisplayCaptureService` shares `android.uid.system`
  and must carry the platform signature;
  [stage_ruby_apps.py](../tools/stage_ruby_apps.py) re-signs apps in a platform
  shared user with the platform key.
- **Complete kexec bootloader, Recovery, Fastboot/FastbootD, OEM unlock, and A/B OTA**
  ([OTA-AND-BOOTLOADER.md](OTA-AND-BOOTLOADER.md)):
  - `ps4-abl 2.0` ([device/sony/ps4/ps4-abl](../device/sony/ps4/ps4-abl), synced by
    [sync_ps4_abl.py](../tools/sync_ps4_abl.py)) with Linux-hosted HDMI OEM
    bootloader UI & TCP 5554 Fastboot (`ps4-abl-bootloader`, `is-userspace=no`),
    FRP SHA-256 OEM unlock enforcement, locked AVB pre-relock verification,
    `fastboot boot`, snapshot-merge safety guard, `boot-rescue` (`init` patch
    [init-reboot-rescue-target.patch](../patches/android17/init-reboot-rescue-target.patch)),
    and persistent `misc` diagnostics (`PDLG`).
  - Native Android 17 A/B OTA (`AB_OTA_UPDATER := true` over `boot`, `init_boot`,
    `recovery`, `system`, `vbmeta`), `com.android.hardware.boot` +
    `android.hardware.boot-service.default_recovery`, `update_engine`,
    `update_engine_sideload`, `update_verifier` (on `sys.boot_completed=1`),
    `bootctl`, `android.hardware.oemlock-service.ps4` ([hardware/ps4/oemlock](../hardware/ps4/oemlock)),
    and `Ps4SystemUpdater` ([device/sony/ps4/updater](../device/sony/ps4/updater))
    targeting Internet Archive (`@android-ota-updates`) with Google Drive fallback.
  - Kernel patches 13–14
    ([android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch),
    [android-mainline-7.3.0-ps4-kexec-reliability.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-reliability.patch))
    for PS4 Slim (Baikal) kexec MSI/bus-master shutdown and full Aeolia/Baikal
    Linux→Linux kexec handoff hardening (`#24`).
  - Live QA graphics & native-bridge fixes (`#24` system image): Mesa RADV exact
    3,072 MiB VRAM heap, Mesa RadeonSI `u_trace_fini` NULL-deref fix, Berberis
    nullable Vulkan holder guard + non-FMA3 Jaguar ARM64 JIT, and `ps4-abl-kexec`
    `frp_persist` / `bootanim` SELinux cleanup.
  - Official AOSP release/signing tooling ([tools/release](../tools/release)) and
    automated qualification tests (`test_boot_transitions.py`, `test_ota_lifecycle.py`,
    `test_release_pipeline.py`).
- **ClearKey AIDL DRM** ([DRM-INTEGRATION.md](DRM-INTEGRATION.md)): added
  `android.hardware.drm-service.clearkey`, `sepolicy/hal_drm_clearkey.te`, and
  [tools/check_drm.sh](../tools/check_drm.sh).

### Next physical checks

1. Start R5 with kernel `#35` on the Aeolia console with netconsole running and
   follow the hardware acceptance steps in [WIFI-BRINGUP.md](WIFI-BRINGUP.md#hardware-acceptance).
2. After flashing the full-disk raw image, verify Android reaches the desktop
   and capture boot logs on Aeolia and Belize B0 (`0x20200`). Start UDP 6666
   netconsole before connecting ADB and keep both active together. Record
   `boot_id`, slot, verified boot state, update services, and shutdown AVCs.
3. On the exact raw-flashed candidate, run the live `kexec` matrix:
   `System → Bootloader (is-userspace=no, TCP 5554) → FastbootD
   (is-userspace=yes, TCP 5554) → Recovery (ADB 5555) → Rescue → System`.
   Verify `boot_id`, LED blue+white→white handoff, `ro.boot.bootreason`, and
   zero `ps4_abl` shutdown AVCs. Repeat the matrix and dynamic SVM
   (`vm.supported=1`) checks on PS4 Slim (`CUH-2215B`, Baikal).
4. After the raw-flashed baseline passes post-install checks, test a separate
   compatible follow-on A/B OTA (`slot _a → _b → _a`) through
   `Ps4SystemUpdater` / `update_engine`; verify kexec reboot, `update_verifier`
   slot marking, and rollback behavior. This qualifies future updates and is
   not the delivery path for the current major modification.

## Universal SSD flashing

This major modification is delivered only as a full-disk raw image flashed to
an SSD; the no-OTA rule is specific to this modification. The Settings updater
remains available for later compatible releases. The image may be transported
as a compressed `.raw.zst` release asset. End users can flash the precompiled,
pre-signed `ps4-android17-cp2a-eng.raw` to any external USB 3.0 SSD (`>= 24 GB`,
512B sectors) on Linux, macOS, or Windows using
[tools/flash_ps4_ssd.py](../tools/flash_ps4_ssd.py), which detects physical drives (hiding OS
and image-host drives), prompts for custom `userdata` capacity (`2 GiB` up to full SSD), and
rewrites CRC32-verified Primary and Backup GPT tables in pure Python.

## Reproducibility & verification

Run from the repository root:

```bash
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
python3 -B -m unittest discover -s tools/tests
```

See [reproduce/README.md](../reproduce/README.md) and
[reproduce/product38/README.md](../reproduce/product38/README.md) for the full
source replay instructions and pinned patch checksums.

[Full history](HISTORY.md) · [Documentation index](README.md)
