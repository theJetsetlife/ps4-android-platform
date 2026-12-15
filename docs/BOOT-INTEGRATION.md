# PS4 kernel and Android boot integration

This separates independent kernel compilation from Android boot-image packaging. It was source-checked on 2026-12-15 against the canonical PS4 product, the pinned legacy BOOT28 source records, the local Android 17 r1 manifest and Cuttlefish boot configuration. This document does not claim a canonical kernel or Android image build; each build must be recorded against its own pinned inputs.

## Current facts

| Area | Verified state | Integration consequence |
| --- | --- | --- |
| Canonical product | ps4_android-cp2a-eng uses Android desktop product inheritance and PS4 graphics modules. BoardConfig.mk sets TARGET_NO_KERNEL and TARGET_NO_BOOTLOADER to true; product configuration disables boot, init_boot, vendor_boot and recovery images. | Component integration is present, but there is no kernel input or boot-image product wiring. |
| Ruby Desktop | The canonical product does not import vendor/gb01/ruby/ruby.mk. The documented 17068098 recovery archive and extracted partitions already exist on the local build drive. The legacy product treats Ruby as a compatibility input for desktop functionality, GMS and Chrome. | Ruby inputs are available for verification, but Ruby is not active in the canonical product yet. This is an integration task and a stop condition for a full-system image, not permission to remove Ruby. |
| Older Ruby bundle | The legacy candidate016 image lock is separate from recovery build 17068098; its recorded image hashes must not be applied to the newer files. | Use sources.json and the local 17068098 source-input manifest for the newer recovery. Never mix assets or hashes between releases. |
| Legacy kernel evidence | The legacy cleanroom HEAD is cf5b843aa2cf809fde5f481b46f80a1c175fde3d. Its latest README selects Android common 6.18.21 and says the 7.3.0 rebase was not adopted. Its source lock pins ACK base 3938c8d97142d5cf31543aa96f864a2cf832dda0 (android17-6.18-2026-06_r52). | 6.18.21 is the leading candidate to review for this product, not yet an integrated kernel. Verify its source, patch/config/firmware inputs and compatibility in a clean checkout before selection. |
| Kernel config reference | Legacy `googlebook/kernel-config/README.md` says its Android base fix was compared against the `b/android-6.12` config because the pinned 6.18 files were empty placeholders; it adds `CONFIG_INET_DIAG` by hand. AOSP MCP search for Android 17 r1 returned 6.6 x86_64 conditional requirements, and no 6.18 file. | These are useful clues about `netd`/`system_server` needs, not a validated Android 17 / ACK 6.18.21 reference set. Pin and inspect the actual kernel-config source before deciding required symbols or applying the legacy fragment. |
| Separate 7.3.0 work | Legacy inputs use base f560422e05b78b2bd66b55ff70e3a4de104e0c65, tree 3e3127ff3ff86cb126f70f680e676a05d66a00f0 and a different PS4 patch series. A 2026-12-13 report says it reached Android init, while the legacy README says that rebase was not adopted. | Keep this as historical experiment and diagnostic evidence. It does not supersede the 6.18.21 target or prove startup-menu/display success. Preserve the dirty local 7.3 source tree. |
| AOSP image mechanics | The AOSP MCP read of `device/google/cuttlefish/shared/BoardConfig.mk` at `android-17.0.0_r1` confirms a default Cuttlefish kernel use of 6.12 (product-overridable), `TARGET_KERNEL_PATH`, `PRODUCT_COPY_FILES += $(TARGET_KERNEL_PATH):kernel`, kernel module paths, boot header v4, init_boot header v4 and DTB input. The local manifest pins Android 17 r1, but local Cuttlefish and Soong trees have uncommitted changes. | This is a virtual-device example, including its virtio modules, DTB and AVB/test-key assumptions. Use it to verify AOSP build variables only; it does not establish the PS4 loader format, kernel, partition map or security policy. |
| AOSP RAG MCP | Initial review failed DNS. A follow-up successfully queried the MCP and confirmed `android-17.0.0_r1`. It surfaced Android 17 kernel-config XML for Linux 6.6 with x86_64 requirements, but no 6.18 entry. | Use the Android 17 result as a cross-check only. It does not replace the kernel/config source pinned with ACK 6.18.21; do not transplant 6.6 settings into the selected kernel. Local Cuttlefish sources remain modified. |

## Ordered integration workflow

### 1. Lock the source inputs

- Confirm the canonical Git remote, branch, clean status, commit and product target.
- Record the exact Android 17 r1 manifest and the revisions of the product, framework interfaces, Cuttlefish reference and build tools used for the build.
- Read the legacy repository at a pinned commit. Compare its README, source locks, kernel manifests, patches, build scripts, boot reports, Ruby integration and service inventory before reusing any source.
- Preserve existing dirty worktrees and artifacts. Build only from a new clean checkout or a reviewed source snapshot whose base, local changes, untracked inputs and hashes are recorded.
- Keep proprietary Ruby images, private signing keys and user data outside Git. Store only safe import metadata and local hashes in the build record.

### 2. Integrate Ruby without losing the desktop

- Follow the legacy clean-room instructions in docs/BOOT28/CLEANROOM-BUILD.md. The documented recovery is the official Googlebook Ruby image for build 17068098; check the archive against the pinned ZIP SHA-256 in googlebook/sources.json.
- Verify the extracted 17068098 partitions against the matching local source-input manifest and image checksums. The candidate016 lock refers to an older set and is not a substitute for the newer build's manifest.
- Review the legacy product import and each package/property it contributes. A conditional import that silently does nothing is not proof that Ruby is present; verify the evaluated product graph and generated package/property lists.
- Inventory Ruby desktop, GMS/Chrome, input, audio, native bridge, APEX and vendor service dependencies. Compare ABI, linker namespace, Jaguar CPU baseline, init services, VINTF declarations and SELinux policy against Android 17 and PS4 hardware.
- Keep Ruby service contracts and desktop behavior. Adapt only dependencies shown to be ChromeOS-specific or incompatible with PS4, and record evidence for each adaptation. Do not silently disable a service, fabricate hardware state or replace Ruby with a generic desktop.
- Confirm the resulting product includes the expected Ruby inputs before calling an assembled image a full system candidate.
- Ruby compatibility is a complete-product requirement. It does not gate independent Kbuild, Mesa, HAL or focused AOSP module work.

### 3. Select and qualify one kernel line

- Compare the legacy 6.18.21 ACK line with the separate 7.3.0 experiment. Use the latest legacy source lock and handoff as evidence, then inspect the actual commits and changes.
- For the chosen line, pin the ACK base, complete PS4 patch series, final source tree, config and fragments, kernel toolchain, firmware source and hashes, and expected kernel/module outputs.
- Verify the PS4 kernel configuration against the selected source and Android 17 requirements. Confirm built-in versus modular boot-critical drivers, firmware lookup paths, initramfs needs and module partition requirements.
- Inspect and preserve dirty tracked/untracked work. Use a clean checkout or a reviewed reproducible snapshot that records every carried change; do not build from an unreviewed dirty source tree. Do not merge the 7.3 changes into the 6.18 line by assumption.
- A qualifying Kbuild needs only the pinned source/patch provenance, reviewed source state, PS4 config/compiler target and focused validation defined in the kernel gate below. Ruby, Android product inheritance, the PS4 loader and boot-image packaging are not prerequisites.
- A successful kernel build proves compilation for the selected source/config/toolchain only; it does not prove PS4 boot or hardware compatibility.

### 4. Establish the PS4 packaging contract

- Confirm the actual PS4 loader's required artifact format and the relationship between that artifact and Android boot, init_boot, vendor_boot, recovery and vbmeta images.
- Confirm the partition map, image sizes, boot header version, kernel command line, bootconfig, ramdisk contents, fstab, init selection, AVB policy and signature requirements from the current product evidence.
- Verify Android 17 product variables and build targets in the exact local AOSP r1 source. Cuttlefish's kernel copy path and header version are comparison points only.
- Wire the selected kernel into the product only after the artifact path is understood. Keep the PS4-specific loader outside AOSP image generation when that is what the verified boot chain requires.
- Never carry forward the legacy permissive SELinux boot argument or an unverified fstab/partition assumption. Preserve enforcing policy and AVB unless a specific, evidenced hardware requirement says otherwise.

### 5. Define artifact checks before generation

For Kbuild, record these expected results:

- Kernel version, architecture, selected config and config hash.
- PS4 drivers/config features, firmware file list and hashes.
- Kernel and module output paths, expected artifacts and provenance record.

For Android image packaging, separately record:

- The product graph includes the intended kernel/ramdisk/module inputs. A complete desktop product also includes the verified Ruby compatibility inputs.
- Each image's expected components, header, size and AVB metadata; inspect with the boot-image and AVB tools from the pinned source tree.
- The downstream PS4 loader input and structural validation. A successful `m bootimage` does not prove the PS4 loader accepts that artifact.

## Independent kernel build gate

Kbuild may start when these kernel-specific inputs are verified:

1. Kernel revision, source provenance and the complete applicable PS4 patch series are pinned.
2. Existing work is inspected and preserved; the build uses a clean checkout or reviewed reproducible source snapshot.
3. The PS4 config, compiler target and required firmware inputs are defined.
4. Focused config validation, Kbuild command, output path and artifact checks are recorded.

Use native Kbuild after these gates pass. The existing `tools/kernel/check_fragments.py` verifies requested config settings against the resolved `.config`; it does not replace a build. Let Kbuild own its output directory and do not edit generated files. Record command, exit code, log, source/config hashes and resulting artifact hashes.

## Android image packaging gate

Boot-image experiments have a separate gate: verify Android 17 product wiring and exact kernel/ramdisk/module inputs; establish the PS4 loader, partition, boot arguments, AVB and signature contract; define image inspection and output checks; and keep proprietary/signing inputs out of Git. Ruby is required before calling a complete desktop image a product candidate, but isolated packaging experiments may proceed with their exact inputs verified. Use native Android build targets only after checking the target names/dependencies in the selected AOSP revision. Let Soong/Kati/Ninja own outputs; do not edit generated `out/` files.

Static artifact inspection comes before runtime checks. QEMU is optional, secondary verification and cannot establish PS4 hardware support. Physical boot/deployment requires separate explicit authorization; this document does not grant it. Once authorized, narrowly scope initial diagnostics to whether the system reaches the Android startup menu. Full desktop testing follows as a separate stage. A kernel build, Android boot image, kernel init log, SurfaceFlinger startup and visible physical desktop are separate milestones.

## Current gate status

- Source identity: canonical product confirmed; exact AOSP source staging for the latest canonical commit remains to be refreshed and recorded.
- Ruby recovery source: verified; the 17068098 archive matches its pinned SHA-256, all 11 partition files match the local source-input manifest and checksum file, and GBVENDOR matches its recorded hash. The images remain local and were not copied to Git.
- Ruby product import: blocked; no Ruby import is present in the canonical product or staged Android source reviewed.
- Kernel selection: review pending; legacy evidence favors ACK 6.18.21, while 7.3.0 is a distinct unadopted experiment. Existing legacy kernel builds remain historical evidence until their complete source/config/toolchain inputs are qualified for reproducibility.
- PS4 boot packaging: blocked; the active product has no boot-image wiring or verified loader-to-image contract.
- Canonical Kbuild: qualification/build status must be recorded independently of Ruby and boot packaging.
- Android boot-image generation: not started in the canonical product; product wiring and the PS4 packaging contract remain open.

Resolve kernel-specific gates before Kbuild and image-packaging gates before Android boot-image targets. Do not make either depend on the other's unrelated prerequisites.

## Verified Ruby source inputs

The official 17068098 recovery archive at the URL in the legacy source lock has SHA-256 080aebdb4a0e823b9d3735c7334046cc49cc292fcb73609c34ab4cf377d250f3. The local archive matched this value. All 11 extracted partition images matched both the local BOOT28 source-input manifest and its SHA256SUMS file. The separately extracted GBVENDOR image matched SHA-256 e401b0a860cef47ee8b95ed1b969798ece2f46452afcd17e9ff559c0ffe0abc3. These files stay outside Git.

Use this newer build as the preferred Ruby input. The legacy candidate016 image lock is from a different image set and must not be used to verify or assemble the 17068098 partitions.
