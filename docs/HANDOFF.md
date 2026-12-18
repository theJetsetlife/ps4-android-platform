# PS4 Android engineering handoff

## Current checkpoint

**17 December 2026 · Android 17 · `ps4_android-cp2a-eng` · x86-64**

[Inspect the NVMe job](../BUILDING.md#nvme-resume) before starting anything.
Product10 entered `droid` at 13:33 PST and Ninja finished at 22:55 after
9h22m: 128,793 steps, exit 0. The wrapper then exited 1 because lunch put
AOSP's `dump.erofs` 1.8.3 first on `PATH`; that binary lacks `--cat`.
The verifier now searches for a compatible version. Its read-only rerun
passed all recorded payload checks using host `dump.erofs` 1.9.4.

A focused image-completion pass started at 23:36 PST in the existing NVMe
output tree. The first invocation stopped at 23:49 before any image action
because it used `fastboot-info`; AOSP's target is `fastboot_info`. The same
tree is now resuming with `m bootimage initbootimage systemimage userdataimage
vbmetaimage superimage fastboot_info`. It does not rebuild the kernel or rerun
`droid`. Watch with:

```sh
tail -f /home/majorxghost/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/product10-boot-images.log
```

| Evidence | Result |
| --- | --- |
| Platform repository | [Development checkpoint 02954d1](https://github.com/theJetsetlife/ps4-android-platform/commit/02954d157fd40cf652b634da8768085390594adb) on private `main`. The job started on `4c8c257` with local changes. Java candidates were tested separately. |
| Canonical platform | `/home/majorxghost/ps4-android-platform` |
| AOSP | `/mnt/boot28/cleanroom/android17-full` with PS4 device and hardware directories synchronized |
| Product makefile | SHA-256 `04b3473699eda21b37398a70477d3b37badc84850c7ad233b7e1edeb5533e8ba` in both trees |
| Output | Relative `out-ps4` maps to `$HOME/Documents/Codex/ps4-native-06a5fc8/out` inside the build namespace. The HDD copy is preserved. |
| Graphics | Soong completed 6,957 prerequisite actions. Meson completed 1,487 steps. All five Android ELF checks passed. The [recorded libraries](../hardware/ps4/graphics/mesa/patches/README.md#product10-libraries) match staging. |
| Incremental builds | The two later Soong invocations reloaded 3,783 and 3,805 unique dependency records. A clean no-change product run remains unmeasured. |
| Product inputs | The [ACK kernel](BOOT-INTEGRATION.md#current-gate-status), four [Ruby APKs and JAR](RUBY-DESKTOP.md) match their hashes in the NVMe product tree. |
| Android `droid` build | Ninja succeeded with 128,793 steps. The three original images passed the read-only product payload verifier. Their hashes are retained below as historical outputs; the focused pass is expected to replace them. |
| Active image pass | Session 95976 resumed in `/mnt/boot28/cleanroom/android17-full`, with relative `out-ps4` mapped to the NVMe product tree. Targets: `bootimage initbootimage systemimage userdataimage vbmetaimage superimage fastboot_info`. Current log is `work/product10-boot-images.log`. |
| Current image configuration | Boot 128 MiB; init_boot 16 MiB; super 14 GiB with one `system` dynamic partition; userdata ext4 32 GiB; AVB enabled with the AOSP development key and system hashtree enforcement retained for `eng`. The fstab is selected as `android-desktop`. These are configured values pending artifact checks. |
| Earlier payload hashes | Prior `droid` outputs: `boot.img` `c0188fd46178e24fae6e67bcc185df41c27366e2a97055b9d5f44d4e2c8acdca`; `init_boot.img` `832eb8686074118c6970a91a7e566a18dbf028e7337fa642037c4bf701d8103e`; `system.img` `23a2693ca0a1e81a7bc649db3ea89e101b1ec85bb6cf7b6e0a5a844e48b2803c`. These do not identify the new image set. |
| Disk packaging | No fresh `super.img`, `userdata.img`, or whole-disk `.raw` is verified yet. The attached 250 GB Crucial MX500 (serial `1826E145FB36`) is read-only (`RO=1`); its existing GPT has 14 GiB super, 128 MiB boot slots, 16 MiB init_boot slots, 8 MiB vbmeta slots, and about 214.5 GiB userdata. |
| Loader and boot gate | The user confirms the external loader can run both kernel 6.18.21 and 7.3.0; the 7.3.0 restriction is in a legacy assembler script. Android's current kernel/initramfs/system handoff and the complete GPT-to-image mapping still need artifact-level verification. No disk was modified and no PS4 has been boot-tested. |

The [warning report](BUILD-DEPRECATIONS.md) separates graphics results,
upstream warnings and Java tests. Keep the current build inputs stable.
Follow the [next steps](#immediate-next-work); do not restart the build just
to repeat the completed payload check.

## Product10 pre-flight

- Recreated both [overlays](../hardware/ps4/graphics/mesa/patches/README.md)
  from the pinned sources. Reapplication reproduced all 36 Mesa and 8
  minigbm files. Synced hardware and device trees passed source checks.
  The isolated-UID Gralloc4 lookup in frameworks/native now checks once
  instead of polling. Test service timing separately.
- Replayed saved commands in scratch storage. All 34 Mesa and 15 minigbm
  object commands passed without diagnostics. All 51 graphics steps
  (including checks on the old Mesa ELFs), 38 APEX policy tests, the
  vendor context check and host SELinux tests passed. The old graph's
  Treble labeling stamp only records a skip for the nested vendor layout.
- Reproduced missing vendor manifest and frozen framework allocator errors.
  With the Android 17 device manifest, compatibility matrix and allocator
  fragment assembled in scratch, all four VINTF checks passed. Android's
  zstd extracted 2098 settings and kernel release 6.18.21-ps4-boot-test+.
  Added vendor and ODM policy packages after finding the old image file
  list omitted them despite staged files being present.
- Replayed all 51 missing host zstd compilations, nine other native host
  links, 26 Go links, both Metalava stub generations, six current API
  comparisons, boot JAR package validation, release configuration and
  provenance generation. The merged module index parsed with 88,828
  entries. Three Gralloc4 variants were warning-free. The existing
  Android host init verifier from the preserved eng-out tree accepted
  both graphics service files individually. The combined scratch check
  below also covered framework and system init files.
- The relative product graph had 208,429 leaf inputs. Only the five
  Mesa files awaiting staging were absent. All 141 Mesa C++ commands
  passed the platform-header check (140 syntax checks and one object).
  All eight mapper imports matched the retained vendor libui.
- Replayed the new graph in scratch. Both framework services compiled,
  linked and installed. All four VINTF checks passed. The 2,720-entry
  system image passed the expanded payload checks including shipping
  API 37, board API 202604, both service labels and policy files. The
  preserved host init verifier accepted all 77 packed init files with
  their passwd and property contexts. This rehearsal used retained Mesa
  binaries. The earlier v4 boot and init_boot rehearsal also used retained
  inputs. Verify fresh images and the completed Mesa record separately.
  No physical test was run.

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

Android 17 requires serialized `onHotplugEvent` delivery and supports
callback reentry. Product10 compiled the Composer fix. Registration and
the event loop use `hotplugMutex_` to serialize notifications, release
the state lock before Binder calls and use `reportedSeq_` to avoid a
duplicate report. A callback that synchronously calls `registerCallback`
again can deadlock on the delivery lock. SurfaceFlinger was not observed
to use that pattern in the reviewed source. Test concurrent registration,
disconnect, reentry and shutdown. No link to a historical callback storm
has been established.

The PS4 EC hardware backing was adapted from legacy BOOT28 commit `729daaf76023b60efe95031fb653ee682917b84e` into `device/sony/ps4/ec`. Its fake-sysfs host test passes, including rejection of out-of-range temperatures and a missing LED brightness node without creating a file. It is a standalone library, not a registered or product-selected service. The legacy Binder server still needs review of VINTF stability, method and parcel behavior, service registration, narrowly scoped SELinux policy, and hardware/units before integration; the Java serviceability parcel is a distinct type. Android 17's stability header warns against manually claiming VINTF stability without equivalent versioned interface checks. No hardware behavior or Ruby runtime is validated by the host test.

## Product build checkpoint

### Earlier builds and migration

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

The product8 predecessor of the [minigbm overlay](../hardware/ps4/graphics/mesa/patches/README.md#minigbm)
reproduces all five files used by product8. The new source check
passed against that checkout separately. The product8 invocation predates the
automatic check. The product10 overlay preserves those five files and
includes three further gralloc fixes.
Expect linear allocation without `libgbm_mesa.so`. No tiled path is claimed.

Product8 passed prerequisites and selected strict Android mode and mapper 5.
The user stopped the HDD `droid` run at 22:14 PST on December 16 to move
outputs to NVMe. Preserve `work/product8.log` and the HDD tree. The first
copy ended before the target directory and kernel arrived. Product9 resumed
the transfer. Check its mirror verification before trusting any copied file.
See the [warning patch history](../patches/android17/README.md) for subsequent edits.

The regenerated Kati graph selects Soong's x86-64 `init_first_stage` for
`ramdisk/init`, one of 12 ramdisk inputs. Check the packed archive after
`droid`. The AOSP checkout's local `system/core/init/first_stage_init.cpp`
change adds diagnostics conditional on `/boot28-debug-enable`. That marker
is absent from the inspected rule. The staged kernel matches the [ACK 6.18.21 artifact](PS4-GPU-FIRMWARE.md)
and its resolved configuration passed the PS4 ACK fragment check.

During product8 the PS4 product makefile was updated for the queued build.
Its historical SHA-256 was
`c78b7f2637c2fdc113296ddfd075c1f39b5c1999be7d962c4f1c1f750d266c48`.
Isolated Soong product queries kept all 693 package entries and added only
`ro.adb.secure=1` to the queried properties. Android 17's host property
tools and the product8 Soong extra variables confirmed the change.
Verify packed properties and runtime [ADB authentication](BOOT-INTEGRATION.md) separately.

The verification targets are v4 `boot.img`, `init_boot.img` and EROFS
`system.img`. The inspected graph had no PS4 first-stage fstab or enabled
board AVB configuration. Determine the real loader, mount and trust chain
before acceptance. Do not reuse legacy boot arguments.

### Product9 failure and resume (2026-12-17)

- **Command:** `ps4-product9-nvme.service` ran `work/droid-nvme.sh`.
- **Result:** `NVMe job exit 1` at 11:29:48 PST after 8h59m, with 127367
  steps done, 1 failed and 3010 remaining. No images were written.
- **Failed action:** `check_vintf_all_intermediates/kernel_configs.txt`.
  `extract_kernel.py` reported that it could not extract the kernel configs
  or release.
- **Cause:** the ACK 6.18.21 bzImage uses `CONFIG_KERNEL_ZSTD=y`. Android 17's
  `extract_kernel.py` only decompresses gzip, xz, bzip2 and lz4. The
  embedded configuration is present (`CONFIG_IKCONFIG=y`).
- **Fix in the AOSP checkout `build/make`** (local and uncommitted; the
  originals are saved outside the tree). The [replayable patch](../patches/android17/kernel-zstd.patch) covers both changes.
  - `tools/extract_kernel.py` adds a `zstd -d -c` entry for magic `28 b5 2f fd`.
  - `core/Makefile` passes `zstd:$(HOST_OUT_EXECUTABLES)/zstd` next to `lz4`.
    That is AOSP's own `external/zstd` host binary; it is not on the build
    `PATH` allowlist.
  - The pre-existing local `core/config.mk` change is untouched.
  - Run against the staged kernel, the patched script extracts 2098 config
    lines and release `6.18.21-ps4-boot-test+`. The config shows
    `CONFIG_IOMMU_DEFAULT_DMA_STRICT=y`.
- **Sync:** the repository's `hardware/ps4/composer`, `hardware/ps4/graphics`
  and `device/sony/ps4/sepolicy` were synced into the AOSP checkout. A
  backup of the previous copies is at
  `~/ps4-sync-backups/aosp-ps4-before-sync-2026-12-17.tgz`.
  `ps4_android.mk` was unchanged and matched.
- **Resume:** started at 11:32 PST as `ps4-product9-nvme-resume.service`,
  running the same script against the same NVMe output. Nothing was cleaned
  or reset.
- **Stopped:** the resume was stopped at 11:54:51 PST on the user's request,
  at 1405/137105 steps, after it began recompiling everything.

### Every build recompiles from zero: root cause (2026-12-17)

- **Symptom:** the earlier absolute-path Siso builds started with
  `deps_log ... paths=0, deps=0` and recompiled C/C++ steps. The log
  shows `need failed to load deps: missing deps in depfile/depslog`.
  `.siso_deps` stays at 16 bytes, an empty legacy header, for the whole run.
- **Cause:** `OUT_DIR=/mnt/boot28/ps4-native-06a5fc8/out` is absolute and
  outside the source tree, so every ninja output path is absolute. Siso
  v1.5.8 (`prebuilts/siso`) records no header dependencies for absolute
  output paths.
- **Reproduction:** [`tools/siso/deps_abs_vs_rel.sh`](../tools/siso/deps_abs_vs_rel.sh) is a two-file toy build, run under the
  exact nsjail flags soong_ui uses.
  - With absolute output paths, every rebuild recompiles 2 of 2 files and
    the deps log stays at 16 bytes.
  - With relative paths, a no-change build runs 0 steps, a header edit
    rebuilds 2, and the deps log grows.
- **Ruled out:** nsjail, bwrap, the separate output mount, `remote: true`
  in the siso step config, failed runs, the recompact path, and the local
  Soong `--config_repo_dir` change.
- **Fix:** build with a relative `OUT_DIR` inside the checkout. Do not use
  the default `out`, which is the legacy BOOT28 symlink. Bind the NVMe tree
  at `out-ps4`. The switch invalidated earlier absolute-path commands.
  The [current checkpoint](#current-checkpoint) records dependency reuse
  across invocations. A first run of a new target can still report missing
  dependency records for objects that have never used the relative path.

## Repository review and fixes (2026-12-17)

A whole-repository review covered seven areas. Each finding was then
checked by a separate reviewer: 19 were confirmed, 16 judged plausible
and 4 refuted. All 35 confirmed and plausible findings were addressed in
the working tree. A separate reviewer then checked each group's diff.
None of this is in the product9 build, which compiles the AOSP tree's
own copy of `hardware/ps4` and `device/sony/ps4`.

- **SELinux:** `file_contexts` entries now match `/(vendor|system/vendor)`,
  because vendor is nested in `system.img`. The vendor DT_NEEDED closure of
  Mesa EGL/GLES/Vulkan and `mapper.minigbm.so` is labeled
  `same_process_hal_file`. The minigbm allocator service is labeled
  `hal_graphics_allocator_default_exec`. `checkfc` accepted the file against
  the product's `precompiled_sepolicy`. `verify_product.py` now reads the
  packed labels from `system.img` and fails closed.
- **Composer:** `onrestart restart surfaceflinger`; bounded reprobe after
  transient HDMI discovery errors; startup without a display; a retained
  present when no client target is staged; a fatal restart after sticky
  DRM event errors; createClient waits for the previous client's DRM
  release; per-display state is cleared on disconnect; the allocator
  lookup waits for registration. Hotplug delivery stays serialized
  through `hotplugMutex_`.
- **KMS:** an `-EINVAL` page flip falls back for one frame only;
  `ps4_disable_hdmi` always disables; ADDFB2 drops the modifier flag only
  for LINEAR when `DRM_CAP_ADDFB2_MODIFIERS` reports 0; `edid_test` runs.
- **Mesa/minigbm:** `build.sh` always checks the minigbm overlay, uses
  the platform libc++ headers, removes stale output and writes the build
  record last. `provenance.py` sees hidden index flags, ignored files and
  global attributes. At review time the Mesa and minigbm overlay patches and their pins
  were unchanged. Dormant GBM and plane-order defects are guarded and
  documented instead. The archived product8 record predates the minigbm fields.
  Both overlays were refreshed after review. The new product10 record
  passed `provenance.py --verify` for all five compiled libraries.
- **Kernel:** `check_fragments.py` rejects absent not-set symbols;
  `tools/kernel/check_cmdline.py` checks loader lines for arguments that
  disable isolation, including bootconfig. The Baikal
  `amd_iommu_detect()` bypass is addressed by the separate, unbuilt
  candidate `patches/kernel/ack-6.18.21-ps4-baikal-iommu-detect-candidate.patch`.
  The built patch and the kernel artifact are unchanged.
- **Product tools:** the kernel release comes from the packaged bzImage
  header, and `ro.*` overrides are checked across all loaded build.prop
  files.

Checks after the review fixes: `python3 -B -m unittest discover -s tools/tests -t .`
ran 67 tests OK (2 skipped; the IOMMU model needs `PS4_ACK_SOURCE` and
passes 22 tests with it). The CMake host graphics suite
(`-DPS4_GRAPHICS_HOST_TESTS=ON -DLIBDRM_SOURCE=<AOSP>/external/libdrm`)
passed 9 of 9. `composer_target_test` and `client_target_test` passed, also
under ASan and UBSan. The six changed Composer and graphics C++ sources pass
`-fsyntax-only` with the product's expanded Soong flags (`-Wall -Wextra
-Werror`). Reviewers mutation-checked the new tests against the old code.
See the [verification scope](#verification-scope) for the later run with the ACK source required.

Open items from the review:
- `adb_debug.prop` and the ramdisk property sources are not checked.
- Derived `ro.product.*` identity properties are not checked.
- The implicit-layout ADDFB2 fallback has not been confirmed on hardware.
- No host harness exists for `ComposerClient` or the service. Reprobe
  timing, fatal restart and createClient teardown need runtime tests.
  The service compiled and linked in the product10 prerequisite stage.
- The Baikal IOMMU candidate patch is unbuilt and needs Baikal evidence
  before it enters a product kernel. Capture the real loader command line
  and run `check_cmdline.py` against it.
- Next action: follow the product10 rebuild with these
  changes copied into the AOSP tree's `device/sony/ps4` and `hardware/ps4`,
  then run `verify_product.py` to check the packed SELinux labels.
- In-process KMS reopen is not implemented; the service restarts instead.
- The Baikal candidate needs IVRS and firmware evidence before it is built.

## Immediate next work

1. **Finish the image-completion pass.** Watch the active log above and keep
   the existing NVMe output tree. After success, inspect the new boot and
   init_boot headers and ramdisk fstab; run the product verifier; inspect
   `vbmeta.img`, its hashtree descriptor and key, `super.img` LP metadata,
   `userdata.img` filesystem size, and `fastboot-info.txt`. Then reconcile
   those outputs and the loader's loose-file handoff with the complete GPT
   before creating the requested flash-ready artifact. The user has already
   authorized SSD flashing and a physical boot test to the startup menu once
   these checks pass. A successful build alone is not boot evidence.

2. **Resolve firmware qualification.** Preserve the compiled kernel and both local firmware sets. Trace provenance and Gladius A/B selection for all three target families before selecting or replacing blobs. Record physical PCI identity and AMDGPU firmware/IP-block probe evidence when hardware testing is authorized.
3. **Validate graphics per hardware family.** Keep RADV prioritized and RadeonSI/GLES available. Obtain truthful driver-reported Vulkan API/extensions and run targeted rendering, memory, synchronization, presentation and Android conformance checks on Aeolia, Belize and Baikal. Do not force HWUI/SurfaceFlinger Vulkan or publish feature XML before those checks pass.

## Authorization and validation boundaries

Check space before and after builds and take corrective action if low. Preserve the active outputs, images, caches and verification records. Keep binaries and proprietary inputs out of Git. See `requests.md` §6.

- QEMU is authorized for focused, secondary verification; it cannot establish PS4 GPU, HDMI, southbridge or physical display behavior.
- On 2026-12-16 the user authorized wiping/flashing the supplied SSD when the
  build and deployment-readiness checks are complete. The user says there is
  no user data to preserve and reports the installed system does not boot.
  The user later explicitly authorized physical boot tests. The current scope
  is the prepared SSD and the initial Android startup-menu milestone; it does
  not authorize unrelated storage or full desktop/performance testing.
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
  authorized write; `/dev/sdb` can change after reconnecting. The current
  read-only inventory reports serial `1826E145FB36`, 250,059,350,016 bytes and
  `RO=1`; no contents have been modified.
- Flashing is authorized but not ready to execute: the focused image pass and
  checks are incomplete, and the exact Android-to-GPT mapping has not yet been
  approved by artifact evidence. Once ready, re-identify the target by stable
  serial, check capacity and partition boundaries, then record the write
  command, hashes and result. Do not try to clear the current read-only state
  before the package passes pre-flight.
- Label each result as implemented, built, host-tested, virtually validated, boot-tested, physically validated or measured, with its exact scope. See [`docs/ARCHITECTURE.md`](ARCHITECTURE.md), [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md) and [`BUILDING.md`](../BUILDING.md).

## Verification scope

All 67 host tests passed with `PS4_ACK_SOURCE_REQUIRED=1` and the
hash-checked kernel sources. The IOMMU tests use mocked devices.
The host graphics suite passed nine of nine. These checks cover source
and host behavior. Physical GPU, display and Android runtime evidence
remains open.
