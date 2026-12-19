# PS4 Android Platform

We're bringing Android 17 to the original PlayStation 4, Slim and Pro as a
native x86-64 desktop. The first goal is to reach the Android startup menu.
From there, the plan is Googlebook Ruby setup and login, a launcher, keyboard
and mouse support, a terminal and a Linux VM.

## Where the project stands

**18 December 2026** · Physical tests on a Baikal console reach Android
userspace every time. The kernel starts, Android mounts the verified system
image and the external SSD's data partitions, and the graphics services start
and stay up. The console holds the same kernel for as long as we leave it
running while Android restarts one process about every 39 seconds. We have
not reached the startup menu on this Android 17 build yet.

The restart has one cause with four instances. Android's app process launcher
connects each Java class to its native graphics code at startup, and the
runtime aborts the whole process when the two halves disagree about a
method's name or its arguments. Four such disagreements have been found, each
confirmed from a crash report on the console rather than inferred:
`Bitmap.nativeSkipFromParcel`, an `ImageDecoder` constructor, the signature
of `ImageDecoder.nDecodeBitmap`, and the signature of
`RenderNode.callPositionChanged2`. All four are fixed.

An earlier version of this section said a source check made this class of
fault unable to reach the console again. That was wrong: two further
instances reached it afterwards, because the check itself had defects. It
read only a class named by a string literal, so the forty-four files that
name their class through a constant went unchecked, and it compared a
method's name without comparing its signature — which is exactly how the
third and fourth instances passed. Both are fixed, along with three narrower
defects, and each fix is covered by a test that fails without it. The check
now reproduces the fourth abort from source alone. A sweep of every
registration table in the graphics, core and media layers — 190 tables —
reports no remaining disagreement.

The images carrying all four fixes are built and written to the test drive.
They have not been tested on hardware yet.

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
| [App launcher](docs/HANDOFF.md#the-fourth-zygote-abort-callpositionchanged2) | Once the three repairs above held, Android's app process launcher aborted every 39 seconds instead. Four times over, a Java class and its native graphics code disagreed about a method's name or arguments, and each disagreement aborted the process that loads the library. | All four now agree. The [source check](tools/check_jni_registration.py) that missed two of them has been repaired and compares names, signatures, constructors and nested classes before a build starts. |

The repaired images built successfully. Android's interface compatibility
and SELinux checks passed, along with 117 host tests. The test drive passed
readback after each update. The next physical test needs to confirm that the
launcher survives startup and that HDMI reaches the startup menu.

Diagnosis no longer depends on reading crash reports from the drive between
boots. adbd runs from about 14 seconds into every boot, but it was
unreachable: the device had no authorised host key, and the network interface
had no address, because Android assigns addresses from a service that lives
inside the process that keeps aborting. The key is installed, and the
diagnostic boot volume now carries a kernel-configured address, so the next
boot can be read live.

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
