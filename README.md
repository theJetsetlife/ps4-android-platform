# PS4 Android Platform

A native x86-64 Android 17 desktop for the original PlayStation 4, Slim and
Pro. The first hardware milestone is the Android startup menu. The desktop
target includes Googlebook Ruby setup, login, the launcher, keyboard and mouse
input, terminal and Linux VM support.

**Development checkpoint · 17 December 2026**

The first full `ps4_android-cp2a-eng` build completed its `droid` target in
9h22m, with 128,793 Ninja actions and exit status 0. A focused image pass is
now building fresh boot, init_boot, system, vbmeta, super and 32 GiB userdata
images from that existing output tree. The first attempt caught an AOSP target
name mismatch before any image action ran; the same tree is resuming with the
corrected target name. The kernel is already built and is not being recompiled.
The new images and a complete disk package still need verification.
**Nothing has been qualified for deployment or boot-tested on a PS4.**

[Build status and next checks](docs/HANDOFF.md) · [Build guide](BUILDING.md) · [Architecture](docs/ARCHITECTURE.md) · [Compiler diagnostics](docs/BUILD-DEPRECATIONS.md)

## Platform status

| Area | Verified | Open work |
| --- | --- | --- |
| [Graphics](docs/ARCHITECTURE.md#graphics-path) | Mesa, minigbm, the Android Vulkan loader and Composer3 built. All nine host graphics tests passed. | GPU startup, shared buffers, fences, HDMI and sustained display on each console family. |
| [Ruby Desktop](docs/RUBY-DESKTOP.md) | Four signed APKs and the serviceability client JAR match the build 17068098 locks in staging. | Final image bytes, permission grants, Binder services, login and launch. |
| [Kernel and firmware](docs/PS4-GPU-FIRMWARE.md) | The staged kernel matches the selected ACK 6.18.21 build. Its embedded firmware table contains 39 files, including 25 PS4 GPU files. The user confirms the external loader can run both 6.18.21 and 7.3.0. | Firmware selection by board, the Baikal IOMMU path and Android's ramdisk, mount and partition handoff. |
| [Boot and system images](docs/BOOT-INTEGRATION.md#current-gate-status) | The `droid` build completed. The focused boot/super/data image pass is in progress with a first-stage fstab, AVB and 32 GiB userdata configured. | Finish and verify the images, confirm loader and partition compatibility, assemble the flash package, then run the authorized startup-menu boot test. |

## Graphics pipeline

**RADV is the primary Vulkan driver.** RadeonSI supplies OpenGL ES through
Mesa EGL. Both paths use minigbm buffers and Android’s display stack.

```text
App rendering       Vulkan → RADV         OpenGL ES → EGL → RadeonSI
                           ↘              ↙
Buffer exchange       BufferQueue • minigbm • synchronization fences
                                  ↓
Composition           SurfaceFlinger → Composer3 client target
                                  ↓
Display               PS4 Composer3 → DRM/KMS → HDMI
```

The product selects the Mesa drivers while leaving Android’s HWUI and
SurfaceFlinger renderer choices in place. Driver loading, hardware buffer
sharing, presentation and conformance need runtime evidence before the
product can advertise Vulkan features or force a renderer.

## Build the Android product

This repository contains the PS4-specific layer. AOSP, the ACK kernel
worktree, the signed Ruby inputs and generated images live separately.

1. [Inspect the active job](BUILDING.md#nvme-resume) before starting Soong.
   Preserve its logs, caches and output directory.
2. [Map the output directory](BUILDING.md#output-directory-for-every-build)
   before `lunch`. On the development host, relative `out-ps4` maps to
   NVMe. The default `out` points to a preserved BOOT28 tree.
3. Follow the [integrated build](BUILDING.md#integrated-product-build) for
   the verified kernel, Ruby inputs and NDK toolchain. After the environment
   is ready, run these commands at the AOSP root inside the mapping.

```sh
lunch ps4_android-cp2a-eng
"$PS4_PLATFORM/tools/build_product.sh"
```

The wrapper checks inputs, builds graphics, validates the five libraries,
runs `droid` and checks the packed payloads. The current image-only pass and
its watch command are recorded in [the handoff](docs/HANDOFF.md). Keep images,
proprietary inputs and keys outside Git. SSD flashing and a physical boot to
the Android startup menu have been authorized for this task; the images still
need to pass the documented pre-flight checks first.

## Display integration reference

See the [display integration guide](docs/DISPLAY-INTEGRATION.md) for
framebuffer lifetime, acquire fences, slot reuse, flip completion and
hotplug recovery. The [overlay notes](hardware/ps4/graphics/mesa/patches/README.md)
record the source pins, output hashes and linear scanout constraints.

## Development references

- [Engineering requirements](requests.md) and [contributor workflow](AGENTS.md)
- [Android 17 patches and compiler candidates](patches/android17/README.md)
- [Legacy BOOT28 inventory](docs/LEGACY-TOOL-INVENTORY.md)
- [Claude session handoff](CLAUDE.md)
