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
