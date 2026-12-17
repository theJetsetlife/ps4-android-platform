# PS4 Android engineering handoff

**Updated:** 2026-12-17
**Canonical checkout:** `/home/majorxghost/ps4-android-platform`
**Branch:** `main`
**Code baseline:** `fcdbe32f8b9ee624add2efdd191e1e6d73235d75`.
The original graphics invocation began at `3a23fbe`. The product changes
below were staged separately. The full AOSP checkout is
`/mnt/boot28/cleanroom/android17-full`.

**First action:** [inspect the NVMe job](../BUILDING.md#nvme-resume).
At 01:11 PST rsync was copying and the user service was waiting. No
compiler was running. Recheck live state before acting. The service
already owns the restart and verification. Do not start a second build.

Read [`requests.md`](../requests.md), [`AGENTS.md`](../AGENTS.md), the relevant skill, and the subsystem notes before continuing. This handoff records verified state; it is not evidence that an unbuilt feature works.

## Current engineering state

- The canonical product target is `ps4_android-cp2a-eng`, based on Android 17 / API 37. The PS4 repository is the platform integration layer; the full AOSP checkout and build outputs are separate.
- The active graphics design retains Composer3, DRM/KMS and minigbm/Android allocation. RADV/Vulkan is the preferred hardware-accelerated rendering path; RadeonSI/OpenGL ES remains the compatibility path. No parallel Vulkan display or allocation architecture is wanted.
- The product packages RADV, but product files reviewed so far do not select Vulkan for HWUI or SurfaceFlinger and do not declare Vulkan feature/version XML. Keep that state until the target GPU identity, Android-required API/extensions, buffer/fence interoperability and conformance are verified.
- The AOSP manifest pins Mesa `external/mesa3d` at `875160ed32cc5bc32777fa04870a0a57ed38c987` (`android17-release`). At that source snapshot, GFX6/GFX7 RADV documents Vulkan 1.3 outside Android strict mode; strict mode caps at 1.1. The build script pins strict mode and checks effective Meson options and mapper 5 source selection. Inspect the actual configuration record for each build. Source capability is not proof of PS4 execution.
- Android 17 loader gates for FIFO-latest-ready, present-id2 and present-wait2 were identified as `gpu.present_mode_fifo_latest_ready_ext2`, `gpu.present_id2_khr` and `gpu.vk_khr_present_wait2_gpu`. The staged cp2a system flag cache reports all three enabled and read-only. The product verifier now checks the packed cache and driver properties. PS4 runtime exposure, kernel support and buffer interoperability remain unverified.
- Runtime Vulkan/GLES behavior, dEQP and physical PS4 tests remain unverified. Do not infer frame pacing, zero-copy behavior or hardware acceleration from source presence.
- Kernel and Android boot packaging remain independent gates. The active product build is now given the compiled ACK 6.18.21 artifact through the verified kernel handoff; the PS4 loader contract and final image acceptance remain unresolved. Linux 7.3 is a separate experiment and must not be merged into that line by assumption. Ruby Desktop does not gate Kbuild or graphics work. Under [requests.md §7](../requests.md#7-kernel-boot-and-cpu-compatibility), Gate 2 uses actual product image builds for verification during integration.

- [Verification-only evidence](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records a historical byte-identical Android v4 pack/unpack test using a K27 kernel. It is not a product image or hardware test and does not supersede the current Gate 2 verification build.
- The legacy ACK patch applies to its pinned 6.18.21 base but produces a tree different from both the clean G02 commit and its dirty working tree. The historical [source reconciliation](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records those differences. The current selected source, untracked firmware and built artifact are recorded in [GPU firmware evidence](PS4-GPU-FIRMWARE.md); preserve them and do not infer equivalence to either historical tree.
- Current ACK 6.18.21 `bzImage` is built with AMDGPU, the firmware loader and 39 embedded files. A read-only `.builtin_fw` comparison matched all payloads against the selected local inputs; 25 are PS4 GPU files. Nine blobs in an alternate local set differ from the embedded input hashes; provenance and applicability are unresolved. Do not replace or combine the sets. [GPU firmware and initialization evidence](PS4-GPU-FIRMWARE.md) records source revisions, paths, artifact checks and remaining hardware work.
- The isolated ACK patch-tree `olddefconfig` trial and corrected fragment checker pass for the candidate only. The external ACK 6.18.21 worktree has since been built as `6.18.21-ps4-boot-test+`; it contains local IOMMU changes and an untracked firmware directory, all of which must be preserved. See the [GPU firmware evidence](PS4-GPU-FIRMWARE.md) for source/output paths and artifact hash. Compilation does not validate IOMMU initialization, DMA isolation, GPU execution or boot compatibility. The product file does not explicitly select a PS4 audio HAL or policy; audio playback remains unverified. An older Android 6.12 reference comparison has 11 diagnostic mismatches; the pinned 6.18 references are empty. ICC access and SELinux still need review.
- Baikal source review exposed an additional isolation gate: in the selected ACK patch tree, `amd_iommu_detect()` bypasses normal detection when `ps4_is_baikal()` is true. If the loader selects `X86_SUBARCH_PS4`, early setup sets that flag before the later IOMMU allocation path. The loader's actual subarchitecture and inherited IOMMU state are unverified. Strict DMA settings and the candidate default-domain patch therefore do not establish IOMMU initialization or translated DMA on Baikal. Trace initialization and resolve this before making a Baikal security or boot compatibility claim; do not substitute identity DMA as a workaround.

The [Ruby compatibility review](RUBY-DESKTOP.md) identifies the four desktop entry APKs, Quickstep callbacks, distinct EC and serviceability parcel layouts and the native bridge profiles. The conditional desktop imports passed host selection and signature checks. Check the staged product graph, permission dependencies and installed bytes before claiming integration.

Android 17's `IComposerCallback.aidl` requires serialized `onHotplugEvent` calls and permits callback reentry. The current Composer registration and event-loop paths can call `deliverHotplug` concurrently after releasing their shared state mutex. This is a source-level contract gap, not evidence that a historical callback storm came from this race. Review a serialized, ordered callback design without holding the display-state mutex over Binder, and validate concurrent registration, disconnect, reentry and shutdown before claiming a fix.

The PS4 EC hardware backing was adapted from legacy BOOT28 commit `729daaf76023b60efe95031fb653ee682917b84e` into `device/sony/ps4/ec`. Its fake-sysfs host test passes, including rejection of out-of-range temperatures and a missing LED brightness node without creating a file. It is a standalone library, not a registered or product-selected service. The legacy Binder server still needs review of VINTF stability, method and parcel behavior, service registration, narrowly scoped SELinux policy, and hardware/units before integration; the Java serviceability parcel is a distinct type. Android 17's stability header warns against manually claiming VINTF stability without equivalent versioned interface checks. No hardware behavior or Ruby runtime is validated by the host test.

## Product build checkpoint

The four staged Ruby 17068098 APKs matched their input lock. The product
also selects the serviceability client JAR and shared-library declaration.
Verify the JAR and all four APKs in the final image. Desktop setup dexpreopt
remains disabled pending an accurate build-time class loader context.
The service implementation and runtime binding remain open.

The [product7 log](BUILD-DEPRECATIONS.md) ended with 18 unresolved imports
in RADV and EGL. Product8 linked against the vendor native-window ABI.
All five staged Mesa binaries passed direct Android ELF checks using the
product graph's inputs. Static export inspection confirmed RADV's `HMI`,
EGL's `eglGetProcAddress` and both GLES entry sets. The integrated Soong
graphics preflight succeeded in 31m11.75s. Product checks remain open.

The [minigbm overlay](../hardware/ps4/graphics/mesa/patches/README.md#minigbm)
reproduces all five files used by product8. The new source check
passed against that checkout separately. The product8 invocation predates the
automatic check. Preserve `dri_gbm.c` and the four tracked modifications.
Expect linear allocation without `libgbm_mesa.so`. No tiled path is claimed.

Product8 passed prerequisites and selected strict Android mode and mapper 5.
The user stopped the HDD `droid` run at 22:14 PST on December 16 to move
outputs to NVMe. Preserve `work/product8.log` and the HDD tree. The first
copy ended before the target directory and kernel arrived. Product9 resumed
the transfer. Check its mirror verification before trusting any copied file.
The [warning candidates](../patches/android17/README.md) remain separate.

The regenerated Kati graph selects Soong's x86-64 `init_first_stage` for
`ramdisk/init`, one of 12 ramdisk inputs. Check the packed archive after
`droid`. The AOSP checkout's local `system/core/init/first_stage_init.cpp`
change adds diagnostics conditional on `/boot28-debug-enable`. That marker
is absent from the inspected rule. The staged kernel matches the [ACK 6.18.21 artifact](PS4-GPU-FIRMWARE.md)
and its resolved configuration passed the PS4 ACK fragment check.

During the graphics preflight the PS4 product makefile was updated for
the queued product build. Its staged SHA-256 is
`c78b7f2637c2fdc113296ddfd075c1f39b5c1999be7d962c4f1c1f750d266c48`.
Isolated Soong product queries kept all 693 package entries and added only
`ro.adb.secure=1` to the queried properties. Android 17's host property
tools and the product8 Soong extra variables confirmed the change.
Verify packed properties and runtime [ADB authentication](BOOT-INTEGRATION.md) separately.

The verification targets are v4 `boot.img`, `init_boot.img` and EROFS
`system.img`. The inspected graph had no PS4 first-stage fstab or enabled
board AVB configuration. Determine the real loader, mount and trust chain
before acceptance. Do not reuse legacy boot arguments.

## Immediate next work

1. **Follow product9 through verification.** Use the [job instructions](../BUILDING.md#nvme-resume).
   Check the full log for errors and warnings. Host fixtures rejected
   stale init, wrong boot versions and patch dates, a debug marker, modified
   RADV and altered Ruby inputs. No real product images have passed these
   checks. Verify freshness, AVB, the loader contract and reproducibility separately.

2. **Resolve firmware qualification.** Preserve the compiled kernel and both local firmware sets. Trace provenance and Gladius A/B selection for all three target families before selecting or replacing blobs. Record physical PCI identity and AMDGPU firmware/IP-block probe evidence when hardware testing is authorized.
3. **Validate graphics per hardware family.** Keep RADV prioritized and RadeonSI/GLES available. Obtain truthful driver-reported Vulkan API/extensions and run targeted rendering, memory, synchronization, presentation and Android conformance checks on Aeolia, Belize and Baikal. Do not force HWUI/SurfaceFlinger Vulkan or publish feature XML before those checks pass.

## Authorization and validation boundaries

Check space before and after builds and take corrective action if low. Preserve the active outputs, images, caches and verification records. Keep binaries and proprietary inputs out of Git. See `requests.md` §6.

- QEMU is authorized for focused, secondary verification; it cannot establish PS4 GPU, HDMI, southbridge or physical display behavior.
- On 2026-12-16 the user authorized wiping/flashing the supplied SSD when the
  build and deployment-readiness checks are complete. The user says there is
  no user data to preserve and reports the installed system does not boot.
  This does not authorize booting/testing a physical PS4.
  The host identified an unmounted 232.9 GB Crucial MX500 over USB with a GPT
  layout containing `userdata`, `super`, `boot_a/b`, `init_boot_a/b`,
  `vendor_boot_a/b`, `vbmeta_a/b`, and Googlebook/BOOT28 partitions. No disk
  contents were modified. The Linux block device `/dev/sdb` and its
  partitions are temporarily marked read-only. A read-only listing of the
  BOOT28 volume found `bzImage`, `initramfs.cpio.gz`, `bootargs.txt` and
  `vram.txt`; the existing command line includes permissive SELinux and
  memory-clipping/debug settings and must not be reused. The legacy
  BOOT28 source at `cf5b843aa2cf809fde5f481b46f80a1c175fde3d` documents that
  loose-file bundle for its separate 7.3.0 recovery path. This is evidence
  about the old path, not acceptance evidence for the ACK 6.18.21 product.
  Re-identify the target by stable device identity immediately before any
  authorized write; `/dev/sdb` can change after reconnecting.
- Flashing is not ready: product verification is incomplete, and the actual PS4
  loader acceptance of the new ACK product, its image-to-partition mapping,
  AVB requirements and size limits remain unverified. Do not wipe or write
  until those facts are established and the exact target is reconfirmed. Use
  only verified artifacts and record the command, hashes, capacity checks and
  result.
- Label each result as implemented, built, host-tested, virtually validated, boot-tested, physically validated or measured, with its exact scope. See [`docs/ARCHITECTURE.md`](ARCHITECTURE.md), [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md) and [`BUILDING.md`](../BUILDING.md).

## Verification scope

All 29 host tests passed with the pinned IOMMU source from ACK commit
`297a045204af977da9ed0ac4a1241542fa3be9bc` and mocked devices.
No physical GPU, display or Android runtime claim is made.
