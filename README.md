# PS4 Android Platform

We're bringing Android 17 to the original PlayStation 4, Slim and Pro as a
native x86-64 desktop. The first goal is to reach the Android startup menu.
From there, the plan is Googlebook Ruby setup and login, a launcher, keyboard
and mouse support, a terminal and a Linux VM.

## Where the project stands

**19 December 2026** · Android now boots to completion on a Baikal console.
`sys.boot_completed` is set at 143 seconds, the first time the system has
reached it, and the system then ran for about ten minutes without a crash until
it was shut down: no process kill, fatal signal, panic or Watchdog in that
window. The display runs at 12 frames a second, up from under 4. The startup
menu is not reached yet: the screen is black because the setup wizard crashes
on startup.

The earlier restart loop came from four mismatches between Java classes and
their native graphics code, all fixed and confirmed on the console. Four more
faults surfaced behind them, each read from a crash report or a dropbox entry
on the drive, and all four are now fixed and confirmed on hardware:

1. No health service, which made `system_server` exit at about two minutes.
2. A graphics format Skia cannot import, which made SurfaceFlinger abort every
   five seconds.
3. No power service, which made `HintManagerService` throw a null pointer at
   133 seconds.
4. No precompiled code. The `eng` build defaults turn dexpreopt off, so the
   framework ran interpreted and the framework Watchdog killed `system_server`
   at 296 seconds. Compiling the system server's code in full carried the boot
   past the permission work that had been killing it.

### The display no longer converts every frame

The console had been copying and recolouring each frame in software, which held
the display to 3.7 frames a second. The hardware had never refused anything: the
PS4's display engine can swap the red and blue channels during scanout at no
cost, but the kernel was not advertising those formats on its primary plane, so
Android's buffer was rejected and the copy stood in.

The code for this already existed in the kernel tree and had never been compiled
into a shipped kernel. Separately, the composer sent every affected buffer
straight to the converter without ever asking the kernel whether it could display
it directly. Both halves were needed; neither works alone. The flip interval fell
from 267 ms to 83.5 ms.

That is an improvement, not a finish. 83.5 ms is almost exactly five display
refreshes at 60 Hz, so frames are still waiting on something; about another
fivefold gain is available before a frame lands on every refresh.

### What is blocking the desktop

The screen is black after the boot animation ends. The setup wizard is the
focused activity but draws nothing, because it crash-loops on a null pointer in
the framework's bitmap code: a shared-memory bitmap copy fails, returns nothing,
and the result is used without being checked. Why that copy fails on this device
is the next thing to find out.

One known gap remains: the `eng` variant ships the debug ART runtime, which the
product cannot override. A `userdebug` build is the clean remedy.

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
and SELinux checks passed, along with the host tests. The test drive passed
readback after each update, and the console now boots from it to completion.

Diagnosis no longer depends on reading crash reports from the drive between
boots. ADB now answers over the network on a booted console, so logs, crash
reports and screen captures can be read live while it runs. This is how the
black screen above was traced to the setup wizard.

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
