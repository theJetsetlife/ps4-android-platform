# PS4 Android engineering handoff

**Updated:** 2026-12-15
**Canonical checkout:** `/home/majorxghost/ps4-android-platform`
**Branch:** `main`
**Baseline commit:** `99ca52325167c52a49608b2fb14721cae7656ade` (`docs: record Android Vulkan loader feature gates`)

Read [`requests.md`](../requests.md), [`AGENTS.md`](../AGENTS.md), the relevant skill, and the subsystem notes before continuing. This handoff records verified state; it is not evidence that an unbuilt feature works.

## Current engineering state

- The canonical product target is `ps4_android-cp2a-eng`, based on Android 17 / API 37. The PS4 repository is the platform integration layer; the full AOSP checkout and build outputs are separate.
- The active graphics design retains Composer3, DRM/KMS and minigbm/Android allocation. RADV/Vulkan is the preferred hardware-accelerated rendering path; RadeonSI/OpenGL ES remains the compatibility path. No parallel Vulkan display or allocation architecture is wanted.
- The product packages RADV, but product files reviewed so far do not select Vulkan for HWUI or SurfaceFlinger and do not declare Vulkan feature/version XML. Keep that state until the target GPU identity, Android-required API/extensions, buffer/fence interoperability and conformance are verified.
- The AOSP manifest pins Mesa `external/mesa3d` at `875160ed32cc5bc32777fa04870a0a57ed38c987` (`android17-release`). At that source snapshot, GFX6/GFX7 RADV documents Vulkan 1.3 outside Android strict mode; strict mode caps at 1.1. The build script does not pin that effective option explicitly, so inspect Meson state for each build. Source capability is not proof of PS4 execution.
- Android 17 loader gates for FIFO-latest-ready, present-id2 and present-wait2 were identified as `gpu.present_mode_fifo_latest_ready_ext2`, `gpu.present_id2_khr` and `gpu.vk_khr_present_wait2_gpu`. RADV source has corresponding WSI and Android AHardwareBuffer paths, but effective product flags, kernel support, target extension exposure and interoperability remain unverified.
- No Vulkan/GLES performance profile, renderer runtime, dEQP run, Android product build, or physical PS4 test was performed in the work recorded by the two preceding documentation commits. Do not infer frame pacing, zero-copy behavior or hardware acceleration from source presence.
- Kernel and Android boot packaging remain independent workstreams. The active product has no verified kernel input or boot-image wiring in the reviewed baseline. ACK 6.18.21 is the leading legacy candidate; Linux 7.3 is a separate experiment and must not be merged into that line by assumption. Ruby Desktop remains required for a complete desktop product but does not gate independent kernel or graphics work.

## Immediate next work

1. **Qualify independent kernel development.** Recheck the pinned legacy ACK 6.18.21 source lock and complete PS4 patch provenance; inspect its configuration, toolchain and firmware requirements against the actual selected source. Preserve the separate 7.3 experiment. When the kernel-specific inputs meet [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md), use native Kbuild and record config/source hashes, command, exit status and artifact hashes. A successful compile is a kernel build only, not a PS4 boot.
2. **In parallel, make the RADV build reproducible.** Have the Mesa build record assert the AOSP manifest revision and Mesa SHA, explicitly report the effective `android-strict` Meson setting, and capture the actual target GPU/API/extensions when the relevant runtime is available. Keep Android feature reporting and forced HWUI/SurfaceFlinger Vulkan selection disabled until compatibility evidence is complete.
3. **Continue integration by proven interfaces.** Advance kernel-to-DRM/KMS, minigbm/allocator, Composer3 and Android framework connections independently, using the checked-out Android 17 contracts. Keep Ruby integration on the complete-product path and boot packaging on its separate verified-input contract.

## Authorization and validation boundaries

- QEMU is authorized for focused, secondary verification; it cannot establish PS4 GPU, HDMI, southbridge or physical display behavior.
- Physical deployment/testing still requires separate explicit authorization. No flashing, repartitioning or storage erase is authorized by this handoff.
- Label each result as implemented, built, host-tested, virtually validated, boot-tested, physically validated or measured, with its exact scope. See [`docs/ARCHITECTURE.md`](ARCHITECTURE.md), [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md) and [`BUILDING.md`](../BUILDING.md).

## Latest documentation change

The preceding work recorded Vulkan-first graphics requirements and Android 17 Vulkan loader feature gates in commits `e475fce75c737673c5369f9b534213a70c64b01f` and `99ca52325167c52a49608b2fb14721cae7656ade`. Those changes were documentation/source research only; no product renderer switch or runtime claim was made.
