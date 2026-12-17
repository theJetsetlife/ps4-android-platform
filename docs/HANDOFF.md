# PS4 Android engineering handoff

**Updated:** 2026-12-16
**Canonical checkout:** `/home/majorxghost/ps4-android-platform`
**Branch:** `main`
**Baseline commit:** `3884169ed4b7ab6efd38c9b3606737dc46ba3418` (canonical product verification)

Read [`requests.md`](../requests.md), [`AGENTS.md`](../AGENTS.md), the relevant skill, and the subsystem notes before continuing. This handoff records verified state; it is not evidence that an unbuilt feature works.

## Current engineering state

- The canonical product target is `ps4_android-cp2a-eng`, based on Android 17 / API 37. The PS4 repository is the platform integration layer; the full AOSP checkout and build outputs are separate.
- The active graphics design retains Composer3, DRM/KMS and minigbm/Android allocation. RADV/Vulkan is the preferred hardware-accelerated rendering path; RadeonSI/OpenGL ES remains the compatibility path. No parallel Vulkan display or allocation architecture is wanted.
- The product packages RADV, but product files reviewed so far do not select Vulkan for HWUI or SurfaceFlinger and do not declare Vulkan feature/version XML. Keep that state until the target GPU identity, Android-required API/extensions, buffer/fence interoperability and conformance are verified.
- The AOSP manifest pins Mesa `external/mesa3d` at `875160ed32cc5bc32777fa04870a0a57ed38c987` (`android17-release`). At that source snapshot, GFX6/GFX7 RADV documents Vulkan 1.3 outside Android strict mode; strict mode caps at 1.1. The build script pins strict mode and checks effective Meson options and mapper 5 source selection. Inspect the actual configuration record for each build. Source capability is not proof of PS4 execution.
- Android 17 loader gates for FIFO-latest-ready, present-id2 and present-wait2 were identified as `gpu.present_mode_fifo_latest_ready_ext2`, `gpu.present_id2_khr` and `gpu.vk_khr_present_wait2_gpu`. RADV source has corresponding WSI and Android AHardwareBuffer paths, but effective product flags, kernel support, target extension exposure and interoperability remain unverified.
- No Vulkan/GLES performance profile, renderer runtime, dEQP run, Android product build, or physical PS4 test was performed in the work recorded by the two preceding documentation commits. Do not infer frame pacing, zero-copy behavior or hardware acceleration from source presence.
- Kernel and Android boot packaging remain independent gates. The active product build is now given the compiled ACK 6.18.21 artifact through the verified kernel handoff; the PS4 loader contract and final image acceptance remain unresolved. Linux 7.3 is a separate experiment and must not be merged into that line by assumption. Ruby Desktop does not gate Kbuild or graphics work. Under [requests.md §7](../requests.md#7-kernel-boot-and-cpu-compatibility), Gate 2 uses actual product image builds for verification during integration.

- [Verification-only evidence](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records a historical byte-identical Android v4 pack/unpack test using a K27 kernel. It is not a product image or hardware test and does not supersede the current Gate 2 verification build.
- The legacy ACK patch applies to its pinned 6.18.21 base but produces a tree different from both the clean G02 commit and its dirty working tree. The historical [source reconciliation](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records those differences. The current selected source, untracked firmware and built artifact are recorded in [GPU firmware evidence](PS4-GPU-FIRMWARE.md); preserve them and do not infer equivalence to either historical tree.
- Current ACK 6.18.21 `bzImage` is built with AMDGPU, the firmware loader and 39 embedded files. A read-only `.builtin_fw` comparison matched all payloads against the selected local inputs; 25 are PS4 GPU files. Nine blobs in an alternate local set differ from the embedded input hashes; provenance and applicability are unresolved. Do not replace or combine the sets. [GPU firmware and initialization evidence](PS4-GPU-FIRMWARE.md) records source revisions, paths, artifact checks and remaining hardware work.
- The isolated ACK patch-tree `olddefconfig` trial and corrected fragment checker pass for the candidate only. The external ACK 6.18.21 worktree has since been built as `6.18.21-ps4-boot-test+`; it contains local IOMMU changes and an untracked firmware directory, all of which must be preserved. See the [GPU firmware evidence](PS4-GPU-FIRMWARE.md) for source/output paths and artifact hash. Compilation does not validate IOMMU initialization, DMA isolation, GPU execution or boot compatibility. The product file does not explicitly select a PS4 audio HAL or policy; audio playback remains unverified. An older Android 6.12 reference comparison has 11 diagnostic mismatches; the pinned 6.18 references are empty. ICC access and SELinux still need review.
- Baikal source review exposed an additional isolation gate: in the selected ACK patch tree, `amd_iommu_detect()` bypasses normal detection when `ps4_is_baikal()` is true. If the loader selects `X86_SUBARCH_PS4`, early setup sets that flag before the later IOMMU allocation path. The loader's actual subarchitecture and inherited IOMMU state are unverified. Strict DMA settings and the candidate default-domain patch therefore do not establish IOMMU initialization or translated DMA on Baikal. Trace initialization and resolve this before making a Baikal security or boot compatibility claim; do not substitute identity DMA as a workaround.

The [Ruby compatibility review](RUBY-DESKTOP.md) identifies the four desktop entry APKs, Quickstep callbacks, distinct EC and serviceability parcel layouts and the native bridge profiles. The conditional desktop imports passed host selection and signature checks. Check the staged product graph, permission dependencies and installed bytes before claiming integration.

Android 17's `IComposerCallback.aidl` requires serialized `onHotplugEvent` calls and permits callback reentry. The current Composer registration and event-loop paths can call `deliverHotplug` concurrently after releasing their shared state mutex. This is a source-level contract gap, not evidence that a historical callback storm came from this race. Review a serialized, ordered callback design without holding the display-state mutex over Binder, and validate concurrent registration, disconnect, reentry and shutdown before claiming a fix.

The PS4 EC hardware backing was adapted from legacy BOOT28 commit `729daaf76023b60efe95031fb653ee682917b84e` into `device/sony/ps4/ec`. Its fake-sysfs host test passes, including rejection of out-of-range temperatures and a missing LED brightness node without creating a file. It is a standalone library, not a registered or product-selected service. The legacy Binder server still needs review of VINTF stability, method and parcel behavior, service registration, narrowly scoped SELinux policy, and hardware/units before integration; the Java serviceability parcel is a distinct type. Android 17's stability header warns against manually claiming VINTF stability without equivalent versioned interface checks. No hardware behavior or Ruby runtime is validated by the host test.

The Ruby product profile selects the hash-locked 17068098 serviceability client JAR and registers its shared library, with desktop setup dexpreopt disabled pending an accurate build-time class loader context. The current integrated product build started after this profile change; verify the evaluated graph and installed bytes before claiming the package integration. Runtime service binding is unverified and the service implementation remains missing.

The component-only build was intentionally stopped after the staged legacy Mesa rule conflict was isolated. Reuse its output tree with the [integrated product workflow](../BUILDING.md#integrated-product-build). The wrapper sequence passed a host fixture with mocked Soong/Meson and a dependency failure. The canonical Android 17 Soong variables selected `ps4.ruby_build=17068098`, all four signed app modules and RADV. Generated Make rules place SetupWizardPrebuilt_cl3b in product and the other three apps in system_ext, with overrides for Provision and Launcher3QuickStep. Verify final installed contents. The initial graph did not generate a system image; the current product configuration uses EROFS with content-based sizing and requires a nonempty `system.img`. Verify the effective graph and final image. No image or runtime validation is implied until the active build completes and its outputs are inspected.

The intended loader path uses x86 bzImage and an initramfs. Qualify the kernel configuration and boot-critical drivers, firmware and Android init handoff as described in [boot integration](BOOT-INTEGRATION.md#handoff-and-packaging-contract).

The previous integrated product attempt reached 119,938 completed actions and
then failed Android's ELF check on unresolved `LIBNATIVEWINDOW` imports in
`libEGL_mesa.so` and `vulkan.radeon.so`. The canonical Mesa build script now
links the vendor variant of `libnativewindow` and invokes Android's existing
ELF checks on all five staged Mesa libraries before `droid`.

On 2026-12-16 the integrated build resumed in the existing
`/mnt/boot28/ps4-native-06a5fc8/out` tree. It has not cleaned or removed prior
outputs. At the latest check, the wrapper's prerequisite phase was at
3,488/6,419 actions; its log is the local `work/product8.log`. Mesa and the
full `droid` target follow in the same process. Do not stop or restart it.
No completed product image or installed-content verification is available
yet. The interim [deprecation warning inventory](BUILD-DEPRECATIONS.md) must
be refreshed against the final log; it is not a completed-build report.

The active product requests `boot.img` and `init_boot.img` for verification;
`vendor_boot` and recovery image generation remain disabled. The board stages
the selected ACK `bzImage` and requests an EROFS system image. These are
verification build inputs only. The actual PS4 loader contract and partition
mapping remain unknown, so the images are not ready to flash.

## Immediate next work

1. **Finish the active product build without reset.** Continue the existing `droid` process and current output tree. At completion collect all fatal errors and deprecation warnings, fix owned code and resume incrementally. Verify image freshness, Ruby installed bytes, Mesa ELF/Soong linkage, kernel handoff/hash, AVB metadata and reproducibility; discard generated images after inspection under `requests.md` §6.
2. **Resolve firmware qualification.** Preserve the compiled kernel and both local firmware sets. Trace provenance and Gladius A/B selection for all three target families before selecting or replacing blobs. Record physical PCI identity and AMDGPU firmware/IP-block probe evidence when hardware testing is authorized.
3. **Validate graphics per hardware family.** Keep RADV prioritized and RadeonSI/GLES available. Obtain truthful driver-reported Vulkan API/extensions and run targeted rendering, memory, synchronization, presentation and Android conformance checks on Aeolia, Belize and Baikal. Do not force HWUI/SurfaceFlinger Vulkan or publish feature XML before those checks pass.

## Authorization and validation boundaries

Check space before and after builds and take corrective action if low. Retain verification records and discard transient source-image copies and generated images after inspection until a working image is demonstrated. See `requests.md` §6.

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
- Flashing is not ready: the active build is incomplete, and the actual PS4
  loader acceptance of the new ACK product, its image-to-partition mapping,
  AVB requirements and size limits remain unverified. Do not wipe or write
  until those facts are established and the exact target is reconfirmed. Use
  only verified artifacts and record the command, hashes, capacity checks and
  result.
- Label each result as implemented, built, host-tested, virtually validated, boot-tested, physically validated or measured, with its exact scope. See [`docs/ARCHITECTURE.md`](ARCHITECTURE.md), [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md) and [`BUILDING.md`](../BUILDING.md).

## Latest documentation change

The preceding work recorded Vulkan-first graphics requirements and Android 17 Vulkan loader feature gates in commits `e475fce75c737673c5369f9b534213a70c64b01f` and `99ca52325167c52a49608b2fb14721cae7656ade`. This update adds [PS4 GPU firmware and initialization evidence](PS4-GPU-FIRMWARE.md); it reports built artifacts and source paths only. No physical GPU, display or Android runtime claim is made.
