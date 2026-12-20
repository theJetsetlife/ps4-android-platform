# PS4 Android Platform

We're bringing Android 17 to the original PlayStation 4, Slim and Pro as a
native x86-64 desktop. The Android startup menu has appeared on Baikal.
The next milestones are Googlebook Ruby setup and login, a launcher, keyboard
and mouse support, a terminal and a Linux VM.

## Where the project stands

**19 December 2026 · Product 27 reached Ruby setup, but not the desktop.**
Android reported `sys.boot_completed=1` at 149 seconds and drew the 1920×1080
“Hi there” screen. Setup did not finish and the launcher did not reach a
working desktop.

Product 28 lost HDMI signal during the first boot attempt. The receiver saw
no kernel messages. The SSD now carries a [diagnostic kernel](docs/HANDOFF.md#product-28-diagnostic)
that schedules AMDGPU registration after netconsole.

Offline DropBox reports identify two repeated Java crash signatures:
SetupWizard called a null `WifiManager`, and the Ruby taskbar requested missing framework resource
`0x010501d5`. The product now declares Android Wi-Fi and Bluetooth features,
selects their AOSP services, and supplies the missing 2 dp taskbar dimension.
The incremental `droid` build completed in 56m59s (2,408 Ninja steps). The
final image-target pass then completed in 13m12s overall; its Ninja phase took
3m01s and ran 31 incremental actions. It packaged the scaled Ruby Googlebook
boot animation and regenerated `system.img`, `vbmeta.img` and `super.img`. The
packed-product verifier passed, as did all 121 host tests with the pinned
kernel source and product output configured. These checks qualify the build
contents, not deployment or hardware behavior. See the
[current handoff](docs/HANDOFF.md#current-checkpoint).

Product 27 also carried a prohibited PS4 SAMU probe. Its VMID 15 GPU fault
records that probe's activity, not a hardware defect or proof that SAMU works
under Linux. The no-SAMU patch has now built successfully against ACK 6.18.21;
the resolved config and linked kernel contain none of the removed PS4 SAMU,
TRNG or CCP symbols. The completed Android image uses that kernel.

Wi-Fi still lacks the board-specific MT7668 NVRAM record. Read-only inspection
of the SSD's ext4 userdata confirms `/nvram` is absent; the driver requires a
512-byte `WIFI_CFG_PARAM_STRUCT` at `/data/nvram/APCFG/APRDEB/WIFI`. The
Android service fix should make `WifiManager` available to SetupWizard, but
it cannot supply the missing calibration data; scanning and connecting remain
unverified.
The previous boot did register Bluetooth `hci0`, and Android 17's default HCI
service supports the Linux HCI socket path. Bluetooth still needs a fresh
hardware test. The status bar exclusion for the battery icon is in the product
overlay; verify it in the newly built APK and after a clean first boot.
The SSD's secure settings XML has no `icon_blacklist` entry, so AOSP's
default exclusion should apply. The source configuration and stored settings
do not explain the earlier question-mark icon; its exact UI source remains
unresolved until the clean boot can be inspected.

ADB was working over Ethernet while SetupWizard reported a slow connection.
That is not an ADB authorization failure. Local ADB reachability does not
prove Android received a default route and working DNS or passed its Internet
validation. Product 27's retained capture lacks DHCP and ConnectivityService
state, so the next boot will record those before any Ethernet change is made.

One SystemUI startup ANR appears in Product 27 DropBox at 171 seconds, during
heavy boot CPU load. It did not repeat in the retained reports. Product 27 has
no native tombstone; the earlier Boot 25 `libhwui` bitmap crash was fixed in
Product 26. AudioServer's earlier crashes came from missing AIDL audio
services. Product 27 started those services; its final AudioServer `SIGKILL`
was part of an orderly shutdown, not a crash. HDMI audio playback remains
untested. All 121 host tests pass when the separately pinned kernel source tree
and built product output are supplied. The completed `droid` log contains 1,269 AOSP
API documentation warnings and no PS4-owned compiler warnings. See the
[compiler diagnostics](docs/BUILD-DEPRECATIONS.md) report.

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
The packed image includes it; physical playback still needs to be checked.
The current build also fixes the two app crashes that repeatedly blanked or
restarted the UI. A fresh hardware run must confirm a stable 60 fps desktop.

### What failed on the console

The SSD held 39 crash reports. The first two rows describe all of them.

| Component | What we saw | What changed |
| --- | --- | --- |
| [Display](docs/DISPLAY-INTEGRATION.md) | SurfaceFlinger aborted 20 times because it couldn't load the graphics buffer mapper. | Android now has the service label for `mapper/minigbm` and specific labels for the GPU's PCI information. |
| [Audio](docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts) | AudioServer crashed 19 times when it called a missing audio service. | The product includes Android's AIDL audio and effects services, with a stereo HDMI playback route to test. |
| [Boot services](docs/BOOT-INTEGRATION.md#current-gate-status) | Gatekeeper could not register its shared-secret participant. | Gatekeeper Binder policy was corrected; the standard Android PRNG seeder remains in use. |
| [GPU](docs/PS4-GPU-FIRMWARE.md) | Product 27 logged a VMID 15 fault from its custom SAMU probe. | The no-SAMU ACK kernel patch now builds cleanly. Product 27 is historical and must not be reused. |
| [App launcher](docs/HANDOFF.md#the-fourth-zygote-abort-callpositionchanged2) | Once the three repairs above held, Android's app process launcher aborted every 39 seconds instead. Four times over, a Java class and its native graphics code disagreed about a method's name or arguments, and each disagreement aborted the process that loads the library. | All four now agree. The [source check](tools/check_jni_registration.py) that missed two of them has been repaired and compares names, signatures, constructors and nested classes before a build starts. |

The new image still needs packed-image checks, an SSD update and a physical
boot. While the SSD is on the laptop, ADB and netconsole are unavailable by
design; use the offline reports and source evidence instead.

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
