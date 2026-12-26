# PS4 GPU firmware and initialization status

See the [current hardware checkpoint](HANDOFF.md) for the tested image and
[replay guide](../reproduce/README.md) for the active build procedure.
The historical ACK 6.18.21 investigations below retain their original build context.

**Updated 22 December 2026 (Product 38 · Linux 7.3.0 + SAMU + Mesa GCN2)**
- **Active kernel**: Linux `7.3.0-ps4-boot-test+` (`#14`, SHA-256
  `5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1`), base commit
  `d43da64c7ce678a14384409d1625556551df93d1` with all 5 patches in
  [Product 38](../reproduce/product38/README.md#linux-730-kernel-patch-series).
- **SAMU policy update**: On 2026-12-22 the user explicitly lifted the historical
  no-SAMU prohibition. `android-mainline-7.3.0-ps4-samu-jailstation.patch` and
  `android-mainline-7.3.0-ps4-7.3.4-backports.patch` enable SAMU/JailStation CCP
  (`CONFIG_PS4_CCP`, `CONFIG_PS4_TRNG`) and `linux-ps4-7.3.4` GPU backports,
  physically boot-validated on PS4 Slim (Baikal, `0x1002:0x9923` Liverpool).
- **Mesa3D Liverpool GCN2**: [mesa3d-ps4-liverpool-gcn2-fixes.patch](../patches/android17/mesa3d-ps4-liverpool-gcn2-fixes.patch)
  adds the Sea Islands ISA fixes (128 KiB/TCC L2 cache, 14-bit SDMA 2.0 limits,
  2-SE VGT workarounds) on top of the pinned Mesa overlay; physically validated
  with smooth 3D Play Store Minecraft Bedrock rendering on PS4 Slim.

## Historical ACK 6.18.21 notes (19 December 2026)

**Kernel source:** Android Common Kernel 6.18.21 candidate, local commit
`297a045204af977da9ed0ac4a1241542fa3be9bc` (`ps4-ack-6.18.21-m2`), with
uncommitted IOMMU changes and untracked firmware inputs preserved in the
separate kernel worktree.
**Mesa:** Android 17 r1 manifest `0f75e1b6c1a74142563cebbc254004c984893892`,
`external/mesa3d` `875160ed32cc5bc32777fa04870a0a57ed38c987`, product10 overlay SHA-256
`c31391f0e4ccdb735d96d8f32e066aa931637e36da3525c266bd6fa325954a22`.

See the [current overlay and library hashes](../hardware/ps4/graphics/mesa/patches/README.md).
The earlier product8 overlay hash was
`a3c3218355faeed256ea6e14debbfdf172ec2957bcd4cdf4b323226e3b46846f`.

## Driver binding and the compiled no-SAMU correction

The selected ACK registers AMD vendor `1002` devices `9920`, `9922` and
`9923` as Liverpool and `9924` as Gladius in `amdgpu_drv.c`. The table omits
`9921`. Both PS4 ASICs enter the Sea Islands (CIK) path in
`amdgpu_device.c`. The Product 27 kernel built AMDGPU/CIK into the image,
defaulted `amdgpu_cik_support` to 1, and did not build the legacy Radeon or
Southern Islands drivers. Its observed GPU was PCI function `0000:00:01.0`;
DRM assigned HDMI-A-1 to a CRTC. No SI/CIK loader parameters are needed.

Product 27 reached Android setup and continued submitting page flips. Its
kernel also logged a VMID 15 protection fault from a custom probe that was
part of the prohibited PS4 SAMU path. This is not evidence that SAMU works
under Linux. The probe checker only recognized its expected fault sequence.
It has been removed, and the user has explicitly prohibited the whole SAMU
subsystem.

Product 27 used the Boot 26 ACK snapshot and the
[desktop power and compute guard patch](../patches/kernel/ack-6.18.21-ps4-desktop-suspend.patch).
Its `bzImage` SHA-256 is
`2884f499213883e0395a374893f6529e5b9aff9e0ab7da1c18a7000e28723305`.
The embedded configuration included `CONFIG_PS4_TRNG`; that kernel must not
be reused as a compliant no-SAMU build. The
[no-SAMU patch](../patches/kernel/ack-6.18.21-ps4-no-samu.patch) removes the
PS4 TRNG/CCP Kconfig options and objects, AMDGPU SAMU VMID hooks, and
SAMU-backed Liverpool/Gladius clock and SMU hooks. It keeps CIK, normal
AMDGPU initialization, the PS4 display bridge, and the AC-only power driver.
The patch applies cleanly to the current generated ACK 6.18.21 source
snapshot. `olddefconfig` removed the PS4 TRNG/CCP config symbols, `make bzImage`
completed without compiler diagnostics, and `nm vmlinux` found no PS4 SAMU,
TRNG/CCP or Liverpool SMU/clock symbols. The resulting `bzImage` SHA-256 is
`367d0e578c03635b47ce08dde45d77c5c0154cbf0071cea6faf3bdc215dd9973`. The
active Android product build uses this kernel; no hardware boot has yet
verified it. Removing the custom forced-clock path may change GPU performance,
so clock stability and display performance need a console measurement.

The selected kernel has PS4 Liverpool/Gladius firmware request paths,
ASIC-specific names, Gladius CP revision selection, and register
initialization. AMDGPU is built in (`CONFIG_DRM_AMDGPU=y`); the kernel's
built-in firmware loader uses `CONFIG_EXTRA_FIRMWARE` with
`CONFIG_EXTRA_FIRMWARE_DIR="firmware"`. A separate vendor firmware service
would duplicate that path. If AMDGPU becomes a module, reassess module timing,
firmware search paths, partition placement, init ordering and SELinux first.

The Product 27 image contained 39 configured firmware payloads byte for byte,
including all 25 PS4 GPU files. A read-only parser matched all 39 embedded
payloads against their local input files. This establishes embedding and byte
identity only; it does not establish firmware provenance, licensing, board
applicability, successful hardware loading or GPU operation.

The alternate local `firmware-input-final` set has a matching manifest, but
nine GPU files differ from those embedded in the current kernel: Liverpool
`pfp`, `me`, `ce`, `mec`, `mec2`, `sdma`, and `sdma1`; Gladius `sdma` and
`sdma1`. Different hashes do not establish which set is correct. The
alternate set lacks independently verified source provenance and
hardware/revision applicability. Preserve both sets and do not silently
replace or mix them. This repository is public (proprietary firmware blobs
are permitted); keep only personal data and private signing keys outside Git.

## Driver requirements and per-family mapping

`drivers/gpu/drm/amd/amdgpu/amdgpu_drv.c` recognizes PS4 PCI device IDs
`1002:9920`, `1002:9922`, and `1002:9923` as `CHIP_LIVERPOOL`, and `1002:9924`
as `CHIP_GLADIUS`. The source identifies the Starsha range with Liverpool and
Starshp with Gladius. The project maps Fat/Slim products to Liverpool and Pro
to Gladius; each physical model's exact device/revision and firmware mode
still needs an observed PCI inventory. Keep all IDs enabled and test each
family rather than treating the currently available console as the product
definition.

Southbridge revision (Aeolia, Belize or Baikal) is a separate axis from the
product line and GPU ASIC; this repository has no verified mapping between
them, and Baikal is reported (unverified here) on some Slim as well as Pro
boards. The kernel distinguishes only Baikal from "Aeolia or Belize", by the
PCI device ID at `00:14.4` in `x86_ps4_early_setup()`, and that choice gates
AMD IOMMU detection (see [boot integration](BOOT-INTEGRATION.md)). Record
the `00:14.4` and GPU PCI IDs for each console rather than inferring the
southbridge from its model.

| Family target | Driver-selected ASIC path | Firmware requested by the pinned kernel | Source-level status | Hardware validation |
| --- | --- | --- | --- | --- |
| Original / Fat | Liverpool for IDs `9920`, `9922`, or `9923` | `liverpool_{pfp,me,ce,mec,mec2,rlc,sdma,sdma1}.bin`; `liverpool_refresh_uvd.bin`; `liverpool_vce.bin` | Request and init paths present; embedded in `bzImage` | Not tested |
| Slim | Liverpool for IDs `9920`, `9922`, or `9923` | Same Liverpool set | Shared Liverpool path; exact device/revision mapping is not observed here | Not tested |
| Pro | Gladius for ID `9924` | `gladius_a_{pfp,me,ce,mec,mec2}.bin` or `gladius_b_{pfp,me,ce,mec,mec2}.bin`; common `gladius_rlc.bin`, `gladius_{sdma,sdma1,uvd,vce}.bin` | Both CP sets are requested as alternatives; mode selects one at runtime | Not tested |

The names group firmware by IP block:

- **Graphics command processor:** PFP, ME, CE, MEC and MEC2. `gfx_v7_0_init_microcode()` requests all five; Liverpool has one set. For Gladius it reads register `0x203e` and selects the A or B set from bit 0. Bit 1 separately selects a Gladius golden-register variant in `gladius_apply_golden()`. The driver warns if the Gladius value indicates base mode, which ties this firmware path to loader-preserved GPU state. The values and this dependence need physical confirmation for every supported loader/model combination.
- **RLC:** Liverpool and Gladius RLC firmware is common within each ASIC path. The kernel also contains ASIC-specific RLC register save/restore lists and reset/resume logic.
- **SDMA:** `cik_sdma_init_microcode()` selects ASIC-specific SDMA firmware for engine 0 and engine 1. These are DMA engines and participate in GPU work and memory operations; both firmware files are embedded for each ASIC.
- **UVD/VCE:** the driver declares and selects Liverpool refresh UVD plus Liverpool VCE, or Gladius UVD/VCE. These are media-engine paths. Their presence does not imply a Vulkan dependency or prove video decode/encode operation.
- **GPU virtual memory and memory management:** the inspected source programs VM, page-table and buffer-object behavior through AMDGPU/GEM/VM code and GPU command paths; this audit found no separate Liverpool/Gladius GPUVM firmware blob. This does not establish compatibility with the PS4 IOMMU policy or DMA isolation.
- **Power and clock management:** the ACK driver classifies Liverpool and Gladius firmware loading as direct (`AMDGPU_FW_LOAD_DIRECT`) rather than SMU/PSP loading. Driver tables and routines contain ASIC-specific power-gating, clock and register handling. This source review does not establish every firmware/management dependency inherited from Orbis or a loader, nor safe runtime power transitions.

## Register initialization evidence

The kernel has executable source-level initialization—not just a firmware
directory. `gfx_v7_0.c` contains Gladius common/golden register sequences,
Gladius `var0`/`var1` tables selected from `0x203e`, clock-gating setup, RLC
save/restore registers, Liverpool VGT CAM initialization, and the GFX7
hardware-init sequence. Liverpool and Gladius take different branches where
the ASIC requires it. These arrays are program instructions to the kernel
driver; they are neither raw hardware dumps nor proof that the programmed
values are correct for all board revisions.

No raw register dump files or per-console captured logs for Aeolia, Belize,
and Baikal were found in the inspected canonical and local engineering
artifact locations. Generic register reference PDFs and source tables are not
substitutes for those observations. The reference PS4-EDK2 implementation at
`NarYuki/PS4-EDK2` commit
`88e375b18775db84f09b23845d8a3a0e2564082c` includes a runtime GPU dump routine
and warm-kexec setup, but no resulting captured dump was available. Its
display path binds PCI ID `9923` and uses existing Orbis-trained link/AtomBIOS
state; its reset, IOMMU, MSI and display actions are not a general Linux
initialization recipe, especially for Baikal/Gladius.

The configured REA firmware-region inspection was attempted on a local
Liverpool firmware file but could not run because its Binwalk capability was
unavailable. Therefore no REA-derived firmware-format or register-dump claims
are made. The kernel's firmware parser/build embedding checks below remain
independent local evidence.

## Mesa and Android integration

The pinned Mesa overlay registers the PS4 PCI IDs and Starsha/Starshp family
ranges; selects GFX7 raster configuration; disables RADV HiZ for both PS4
families; uses ACO MUBUF addressing instead of FLAT global addressing; and
applies Gladius four-SE `IA_MULTI_VGT_PARAM` handling in RADV and RadeonSI.
These are source adaptations from the reviewed PS4-Multiboot commit
`5ddf74610c054a4e66ab847cf7ad99c47eb87064`, not verbatim patch copies. The
original repository's four Mesa patch files were inspected through GitHub MCP.
The fixes are compiled, but their asserted hang workarounds and rendering
correctness have not been demonstrated on PS4 hardware.

The current Android product keeps RADV packaged, selects Mesa EGL/GLES, and
retains Composer3, minigbm and DRM/KMS. It does not force HWUI or SurfaceFlinger
to Vulkan and does not publish Vulkan feature/version XML. This is appropriate
until the actual GPU report, Android 17 presentation requirements,
AHardwareBuffer and fence interoperability, and dEQP results are available.
Android 17 AOSP research at `android-17.0.0_r1` confirms that firmware files
for runtime kernel firmware events and kernel modules are handled through
init's firmware handler and vendor/system module-loading paths. That path is
not needed for the built-in AMDGPU setup described above; verify the checked
out AOSP product before any future modular-driver change.

Product10 rebuilt RADV, Gallium, EGL and both GLES libraries with NDK r30,
platform libc++ headers and mapper 5. Android checked all five ELFs.
The recorded digests match the vendor staging copies on NVMe. The kernel
hash still matches the [selected artifact](BOOT-INTEGRATION.md#current-gate-status).
The firmware set has not changed. Test driver initialization independently
from connector discovery, display timing and Android composition.

The earlier Meson build staged x86-64 Android 37 ELF artifacts in the
product8 HDD staging directory at `/mnt/boot28/ps4-native-06a5fc8/out/ps4-mesa/prebuilts`:
`vulkan.radeon.so`, `libgallium_dri.so`, `libEGL_mesa.so`, and both GLES
libraries. `readelf` reports ELF64 x86-64 and the Vulkan driver links the
Android `libdrm_amdgpu`, `libdrm`, `libui`, `libsync`, and platform libraries.
This confirms compilation and inspected ABI dependencies, not successful
Soong image installation, runtime driver loading, GPU execution, presentation,
or Vulkan API/extension support.

## Reproducible checks and next evidence

### Source references

- Local ACK source revision and code locations: commit
  [`297a045204af977da9ed0ac4a1241542fa3be9bc`](https://android.googlesource.com/kernel/common/+log/297a045204af977da9ed0ac4a1241542fa3be9bc/drivers/gpu/drm/amd/amdgpu/gfx_v7_0.c)
  is an unpushed PS4-specific local commit based on Android Common Kernel
  commit [`3938c8d97142d5cf31543aa96f864a2cf832dda0`](https://android.googlesource.com/kernel/common/+/3938c8d97142d5cf31543aa96f864a2cf832dda0/).
  The selected worktree's `amdgpu_drv.c`, `gfx_v7_0.c`, `cik_sdma.c`,
  `amdgpu_uvd.c`, `amdgpu_vce.c`, and `amdgpu_ucode.c` contain the reviewed
  ID, request, revision-selection, initialization and load-type logic. Since
  the PS4 commit is local, use the recorded commit plus source paths to
  identify it; the googlesource log URL may not resolve until that commit is
  published.
- Mesa overlay: [`hardware/ps4/graphics/mesa/patches/ps4-mesa-android17-875160.patch`](../hardware/ps4/graphics/mesa/patches/ps4-mesa-android17-875160.patch)
  against the exact manifest Mesa revision above.
- Reference implementation inventory: [PS4-Multiboot Mesa patches at
  `5ddf74610c054a4e66ab847cf7ad99c47eb87064`](https://github.com/blue0x1/PS4-Multiboot/tree/5ddf74610c054a4e66ab847cf7ad99c47eb87064/patches/mesa).
- Firmware-loading reference: Android 17 r1 AOSP
  [`system/core/init/firmware_handler.cpp`](https://android.googlesource.com/platform/system/core/+/android-17.0.0_r1/init/firmware_handler.cpp)
  and Cuttlefish [`dlkm_loader.cpp`](https://android.googlesource.com/device/google/cuttlefish/+/android-17.0.0_r1/guest/commands/dlkm_loader/dlkm_loader.cpp).
- The GitHub MCP inspected `NarYuki/PS4-EDK2` commit
  [`88e375b18775db84f09b23845d8a3a0e2564082c`](https://github.com/NarYuki/PS4-EDK2/tree/88e375b18775db84f09b23845d8a3a0e2564082c)
  and `blue0x1/PS4-Multiboot` commit above. Lightrion indexed Android 17
  `android-17.0.0_r1` for the init and module-loading source check.

Kernel inputs and output are outside the canonical Git tree:

- Source: `$HOME/BOOT28-work/ack618-297a-build/source`
- Output: `$HOME/BOOT28-work/ack618-297a-build/out`
- Firmware: source `firmware/` directory (untracked; preserve)
- Resolved config: `out/.config`, SHA-256
  `a8479debb1c7e86b25c66e718a1f6551ff3426aa0eeceb1d11a22311daf43762`
- Toolchain: Clang `23.1.7`; `make ... kernelrelease` reports
  `6.18.21-ps4-boot-test+`
- Kernel: `out/arch/x86/boot/bzImage`, SHA-256 shown above; `vmlinux` SHA-256
  `c93bf433a9fe50401a6e2e1d1324837c31b240d418731590f2ccb95fbc0c8a5a`

The source config sets `CONFIG_DRM_AMDGPU=y`, `CONFIG_DRM_AMDGPU_CIK=y`,
`CONFIG_DRM_AMD_DC=y`, `CONFIG_FW_LOADER=y`, and the embedded firmware list.
The kernel compiled and the artifact passed the firmware-table comparison.
The kernel was boot-tested on Baikal with product 12. The separate worktree retains its local IOMMU changes and untracked firmware. GPU acceleration remains unmeasured.

Next checks should preserve this build and source state:

1. Compare the packed Vulkan and GLES artifacts to the pinned library hashes on each image pass. Preserve the outputs per `requests.md` §6.
2. Recover authoritative provenance and exact Aeolia/Belize/Baikal applicability for the nine differing firmware files. Keep firmware bytes out of Git.
3. On each hardware family, capture PCI IDs/revisions and read-only AMDGPU probe, firmware-load, IP-block, reset, IOMMU/DMA and KMS/HDMI logs. Capture register snapshots only through a validated read-only procedure and compare with driver expectations; do not write register sequences experimentally.
4. Run Vulkan enumeration and conformance/runtime tests and equivalent RadeonSI/GLES tests on hardware; validate allocator imports, DMA-BUF, sync fences, Composer3 and SurfaceFlinger independently.
5. Validate cold boot and reset/resume separately. Require separate authorization for physical tests.

There is no source-supported kernel, Mesa, or firmware-loader defect identified
that justifies another code change in the active build inputs. The actionable
issue is qualification: exact firmware provenance/revision mapping and
cross-family runtime evidence remain open. Do not replace verified source paths
with unverified firmware or synthetic register values.
