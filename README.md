# PS4 Android Platform

We're bringing Android 17 to the original PlayStation 4, Slim and Pro as a
native x86-64 desktop. The first goal is to reach the Android startup menu.
From there, the plan is Googlebook Ruby setup and login, a launcher, keyboard
and mouse support, a terminal and a Linux VM.

## Where the project stands

**18 December 2026** · The latest physical test on a Baikal console reached
Android userspace. The kernel started, Android mounted the verified system
image and the external SSD's data partitions, and the graphics services
started. The console stayed in the same kernel for over five minutes while
Android kept restarting one process. We haven't reached the startup menu on
this Android 17 build yet.

That test confirmed the display, audio and boot-service repairs below:
SurfaceFlinger, Gatekeeper and AudioServer each started and stayed up. A
single remaining fault restarted Android about every 39 seconds — the app
process launcher aborted while connecting Java's bitmap class to its native
graphics code, because the two halves disagreed about which methods exist.
Both halves now agree, and a second instance of the same mistake in the
renderer was found and fixed before it could run. A new source check
compares every such connection before a build starts, so this kind of fault
cannot reach the console again. The repaired images are built but not yet
tested on hardware.

An earlier BOOT28 experiment reached a desktop with bugs. This project uses
a separate Android 17 source tree and a rebuilt graphics stack. We're tracking
its progress independently.

[Current build and retest plan](docs/HANDOFF.md#current-checkpoint) · [Build guide](BUILDING.md) · [Architecture](docs/ARCHITECTURE.md) · [Compiler diagnostics](docs/BUILD-DEPRECATIONS.md)

### What failed on the console

The SSD held 39 crash reports. The first two rows describe all of them.

| Component | What we saw | What changed |
| --- | --- | --- |
| [Display](docs/DISPLAY-INTEGRATION.md) | SurfaceFlinger aborted 20 times because it couldn't load the graphics buffer mapper. | Android now has the service label for `mapper/minigbm` and specific labels for the GPU's PCI information. |
| [Audio](docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts) | AudioServer crashed 19 times when it called a missing audio service. | The product includes Android's AIDL audio and effects services, with a stereo HDMI playback route to test. |
| [Boot services](docs/BOOT-INTEGRATION.md#current-gate-status) | Gatekeeper couldn't register a service. The random-number service gave up before PS4 hardware was ready. | The product supplies the missing Binder policy and gives the random-number service time to retry. |
| [GPU](docs/PS4-GPU-FIRMWARE.md) | The kernel logged a GPU memory fault as the PS4 hardware random-number generator came online. | Both captures match the kernel's expected SAMU probe. A log checker flags unexpected faults. The driver still reports them. |
| [App launcher](docs/HANDOFF.md#product-14-the-zygote-abort-on-the-1223-pacific-baikal-boot) | On the next boot the three repairs above held, and Android's app process launcher aborted every 39 seconds instead. Java's bitmap class and its native graphics code disagreed about which methods exist. | Both halves now list the same methods. The renderer had the same mistake and was fixed before it ran. A [source check](tools/check_jni_registration.py) now compares every such connection before a build starts. |

The repaired images built successfully. Android's interface compatibility
and SELinux checks passed, along with 86 host tests and nine graphics tests.
The test SSD passed readback after the update. The next physical test needs
to confirm that these services stay up and HDMI reaches the startup menu.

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

All five Mesa libraries passed Android's ELF checks and matched their
packed copies. Nine host graphics tests passed. The product leaves HWUI and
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
runs `droid` and checks the packed payloads. The first full build took 9h22m.
For changes to an existing build, follow the [incremental image steps](BUILDING.md#incremental-image-build).

## Images and storage

The [private test package](docs/BOOT-INTEGRATION.md#packaging-a-private-test-image)
is a 19,858,980,864-byte raw image. Before a new installation, the host
prepares a disk layout with a 32 GiB userdata partition. Android grows the
small ext4 filesystem before mounting it. Copying the download directly
leaves the partition at 1.75 GiB. Keep existing userdata and metadata
intact when updating an installed SSD.

The engineering image includes private [Ruby Desktop inputs](docs/RUBY-DESKTOP.md),
development signing and software-backed keys. Keep images, proprietary
inputs, diagnostics and keys out of Git. No public installation image has
been qualified.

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
