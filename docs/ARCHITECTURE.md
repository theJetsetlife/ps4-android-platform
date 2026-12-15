# PS4 Googlebook architecture

Last checked 2026-12-15 against this repository's `main` checkout and Android 17 product files. This repository contains the device-specific layer, not the full AOSP source tree.

## Product and source boundaries

| Area | Current implementation | Boundary and status |
| --- | --- | --- |
| Android product | `device/sony/ps4/AndroidProducts.mk`, `BoardConfig.mk` and `ps4_android.mk` define `ps4_android-cp2a-eng`, x86-64 and desktop product inheritance. | Product and component build integration exists. Boot, init-boot, vendor-boot and recovery image generation are disabled. |
| Kernel and boot | `BoardConfig.mk` sets `TARGET_NO_KERNEL := true` and `TARGET_NO_BOOTLOADER := true`. | No PS4 kernel source, kernel configuration, patch set, boot image or device boot integration is present here. Liverpool PCI identity, AMDGPU initialization and kernel display support remain unverified. |
| Native fences and scanout | `hardware/ps4/graphics` provides fence merging, HDMI connector and mode discovery, DRM/KMS presentation, flip event handling, minigbm import and Composer3 client-target helpers. `hardware/ps4/graphics/Android.bp` defines the Soong modules. | Host tests and Android component builds exist for earlier modules. These do not exercise PS4 DRM, display hardware or HDMI link training. |
| Composer and Android display | `hardware/ps4/composer` defines an AIDL Composer3 V5 service, init service declaration and VINTF fragment. Product configuration selects minigbm. | Service scaffolding is present. SurfaceFlinger startup, allocator interoperability, sustained BufferQueue operation and the Android startup menu have not been verified. |
| RadeonSI and RADV | `hardware/ps4/graphics/mesa/build.sh` configures Gallium `radeonsi` and Vulkan `amd` from the Android source tree. The product selects Mesa EGL and the RADV Vulkan HAL. | A prior NDK release build used Mesa's Android stub mapper. It is not platform-qualified. The current mapper5 path has not completed its Android 17 dependency build. A successful compile would still not prove the Linux kernel recognizes the PS4 APU as a supported Southern Islands device. |
| DRM and memory | Android's libdrm, minigbm and Mesa provide intended interfaces. PS4 scanout helpers import minigbm handles and submit KMS buffers. | No PS4 kernel or allocator runtime is in this repository. Buffer modifier, memory-domain, DMA-BUF and synchronization compatibility on Liverpool remain open. |
| AOSP framework and services | The product inherits Android desktop and system product definitions. HAL contracts come from Android AIDL interfaces in the separate AOSP tree. | No Android framework, SurfaceFlinger, SystemUI, launcher or AOSP service source is vendored here. Preserve desktop behavior and verify interfaces against Android 17 source. |
| SELinux and VINTF | `device/sony/ps4/sepolicy` defines the Composer service domain and file labels. `hardware/ps4/composer/composer-service.xml` declares Composer3 V5. | The policy is a small bring-up layer. Validate it against Treble policy and `neverallow` rules. Do not add broad sysfs or proc permissions. |
| Other PS4 devices | No PS4-specific audio, USB, SATA, Wi-Fi, Bluetooth, storage, controller or peripheral implementation is present in this repository snapshot. | Determine whether Android upstream or another maintained repository supplies each component before calling it missing or replacing it. |
| CPU and apps | The product uses an x86-64 baseline. PS4 graphics modules target Jaguar `btver2` and disable AVX2, BMI2 and FMA. | No instruction translator or ARM64 app execution layer is present here. Native x86-64 build support does not establish ARM64 application compatibility. |
| VM and terminal | No PS4 VM or terminal integration module is defined in the local product files. | Use existing Ruby Desktop and platform behavior where present in the wider source tree. Do not replace it without evidence. |
| Security and updates | AOSP provides the platform security framework. | This checkout does not define AVB keys, verified boot, a PS4 recovery path or an update mechanism. Do not weaken platform security as a workaround. |

## Graphics path

The intended path is minigbm allocation and mapper import, Composer3 client-target preparation, PS4 DRM/KMS framebuffer registration, then page flip or synchronous modeset. RadeonSI supplies EGL/GLES rendering and RADV supplies Vulkan. Android's BufferQueue, SurfaceFlinger, the Composer HAL, KMS and the physical HDMI path remain separate interfaces that each need validation.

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
- Build focused modules with `m <module>`. Relevant modules include `libps4_fences`, `libps4_scanout`, `libps4_composer_target` and `android.hardware.graphics.composer3-service.ps4`.
- Keep output checks in the owning build system. Never edit generated `out/` files to force a passing build.
- Runtime testing remains suspended until full integration reaches the Android startup menu. QEMU may be used for a focused verification when useful. It is secondary and cannot establish physical PS4 compatibility.

## Status vocabulary

Use **implemented** for source present, **built** for the exact target and revision that completed, **boot-tested** for a recorded boot, **virtually validated** for emulator results, **physically validated** only for PS4 hardware results, and **measured** only when a reproducible metric was collected. Code presence or a host mock test is not runtime validation.

## Legacy implementation and Ruby compatibility

The canonical device tree is a smaller active integration layer, not evidence that earlier platform work is obsolete. The legacy BOOT28 repository contains kernel source locks, PS4 kernel changes, boot reports, Ruby desktop product integration and hardware-specific service evidence. Review those sources at a pinned legacy commit before implementing related features; do not copy them without checking their dependencies and fit with this product.

Googlebook Ruby Desktop remains a required compatibility input. The current canonical PS4 product does not yet import the legacy Ruby product or donor partitions. This is an open integration gap, not a decision to remove Ruby. Preserve the desktop, GMS/Chrome, service contracts and native bridge while adapting hardware-specific dependencies with source evidence. Keep proprietary donor images and signing material local.

The legacy cleanroom HEAD reviewed on 2026-12-15 is cf5b843aa2cf809fde5f481b46f80a1c175fde3d. Its README identifies Android common 6.18.21 as the active kernel line and says the 7.3.0 rebase was not adopted. The 6.18.21 source lock pins base 3938c8d97142d5cf31543aa96f864a2cf832dda0 and tag android17-6.18-2026-06_r52. A separate 7.3.0 experiment uses base f560422e05b78b2bd66b55ff70e3a4de104e0c65 and a distinct patch series. Its 2026-12-13 report says Android init ran, but does not establish the startup menu, boot completion, SurfaceFlinger presentation or physical HDMI output. These tracks are not interchangeable.

The latest legacy README reports 6.18.21 boots reaching SurfaceFlinger, boot animation and system_server on PS4 hardware. The supporting raw captures and candidate inputs are outside the canonical repository and have not been independently matched here to a canonical-product image hash. Treat that report as important historical evidence to reconcile during migration, not proof that this product boots.

The legacy Mesa 26.3.1 patches identify PS4 Starsha/Starsha Pro revisions as Liverpool/Gladius GFX7 and include a RadeonSI unaligned vertex-fetch workaround. The canonical Mesa builder selects RadeonSI and RADV, but its `external/mesa3d` source revision is not pinned here; the AOSP 17 r1 MCP lookup did not resolve that project. Treat the legacy patch set as a high-priority compatibility reference until the actual Mesa source is pinned and the changes are rebased and validated.

See the [legacy tool inventory](LEGACY-TOOL-INVENTORY.md) for candidate dispositions and [boot integration workflow](BOOT-INTEGRATION.md) for the kernel/Ruby/image generation gates.

The local Android 17 r1 Cuttlefish source shows a kernel packaging pattern using a kernel path copied into boot input and explicit boot-header configuration. It is a reference only. The PS4 kernel output, loader input format, partition layout and verified-boot requirements must be established for this product. The AOSP RAG MCP failed DNS on the initial review, then became reachable during follow-up; it confirms Android 17 r1 is indexed and surfaces a 6.6 x86_64 kernel-config reference, not a 6.18.21 policy. The local Cuttlefish and Soong checkouts also contain uncommitted modifications, so their current content must not be called pristine upstream.
