# PS4 Android engineering handoff

**Updated:** 2026-12-15
**Canonical checkout:** `/home/majorxghost/ps4-android-platform`
**Branch:** `main`
**Baseline commit:** `a1d15113f62afb4e909d22741a490f4d07f91e3f` (canonical product verification)

Read [`requests.md`](../requests.md), [`AGENTS.md`](../AGENTS.md), the relevant skill, and the subsystem notes before continuing. This handoff records verified state; it is not evidence that an unbuilt feature works.

## Current engineering state

- The canonical product target is `ps4_android-cp2a-eng`, based on Android 17 / API 37. The PS4 repository is the platform integration layer; the full AOSP checkout and build outputs are separate.
- The active graphics design retains Composer3, DRM/KMS and minigbm/Android allocation. RADV/Vulkan is the preferred hardware-accelerated rendering path; RadeonSI/OpenGL ES remains the compatibility path. No parallel Vulkan display or allocation architecture is wanted.
- The product packages RADV, but product files reviewed so far do not select Vulkan for HWUI or SurfaceFlinger and do not declare Vulkan feature/version XML. Keep that state until the target GPU identity, Android-required API/extensions, buffer/fence interoperability and conformance are verified.
- The AOSP manifest pins Mesa `external/mesa3d` at `875160ed32cc5bc32777fa04870a0a57ed38c987` (`android17-release`). At that source snapshot, GFX6/GFX7 RADV documents Vulkan 1.3 outside Android strict mode; strict mode caps at 1.1. The build script pins strict mode and checks effective Meson options and mapper 5 source selection. Inspect the actual configuration record for each build. Source capability is not proof of PS4 execution.
- Android 17 loader gates for FIFO-latest-ready, present-id2 and present-wait2 were identified as `gpu.present_mode_fifo_latest_ready_ext2`, `gpu.present_id2_khr` and `gpu.vk_khr_present_wait2_gpu`. RADV source has corresponding WSI and Android AHardwareBuffer paths, but effective product flags, kernel support, target extension exposure and interoperability remain unverified.
- No Vulkan/GLES performance profile, renderer runtime, dEQP run, Android product build, or physical PS4 test was performed in the work recorded by the two preceding documentation commits. Do not infer frame pacing, zero-copy behavior or hardware acceleration from source presence.
- Kernel and Android boot packaging remain independent workstreams. The active product has no verified kernel input or boot-image wiring in the reviewed baseline. ACK 6.18.21 is the leading legacy candidate; Linux 7.3 is a separate experiment and must not be merged into that line by assumption. Ruby Desktop does not gate Kbuild or graphics work. Under [requests.md §7](../requests.md#7-kernel-boot-and-cpu-compatibility), Gate 2 uses actual product image builds for verification during integration. Acceptance requires verified Ruby product integration, kernel handoff, PS4 packaging and artifact checks.

- [Verification-only evidence](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records a byte-identical Android v4 pack/unpack test using a historical K27 kernel. No new Kbuild, product boot image or hardware test. Resolve the Build 28 CCP profile and compiler mismatch, the empty 6.18 Android config and the local G02 changes before compilation.
- The legacy ACK patch applies to the pinned 6.18.21 base but produces a tree different from both the clean G02 commit and its dirty working tree. The [source reconciliation](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records the exact tree IDs, overlapping local changes, missing firmware directory and compiler availability. Review those inputs before choosing a reproducible kernel snapshot.
- All 39 Build 28 firmware filenames have been staged locally against the historical BOOT24 hash list, with origins recorded outside Git. Nine files in the other local firmware sets have different hashes, and Gladius A/B applicability remains unresolved. This is not a qualified Build 28 firmware selection.
- An isolated ACK patch-tree `olddefconfig` trial exposed and fixed a false positive in the fragment checker. The 173-setting [candidate profile](../device/sony/ps4/kernel/ps4-ack-android.config) selects `CONFIG_PS4_ICCNODE=y` as required by the legacy command and source locks, requests KASLR, memory randomization, IBT build support, strict default DMA and AMD force isolation, excludes `/dev/mem` and forced module unloading, and explicitly checks HDA/HDMI audio. Native `olddefconfig` and the corrected checker pass. A [candidate IOMMU patch](../patches/kernel/ack-6.18.21-ps4-iommu-force-isolation.patch) requests translated DMA for identified PS4 devices under force isolation; it passes patch-application and mocked policy checks but is not built or hardware-tested. IOMMU initialization and possible GPU, PASID/SVA and loader effects remain unverified. The product file does not explicitly select a PS4 audio HAL or policy; audio playback is unverified. An older Android 6.12 reference comparison has 11 remaining diagnostic mismatches; the pinned 6.18 references are empty. ICC access, SELinux and PS4 boot compatibility need review, and source/firmware/toolchain qualification is incomplete. See the [trial evidence](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15); no kernel was compiled.
- Baikal source review exposed an additional isolation gate: in the selected ACK patch tree, `amd_iommu_detect()` bypasses normal detection when `ps4_is_baikal()` is true. If the loader selects `X86_SUBARCH_PS4`, early setup sets that flag before the later IOMMU allocation path. The loader's actual subarchitecture and inherited IOMMU state are unverified. Strict DMA settings and the candidate default-domain patch therefore do not establish IOMMU initialization or translated DMA on Baikal. Trace initialization and resolve this before making a Baikal security or boot compatibility claim; do not substitute identity DMA as a workaround.

The [Ruby compatibility review](RUBY-DESKTOP.md) identifies the four desktop entry APKs, Quickstep callbacks, distinct EC and serviceability parcel layouts and the native bridge profiles. The conditional desktop imports passed host selection and signature checks. Check the staged product graph, permission dependencies and installed bytes before claiming integration.

Android 17's `IComposerCallback.aidl` requires serialized `onHotplugEvent` calls and permits callback reentry. The current Composer registration and event-loop paths can call `deliverHotplug` concurrently after releasing their shared state mutex. This is a source-level contract gap, not evidence that a historical callback storm came from this race. Review a serialized, ordered callback design without holding the display-state mutex over Binder, and validate concurrent registration, disconnect, reentry and shutdown before claiming a fix.

The PS4 EC hardware backing was adapted from legacy BOOT28 commit `729daaf76023b60efe95031fb653ee682917b84e` into `device/sony/ps4/ec`. Its fake-sysfs host test passes, including rejection of out-of-range temperatures and a missing LED brightness node without creating a file. It is a standalone library, not a registered or product-selected service. The legacy Binder server still needs review of VINTF stability, method and parcel behavior, service registration, narrowly scoped SELinux policy, and hardware/units before integration; the Java serviceability parcel is a distinct type. Android 17's stability header warns against manually claiming VINTF stability without equivalent versioned interface checks. No hardware behavior or Ruby runtime is validated by the host test.

The Ruby product profile now selects the hash-locked 17068098 serviceability client JAR and registers its shared library, with desktop setup dexpreopt disabled pending an accurate build-time class loader context. The active build began before this change; it does not validate the new integration. Run the next product graph/build and verify installed bytes and runtime service binding. The service implementation remains missing.

The component-only build was intentionally stopped after the staged legacy Mesa rule conflict was isolated. Reuse its output tree with the [integrated product workflow](../BUILDING.md#integrated-product-build). The wrapper sequence passed a host fixture with mocked Soong/Meson and a dependency failure. The canonical Android 17 Soong variables selected `ps4.ruby_build=17068098`, all four signed app modules and RADV. Generated Make rules place SetupWizardPrebuilt_cl3b in product and the other three apps in system_ext, with overrides for Provision and Launcher3QuickStep. Verify final installed contents. The initial graph had system image generation disabled. Re-evaluate the new content-sized EROFS configuration and partition-specific Ruby permission files in the next product graph. No image or runtime validation is implied.

The intended loader path uses x86 bzImage and an initramfs. Qualify the kernel configuration and boot-critical drivers, firmware and Android init handoff as described in [boot integration](BOOT-INTEGRATION.md#handoff-and-packaging-contract).

The integrated build reached Mesa successfully after correcting Android and
libdrm include paths, Meson's dependency cache and libui linkage. RADV,
RadeonSI and the EGL/GLES libraries compiled and were staged on 2026-12-15.
The subsequent `droid` build is in progress. No completed product image,
installed-content verification or runtime result is available yet. The
compiler and library configuration remains subject to artifact and ABI review.
An interim [deprecation warning inventory](BUILD-DEPRECATIONS.md) records the
live build's observed diagnostics. Refresh it from the final log after the
build completes; the current inventory is not a completed-build report.

## Immediate next work

1. **Qualify independent kernel development.** Recheck the pinned legacy ACK 6.18.21 source lock and complete PS4 patch provenance; inspect its configuration, toolchain and firmware requirements against the actual selected source. Preserve the separate 7.3 experiment. Follow [Gate 1](BOOT-INTEGRATION.md). Resolve the pinned fragments with Kbuild `olddefconfig` and run `tools/kernel/check_fragments.py` before compiling. Record source/config hashes, commands, exit status, kernel and module checks, artifact hashes and limitations.
2. **Build RADV and RadeonSI.** Keep the staged legacy `vendor/boot28/mesa` out of the canonical build view to avoid duplicate install paths. Run the checked Mesa script, verify its configuration record and inspect staged ELF dependencies. Capture target GPU/API/extensions only in an authorized runtime. Keep Android feature reporting and forced HWUI/SurfaceFlinger Vulkan selection disabled until compatibility evidence is complete.
3. **Continue integration by proven interfaces.** Advance kernel-to-DRM/KMS, minigbm/allocator, Composer3 and Android framework connections independently, using the checked-out Android 17 contracts. Integrate the Android 17 vendor and Ruby inputs and verify the actual product image outputs. Record missing dependencies and disabled image targets explicitly.

## Authorization and validation boundaries

Check space before and after builds and take corrective action if low. Retain verification records and discard transient source-image copies and generated images after inspection until a working image is demonstrated. See `requests.md` §6.

- QEMU is authorized for focused, secondary verification; it cannot establish PS4 GPU, HDMI, southbridge or physical display behavior.
- Physical deployment/testing still requires separate explicit authorization. No flashing, repartitioning or storage erase is authorized by this handoff.
- Label each result as implemented, built, host-tested, virtually validated, boot-tested, physically validated or measured, with its exact scope. See [`docs/ARCHITECTURE.md`](ARCHITECTURE.md), [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md) and [`BUILDING.md`](../BUILDING.md).

## Latest documentation change

The preceding work recorded Vulkan-first graphics requirements and Android 17 Vulkan loader feature gates in commits `e475fce75c737673c5369f9b534213a70c64b01f` and `99ca52325167c52a49608b2fb14721cae7656ade`. Those changes were documentation/source research only; no product renderer switch or runtime claim was made.
