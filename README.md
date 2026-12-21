# PS4 Android Platform

This project brings Android 17 to the original PlayStation 4, Slim and Pro
as a native x86-64 desktop. The target is a usable Googlebook Ruby desktop
with HDMI, a keyboard and mouse, a terminal and Linux VM support.

[Reproduce Product 36](reproduce/product36/README.md) · [Build guide](BUILDING.md) · [Test history](docs/HANDOFF.md) · [Architecture](docs/ARCHITECTURE.md)

## Where the project stands

**Last hardware test · Product 35 on the PS4 Slim.** Android completed boot
in about 99 seconds. Setup flicker cleared. Cycling display power corrected
a vertically wrapped HDMI image. The desktop still looked like a tablet,
and Quickstep captured keyboard focus during setup and in Chrome. Disabling
its interaction service temporarily restored typing.

**Product 36 built and passed image verification.** It addresses display
startup, keyboard focus and Ruby desktop selection. All 136 host tests and
10 graphics tests passed. See the [private image hashes](reproduce/product36/reference-images.json).
Physical confirmation on the Slim is pending. ARM64-only apps remain unsupported.
An [ARM64 Binder exchange](tools/arm64_binder/README.md) passed in a VM.
The native bridge still needs app and hardware testing.

**Product 35 baseline.** Product 34 restored the missing Ruby
animation field, set the HDMI display to freeform and changed AMDGPU to
hold the old framebuffer while the display reports an update pending.
Product 35 adds the navigation surface required by Quickstep, Ruby's
desktop launcher settings and SystemUI desktop controls. The image build,
134 host tests, 10 graphics tests, AVB and packed desktop checks passed.
The [image checksums](reproduce/product35/reference-images.json) identify
the private test build. Verify the taskbar,
drawer, app resizing, Recents, idle/wake and visible display stability
on the console before treating these as working features.

The device presents itself as **PlayStation 4**. The lunch target remains
`ps4_android-cp2a-eng`. The product keeps Camera, Calendar, Contacts, Clock
and the keyboard. It omits cellular provisioning. Ethernet validated and Android reported
AC power without a battery on the Slim. Play Store app compatibility,
Wi-Fi association, Bluetooth pairing, HDMI audio and sustained desktop
performance still need testing.

### The display no longer converts every frame

The console had been copying and recolouring each frame in software, which held
the display to 3.7 frames a second. The hardware had never refused anything: the
PS4's display engine can swap the red and blue channels during scanout at no
cost, but the kernel was not advertising those formats on its primary plane, so
Android's buffer was rejected and the copy stood in.

The code for this already existed in the kernel tree and had never been compiled
into a shipped kernel. Separately, the composer sent every affected buffer
straight to the converter without ever asking the kernel whether it could display
it directly. Both halves were needed. Product 27's long kernel trace records a
16.72 ms median page-flip interval (59.81 Hz) across 58,336 post-boot flips,
with a 17.40 ms p90. That measures scanout cadence, not app-rendered FPS, and
setup is not a desktop benchmark. Android's built-in fallback logo is capped
at 12 fps, so the product now packages Ruby's 60 fps animation instead. The
asset has been scaled proportionally to 841×1080 and centered on a 1920×1080
canvas, leaving narrow black side margins instead of stretching the artwork.
During Product 28’s animation, measured page flips varied from 40 to 58
per second in complete 20-second windows. This does not establish desktop FPS.

### What failed on the console

The SSD held 39 crash reports. The first two rows describe all of them.

| Component | What we saw | What changed |
| --- | --- | --- |
| [Display](docs/DISPLAY-INTEGRATION.md) | SurfaceFlinger aborted 20 times because it couldn't load the graphics buffer mapper. | Android now has the service label for `mapper/minigbm` and specific labels for the GPU's PCI information. |
| [Audio](docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts) | AudioServer crashed 19 times when it called a missing audio service. | The product includes Android's AIDL audio and effects services, with a stereo HDMI playback route to test. |
| [Boot services](docs/BOOT-INTEGRATION.md#current-gate-status) | Gatekeeper could not register its shared-secret participant. | Gatekeeper Binder policy was corrected; the standard Android PRNG seeder remains in use. |
| [GPU](docs/PS4-GPU-FIRMWARE.md) | Product 27 logged a VMID 15 fault from its custom SAMU probe. | The no-SAMU ACK kernel patch now builds cleanly. Product 27 is historical and must not be reused. |
| [App launcher](docs/HANDOFF.md#the-fourth-zygote-abort-callpositionchanged2) | Once the three repairs above held, Android's app process launcher aborted every 39 seconds instead. Four times over, a Java class and its native graphics code disagreed about a method's name or arguments, and each disagreement aborted the process that loads the library. | All four now agree. The [source check](tools/check_jni_registration.py) that missed two of them has been repaired and compares names, signatures, constructors and nested classes before a build starts. |

See the [current handoff](docs/HANDOFF.md#current-checkpoint) for the
next image and physical verification steps.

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
packed copies. Ten host graphics tests passed (including the RGBA scanout converter). The product leaves HWUI and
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
leaves the partition at 1.75 GiB. Development installs initialize the designated Android userdata and
metadata partitions cleanly unless failure analysis requires preservation.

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
