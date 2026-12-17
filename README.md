# PS4 Android Platform

A native x86-64 Android 17 desktop for the original PlayStation 4, Slim and
Pro. The first hardware milestone is the Android startup menu. The desktop
target includes Googlebook Ruby setup, login, the launcher, keyboard and mouse
input, terminal and Linux VM support.

**Development checkpoint · 17 December 2026**

The Android graphics build passed. All five new Mesa libraries passed
Android’s ELF checks and matched the copies staged for the product.
The full `ps4_android-cp2a-eng` image build is in progress.
**No image has been qualified for deployment or boot-tested on a PS4.**

[Build status and next checks](docs/HANDOFF.md) · [Build guide](BUILDING.md) · [Architecture](docs/ARCHITECTURE.md) · [Compiler diagnostics](docs/BUILD-DEPRECATIONS.md)

## Platform status

| Area | Verified | Open work |
| --- | --- | --- |
| [Graphics](docs/ARCHITECTURE.md#graphics-path) | Mesa, minigbm, the Android Vulkan loader and Composer3 built. All nine host graphics tests passed. | GPU startup, shared buffers, fences, HDMI and sustained display on each console family. |
| [Ruby Desktop](docs/RUBY-DESKTOP.md) | Four signed APKs and the serviceability client JAR match the build 17068098 locks in staging. | Final image bytes, permission grants, Binder services, login and launch. |
| [Kernel and firmware](docs/PS4-GPU-FIRMWARE.md) | The staged kernel matches the selected ACK 6.18.21 build. Its embedded firmware table contains 39 files, including 25 PS4 GPU files. | Firmware selection by board and the Baikal IOMMU detection path. |
| [Boot and system images](docs/BOOT-INTEGRATION.md#current-gate-status) | A scratch build exercised v4 boot containers, EROFS, VINTF, SELinux and init checks with retained inputs. | Fresh outputs, first-stage mounts, loader contract, partition map, AVB and reproducibility. |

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
runs `droid` and checks the packed payloads. Keep images, proprietary
inputs and keys outside Git. Physical deployment and testing require
separate authorization.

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
