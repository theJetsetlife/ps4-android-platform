# PS4 graphics overlays for Android 17

## Mesa

`ps4-mesa-android17-875160.patch` is a source overlay for the Android 17 manifest revision `0f75e1b6c1a74142563cebbc254004c984893892`, whose `external/mesa3d` project is pinned at `875160ed32cc5bc32777fa04870a0a57ed38c987`.

The overlay is based on source-level review of `blue0x1/PS4-Multiboot` revision `5ddf74610c054a4e66ab847cf7ad99c47eb87064` and independently inspected PS4 GPU identifiers and register behavior. That reference repository is GPL-2.0; no reference implementation code is copied verbatim. This patch is a separate, hand-adapted change against the pinned Mesa tree. Its source changes register the PS4 Liverpool/Gladius PCI IDs, select the PS4 GFX7 family details, disable RADV HiZ for those families, select MUBUF addressing instead of FLAT global addressing in ACO, and apply the Gladius multi-VGT register workarounds in RADV and RadeonSI.

The unexplained RADV meta fast-clear predication hunk in the reference patch was excluded because the reviewed evidence did not establish its failure mechanism. The five staged libraries passed Android ELF inspection and the product8 integrated graphics build. The [NVMe job](../../../../../BUILDING.md#nvme-resume) compares all five prebuilts before resuming the product. GPU execution, display scanout and Android presentation remain unverified.

`provenance.py` applies this exact patch idempotently and records its SHA-256. It refuses to build if the pinned manifest/Mesa revisions differ or if the Mesa working diff is not exactly this overlay.

## Minigbm

The same manifest pins `external/minigbm` to `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471`.
The integrated build uses `ps4-minigbm-android17-ce79bb.patch` (SHA-256
`c6f1acf8686f9f6c78fa3f3ecb31b110bb4a6f467587339f7bac948f285d9423`).
It reproduces the allocator sources used by the product8 prerequisite build.

The read-only [BOOT28 patch set](https://github.com/theJetsetlife/googlebook-android-ps4/tree/cf5b843aa2cf809fde5f481b46f80a1c175fde3d/patches/aosp17)
provided the two changes below. The consolidated patch was regenerated
from the pinned project after applying both changes to isolated files
and comparing them byte for byte with all five live inputs.

- `0005-minigbm-amdgpu-linear-backend.patch` from `81ee8bafb45f3095afdd7ae70387e7de003451c1`
  registers the dumb-buffer fallback in builds without `DRV_AMDGPU`.
- `0006-minigbm-amdgpu-mesa-gbm-allocator.patch` from `471500b8f4ba9fb26ef7a53851a249d3d6a797c3`
  adds B Honey's AnyBook allocator integration, including `dri_gbm.c`.
  The legacy `0020` diff duplicates this change and is excluded.
  Preserve the source notices and [BSD terms](minigbm.NOTICE) with distributions.

The selected `libminigbm_gralloc` defines `DRV_AMDGPU`. Its staged ELF
exports `backend_amdgpu`. The current Mesa build disables GBM and does
not package `libgbm_mesa.so`. Without that optional library, `amdgpu_init`
keeps linear combinations and skips tiled registration. PS4 Composer
currently accepts only single-plane linear scanout. Verify DMA-BUF
sharing, modifiers, fences and display on each family separately.

Use the integrated build or `provenance.py "$ANDROID_BUILD_TOP" --minigbm`.
The script checks the effective manifest and source pins before applying
zero-context hunks to a clean base. These hunks depend on the exact base. It verifies the complete tracked diff
and the new file independently of Git staging. Do not apply by line number
to another revision, combine warning candidates with this overlay, or
overwrite local changes on a failed check.
