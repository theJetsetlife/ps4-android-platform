# PS4 Googlebook architecture

[Product 38](../reproduce/product38/README.md) is the active unified baseline,
combining the [Product 35 source replay](../reproduce/product35/README.md),
[Product 36](../reproduce/product36/README.md), OpenBook Android 17 desktop
integration ([OPENBOOK-7.3-INTEGRATION.md](OPENBOOK-7.3-INTEGRATION.md)),
Linux `7.3.0` PS4 kernel, Digitalis ARM64 native bridge, Mesa3D Sea Islands
(Liverpool GCN2) fixes, audio/media SELinux MLS rules, and default-enabled AVF
Linux Terminal. The Android and kernel checkouts live separately.
See the [desktop audit](RUBY-DESKTOP.md#product-38-desktop-login-drag-and-drop-and-arm64-updates)
for how WindowManager, SystemUI, and Quickstep interact on PS4.

## Product and source boundaries

| Area | Current implementation | Boundary and status |
| --- | --- | --- |
| Android product | `device/sony/ps4/AndroidProducts.mk`, `BoardConfig.mk`, `ps4_android.mk`, and `device/sony/ps4/desktop/` define `ps4_android-cp2a-eng`, x86-64 + `arm64-v8a` (Digitalis), and fused OpenBook + Ruby desktop inheritance. Boot, init-boot, vbmeta, super, and EROFS system images build with AVB/dm-verity active (`Flags: 0`). | Product 38 adds `config_isMainUserPermanentAdmin=true` for clean-boot Setup Wizard, `DragEvent.getInputSource()`, and full Ruby `IDesktopMode` codes 13–20. See the [current checkpoint](HANDOFF.md#current-checkpoint). |
| Kernel and boot | `BoardConfig.mk` sets `TARGET_NO_KERNEL := false`, `TARGET_NO_BOOTLOADER := true`, and `androidboot.hypervisor.vm.supported=1`. Product 38 packages Linux `7.3.0-mainline-ps4-boot-test+` (`#56`) in `device/sony/ps4/kernel/prebuilt-7.3/bzImage` with full config in `ps4-mainline-7.3.config` and the [patch series](../patches/kernel/README.md) (34 patches for `#58`). ACK 6.18.21 remains available for historical Product 35–37 replays. | Linux `7.3.0` with SAMU/JailStation CCP, 7.3.4 GPU backports, HDMI IEC958 unmute, and KVM/vsock is physically boot-validated on PS4 Slim (Baikal). `bzImage #14` adds the MN864729 HDMI line-0 VSYNC resync. |
| Native fences and scanout | PS4 helpers import single-plane linear minigbm buffers, try direct DRM framebuffer registration, and use a conversion fallback when unsupported. | Physically validated at 1920 × 1080 @ 60 Hz on PS4 Slim with smooth 3D rendering. `bzImage #14` fixes the intermittent 1-line vertical wrap (`y=1079` -> `y=0`) across modesets. |
| Composer and Android display | The AIDL Composer3 V5 service handles client targets, hotplug, inherited CRTC reset, and DRM teardown. | Physically validated on PS4 Slim through desktop, Chrome, and 3D Play Store apps. |
| RadeonSI and RADV | Soong builds platform dependencies; Meson + NDK r30 build the five Mesa libraries with `ps4-mesa-android17-875160.patch` plus `mesa3d-ps4-liverpool-gcn2-fixes.patch` (128 KiB/TCC L2 cache, 14-bit SDMA 2.0 limits, 2-SE VGT workarounds). | Physically validated on PS4 Slim (`0x1002:0x9923` Liverpool) running 3D Play Store apps smoothly. `ps4_core_hardware.xml` declares Vulkan 1.3 / Level 1 / Compute 0 and OpenGL ES AEP. |
| DRM and memory | Android's libdrm, minigbm, and Mesa provide graphics allocation and DRM/KMS scanout using linear buffers. | Physically validated on PS4 Slim; modifier and long-duration stress benchmarks remain ongoing. |
| AOSP framework and services | The product inherits Android desktop, OpenBook release/aconfig flags, and system product definitions. HAL contracts come from Android 17 AIDL interfaces in the separate AOSP tree. | Only minimal, pinned patches live in `patches/android17/`. Preserve desktop behavior and verify interfaces against Android 17 source. |
| SELinux and VINTF | Device manifest targets FCM 202604. `sepolicy/` and `sepolicy_private/ps4_memfd_mls.te` enforce SELinux (`Enforcing`) and grant `mlstrustedobject` / `audioserver_tmpfs` rules under `sys.use_memfd=true`. | Passed `sepolicy_neverallows`, `apex_sepolicy_tests`, and physical Enforcing boots with zero app audio/media/GPU `getattr` denials. `SoundPool` and `crosvm_vu_snd` rules added in Product 38. |
| Audio | Vendor AIDL audio APEX + HDA ATI HDMI (`1002:9921`, card 0 PCM 3) with kernel IEC958 unmute and `sys.use_memfd=true` MLS policy. | App audio and `mediaswcodec` MLS denials resolved (0 denials) on PS4 Slim; `system_server` `SoundPool` and `crosvm_vu_snd` rules built for next console check. |
| Power and status bar | PS4 health extends Android 17 `Health::UpdateHealthInfo` (AC online, level 100) with batteryless Compose patch and OpenBook SystemUI overlay. | Physically validated on PS4 Slim. |
| Wi-Fi and Bluetooth | Kernel registers `wlan0` and `hci0`; vendor supplicant and Bluetooth HCI HAL are wired in init and VINTF. | Ethernet validated on PS4 Slim; Wi-Fi association (MT7668 calibration) and Bluetooth pairing remain to be verified. |
| Storage | 14 GiB `super`, 64 MiB `metadata`, 32 GiB `userdata` (with `resize2fs` before late mount), and `zram0` LZ4 swap (`50%`) configured in `fstab.android-desktop` and `init.android-desktop.rc`. On the PS4 Pro, `init.ps4-ddr3.rc` adds 1 GiB of southbridge DDR3 as a second swap device behind zram. | Physically validated on PS4 Slim across clean wipes. |
| Other PS4 devices | External USB UVC camera provider (`device/sony/ps4/desktop/camera/`) with a stand-in camera that is always listed, a message for a missing microphone (`device/sony/ps4/mic-message/`), USB audio policy, and HID keyboard/mouse/controller support. | Keyboard, mouse, and USB camera enumeration observed; end-to-end camera capture and controller testing remain ongoing. |
| CPU and apps | x86-64 Jaguar `btver2` baseline + Digitalis `arm64-v8a` native bridge (`device/sony/ps4/native-bridge/`, `sepolicy/ps4_native_bridge.te`, and 3 ABI/Binder patches). | **Physically validated** on PS4 Slim: Play Store `arm64-v8a` Minecraft Bedrock installed and ran smoothly. 32-bit `armeabi-v7a` is not enabled. |
| VM and terminal | AOSP Android Virtualization Framework (`packages/modules/Virtualization/apex/product_packages.mk`) + `VmTerminalApp` default-enabled (`ps4-terminal-default-enabled.patch`), backed by Linux 7.3 AMD KVM and `vsock`. | **Physically boot-tested** on PS4 Slim: Ferrochrome `x86_64` downloaded and `crosvm` booted; `crosvm_vu_snd` audio SELinux rule and default-enabled manifest built in Product 38. |
| Security and updates | Development AVB signing, `dm-verity` (`Flags: 0`), SELinux `Enforcing`, `ro.adb.secure=1`, and software KeyMint/Gatekeeper. | All security controls preserved; production signing and OTA recovery remain open. |

## Early Android services

First-stage init consumes the ramdisk fstab. After switching root, init reads
the mount actions in `/system/etc/init`. The second copy of the fstab controls
the early mounts and the late userdata mount. The product uses Android's standard PRNG seeder; it has no PS4-specific RNG
service or retry override.

Android's service manager uses vendor service labels for the mapper lookup
and Gatekeeper's shared-secret participant. File labels on the mapper library
alone cannot authorize that lookup. The [boot report](BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts)
connects the individual failures to crash reports and the matching product.

## Graphics path

Rendering and display have separate responsibilities. RADV provides Vulkan
for the preferred accelerated path. RadeonSI handles GLES through Mesa EGL.
The driver properties select `vulkan.radeon.so` and the Mesa EGL stack.
Android retains its normal renderer selection.

| Handoff | What crosses it | What to check |
| --- | --- | --- |
| App to SurfaceFlinger | Buffers through BufferQueue, backed by the minigbm allocator and mapper | Import compatibility, format, stride, lifetime and fences |
| SurfaceFlinger to PS4 Composer3 | A client target with a slot and acquire fence | Preserve the target while a flip is pending and retire displaced slots after completion |
| Composer3 to DRM/KMS | A DMA-BUF-backed framebuffer for the HDMI mode | Linear layout, matching dimensions, page-flip cookie or synchronous modeset result |
| DRM/KMS to the sink | A selected timing and scanout buffer | Connector state, link stability, disconnect and rediscovery on each family |

Read the [display integration guide](DISPLAY-INTEGRATION.md) before changing
ownership or recovery. A legacy page-flip event does not supply an Android
sync-file present fence. The build disables Mesa GBM. The current PS4 path
accepts single-plane linear buffers.

The framework HIDL allocator added for the frozen framework matrix provides
ashmem. Graphics allocation continues through the AIDL minigbm service and
the stable mapper. The base device manifest sets the compatibility level.
Each installed graphics service or mapper supplies its own declaration.

Treat the layers independently:

1. Kernel device registration, memory, connectors, modes, interrupts and synchronization.
2. Native allocator, Mesa initialization, EGL/GLES/Vulkan, buffer import, formats, modifiers and fences.
3. Android allocator, Composer, SurfaceFlinger, BufferQueue and frame presentation.
4. Desktop shell, launcher, input, applications and sustained use.

The Orbis-oriented Mesa notes at [orbis-ports/ps4-mesa-docs](https://github.com/orbis-ports/ps4-mesa-docs) inform PS4 hardware research. Their Orbis winsys and VideoOut interfaces are not Linux DRM implementations. Verify all hardware family, PCI ID, memory and display assumptions against the selected Linux kernel and Android source.

## Build and test workflow

- Select `ps4_android-cp2a-eng` in the Android 17 source tree.
- Use the installed Android CLI for environment discovery, such as `android info` and `android sdk list`. This repository uses Soong and Meson rather than a Gradle project. Use Soong for native AOSP modules and the Mesa script for its cross build.
- The user-level AOSP RAG MCP is registered at `https://aosp-rag.lightrion.com/mcp/`. Authenticated Android 17 r1 source and version-diff queries were verified. Its credential is held in the private Codex config and must stay out of this repository.
- Build focused modules with `m <module>`, with `OUT_DIR` set as in the [output mapping](../BUILDING.md#output-directory-for-every-build). Never build into the checkout's default `out`, which links to legacy BOOT28 output. Relevant modules include `libps4_fences`, `libps4_scanout`, `libps4_composer_target` and `android.hardware.graphics.composer3-service.ps4`.
- Keep output checks in the owning build system. Never edit generated `out/` files to force a passing build.
- Physical deployment and testing require separate explicit authorization. This standing policy does not authorize a PS4 test, flash, repartition or storage erase. After authorization, keep initial bring-up limited to the startup-menu milestone; full desktop validation is a later stage. QEMU is authorized as focused secondary verification and cannot establish physical PS4 compatibility.

## Status vocabulary

Use **implemented** for source present, **built** for the exact target and revision that completed, **boot-tested** for a recorded boot, **virtually validated** for emulator results, **physically validated** only for PS4 hardware results, and **measured** only when a reproducible metric was collected. Code presence or a host mock test is not runtime validation.

## Legacy implementation and Ruby compatibility

The canonical device tree is a smaller active integration layer, not evidence that earlier platform work is obsolete. The legacy BOOT28 repository contains kernel source locks, PS4 kernel changes, boot reports, Ruby desktop product integration and hardware-specific service evidence. Review those sources at a pinned legacy commit before implementing related features; do not copy them without checking their dependencies and fit with this product.

Googlebook Ruby Desktop remains a required compatibility input. The [Ruby desktop integration](RUBY-DESKTOP.md) selects four byte-pinned APKs and a launcher overlay when staged. The full donor service graph, user provisioning, permissions and runtime behavior remain open. Preserve the desktop, GMS/Chrome, service contracts and native bridge while adapting hardware-specific dependencies with source evidence. This repository is public (Ruby and proprietary assets are permitted); keep personal data and private signing material strictly local.

The legacy cleanroom HEAD reviewed on 2026-12-15 is cf5b843aa2cf809fde5f481b46f80a1c175fde3d. Its README identifies Android common 6.18.21 as the active kernel line and says the 7.3.0 rebase was not adopted. The 6.18.21 source lock pins base 3938c8d97142d5cf31543aa96f864a2cf832dda0 and tag android17-6.18-2026-06_r52. A separate 7.3.0 experiment uses base f560422e05b78b2bd66b55ff70e3a4de104e0c65 and a distinct patch series. Its 2026-12-13 report says Android init ran, but does not establish the startup menu, boot completion, SurfaceFlinger presentation or physical HDMI output. The user confirms the external loader can run either kernel version; the legacy assembler's 7.3.0 version guard is not a loader restriction. Kernel tracks and their patches remain separate, and neither fact proves Android's current image, ramdisk or system mount path boots.

The latest legacy README reports 6.18.21 boots reaching SurfaceFlinger, boot animation and system_server on PS4 hardware. The supporting raw captures and candidate inputs are outside the canonical repository and have not been independently matched here to a canonical-product image hash. Product 27 has since reached Android boot completion and Ruby setup, but not a usable desktop. Treat the legacy report as historical evidence, not validation of the current image.

The legacy Mesa 26.3.1 patches identify PS4 Starsha/Starsha Pro revisions as Liverpool/Gladius GFX7 and include a RadeonSI unaligned vertex-fetch workaround; verify board-specific identity and patch applicability before reuse. The local Android source manifest pins `external/mesa3d` to AOSP commit `875160ed32cc5bc32777fa04870a0a57ed38c987` on `android17-release`. The checkout has that HEAD and the [pinned graphics overlays](../hardware/ps4/graphics/mesa/patches/README.md). The Mesa script checks the manifest Git revision, effective project pins and exact source overlays, then records their identities and the effective strict setting in `$OUT_DIR/ps4-mesa/configuration.json`. Other AOSP projects and toolchains require separate verification.

At that Mesa snapshot, `docs/drivers/radv.rst` says GFX6/GFX7 support Vulkan 1.3 and GFX8+ support 1.4. `radv_physical_device.c` reports 1.3 for pre-GFX8 outside strict mode; `radv_instance.h` caps strict builds at 1.1. The `android-strict` Meson option defaults to true for a fresh configure. The canonical script explicitly requests strict mode for fresh and reused configurations and checks Meson introspection before compilation. GFX6 compute queues are disabled in RADV because of a possible hang. Android 17's AOSP loader exposes FIFO-latest-ready, present-id2 and present-wait2 behind `gpu.present_mode_fifo_latest_ready_ext2`, `gpu.present_id2_khr` and `gpu.vk_khr_present_wait2_gpu` flags; RADV provides the latter two when WSI is compiled. In `build/release` at `c85f4aebe46714235599a9bd6430a0fe30c6e8d5`, `aconfig/cp2a/com.android.graphics.libvulkan.flags/` sets all three to ENABLED and READ_ONLY. The loader checks are in `frameworks/native` at `ae266dcb706d083868578cfedce381ef44488a07`, `vulkan/libvulkan/driver.cpp`. The product8 staged `system/etc/aconfig_flags.pb` independently reported all three enabled and read-only using the product host `aconfig dump-cache`. Check the packaged cache and runtime extension enumeration separately. RADV's AHardwareBuffer implementation is compiled for Android API 26+ but source comments require kernel support for usable exposure. The canonical product packages the `vulkan.radeon` ICD but its PS4 device files do not declare a Vulkan version/level XML or select HWUI/SurfaceFlinger Vulkan. Target PCI/family mapping, PS4 kernel/amdgpu interfaces, external-memory/fence interoperability and runtime feature reports remain unverified.

Android 17 r1 HWUI can select `skiavk`; SurfaceFlinger's normal selection path can choose Skia's Vulkan Ganesh/Graphite RenderEngine only when its feature gate and `RenderEngine::canSupport(Vk)` permit it, otherwise it selects GL. Explicit `debug.renderengine.backend=skiavk[threaded]` overrides that fallback. These source-supported paths have not been enabled in the product. Android 17 CDD §7.1.4.2 requires truthful feature/version reporting, Vulkan 1.1 API behavior, required presentation extensions (including `VK_EXT_present_mode_fifo_latest_ready` and `VK_KHR_present_wait2`), Android buffer/fence interop when declaring Vulkan 1.1+, and the reported dEQP level. AOSP's Vulkan loader implements FIFO-latest-ready behind an aconfig flag; verify that flag and the other loader/driver contracts in the product. AOSP's [Vulkan implementation guidance](https://source.android.com/docs/core/graphics/implement-vulkan) says 64-bit, non-low-memory devices launching with Android 16+ must support 1.4; the [Android 17 CDD](https://source.android.com/docs/compatibility/17/android-17-cdd#vulkan) separately specifies its normative requirements. The inspected RADV source's GFX6/7 ceiling of 1.3 leaves a 1.4 guidance gap for those GPU generations. Pin the Mesa build input, verify PS4-specific GPU identity and the complete API/extension set, then benchmark CPU use, copies, synchronization, frame pacing and memory. Keep Composer3, DRM/KMS and minigbm as the buffer/display contract.

See the [legacy tool inventory](LEGACY-TOOL-INVENTORY.md) for candidate dispositions and [boot integration workflow](BOOT-INTEGRATION.md) for separate Kbuild and Android image-packaging requirements.

The local Android 17 r1 Cuttlefish source shows a kernel packaging pattern using a kernel path copied into boot input and explicit boot-header configuration. It is a reference only. The PS4 kernel output, loader input format, partition layout and verified-boot requirements must be established for this product. The AOSP RAG MCP failed DNS on the initial review, then became reachable during follow-up; it confirms Android 17 r1 is indexed and surfaces a 6.6 x86_64 kernel-config reference, not a 6.18.21 policy. The local Cuttlefish and Soong checkouts also contain uncommitted modifications, so their current content must not be called pristine upstream.
