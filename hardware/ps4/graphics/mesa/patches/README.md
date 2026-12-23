# PS4 graphics overlays for Android 17

## Product 38 Sea Islands / Liverpool GCN2 fixes (December 22, 2026)

On top of the pinned `ps4-mesa-android17-875160.patch` overlay, Product 38 applies
[mesa3d-ps4-liverpool-gcn2-fixes.patch](../../../../../patches/android17/mesa3d-ps4-liverpool-gcn2-fixes.patch)
to fix three Liverpool GCN2 defects found during an AMD Sea Islands ISA audit:
128 KiB/TCC L2 cache sizing (`ac_gpu_info.c`), 14-bit SDMA 2.0 limits
(`si_sdma_copy_image.c`), and 2-SE VGT workarounds (`si_state_draw.cpp`,
`radv_cmd_buffer.c`, `radv_pipeline_graphics.c`). Physically validated on PS4 Slim
(`0x1002:0x9923`) with smooth 3D Play Store rendering.

## Android 17 boot evidence

The five hashes below also matched the product 12 packed system image.
In the [Baikal capture](../../../../../docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts),
the Mesa EGL path reached the vendor buffer mapper. SurfaceFlinger aborted
after the service manager denied `mapper/minigbm`. The correction belongs in
[device policy](../../../../../device/sony/ps4/sepolicy/service_contexts).
Keep the existing linear buffer contract and overlay pins. Verify mapper
loading, buffer import and flip completion on the next console run.

## Product10 libraries

On 17 December 2026 the pinned overlays reproduced 36 Mesa files and eight
minigbm files on their respective bases. Meson completed 1,487 steps with
Android strict mode and mapper 5. Android checked each prebuilt ELF. The
offline verifier matched the completed record and the installed staging
copies matched these SHA-256 values. Recheck the [packed system image](../../../../../BUILDING.md#integrated-product-build)
after `droid`. These hashes identify this run and can change with build inputs.

| File in `$OUT_DIR/ps4-mesa/prebuilts` | SHA-256 |
| --- | --- |
| `libgallium_dri.so` | `80241590ceb6aa08e668fa7f69e096196db5fbcdfb1e4e9b249f9ec9227be967` |
| `libEGL_mesa.so` | `4141004bdad87cfdbc863a11508d27359a22d97892d9c734afebcf9a4682027a` |
| `libGLESv1_CM_mesa.so` | `9f93a9aa9e308469aa514b6e584bc633bfae43780029b03557599825e9a5b682` |
| `libGLESv2_mesa.so` | `f4b90a61d09733f55718cce9aa6485c3adb2f4ebda598c7985c4afb830ad3190` |
| `vulkan.radeon.so` | `25a307330485a31b2c984dfec0d47f4333836185d73f2e467dd4859d5ab28fef` |

Run `python3 -B hardware/ps4/graphics/mesa/provenance.py --verify "$OUT_DIR/ps4-mesa"`
from the mapped AOSP checkout to check the existing record without rebuilding.
The normal build entry point removes old prebuilts before preparing sources.

## Mesa

`ps4-mesa-android17-875160.patch` is a source overlay for the Android 17 manifest revision `0f75e1b6c1a74142563cebbc254004c984893892`, whose `external/mesa3d` project is pinned at `875160ed32cc5bc32777fa04870a0a57ed38c987`.

The overlay is based on source-level review of `blue0x1/PS4-Multiboot` revision `5ddf74610c054a4e66ab847cf7ad99c47eb87064` and independently inspected PS4 GPU identifiers and register behavior. That reference repository is GPL-2.0; no reference implementation code is copied verbatim. This patch is a separate, hand-adapted change against the pinned Mesa tree. Its source changes register the PS4 Liverpool/Gladius PCI IDs, select the PS4 GFX7 family details, disable RADV HiZ for those families, select MUBUF addressing instead of FLAT global addressing in ACO, and apply the Gladius multi-VGT register workarounds in RADV and RadeonSI.

The current overlay (SHA-256
`c31391f0e4ccdb735d96d8f32e066aa931637e36da3525c266bd6fa325954a22`)
also fixes formatting, tokenizer, mask and initializer warnings in 26 files.
Generate the three-line-context diff with full blob IDs and
`git -c diff.suppressBlankEmpty=true diff --full-index HEAD` to match
`provenance.py`. The product8 binaries predate these edits.

The unexplained RADV meta fast-clear predication hunk in the reference patch was excluded because the reviewed evidence did not establish its failure mechanism. The five staged libraries passed Android ELF inspection and the product8 integrated graphics build. The [NVMe job](../../../../../BUILDING.md#nvme-resume) compares all five prebuilts before resuming the product. GPU execution, display scanout and Android presentation remain unverified.

`provenance.py` applies this exact patch idempotently and records its SHA-256. It refuses to build if the pinned manifest/Mesa revisions differ or if the Mesa working diff is not exactly this overlay. The comparison fixes every diff option that user or system Git configuration could change, uses full blob IDs and ignores only the `index` header lines, so `core.abbrev` does not affect it. It ignores the user's global attributes file and refuses a repository-local `info/attributes` file with rules, because their clean filters could hide edits. It also refuses checkouts with assume-unchanged or skip-worktree entries, and ignored files other than Python bytecode caches, because `git status` and `git diff` do not report them.

`build.sh` removes the previous libraries and build record when it starts, before the source check. It stages into a new directory and only moves the five libraries into `$OUT_DIR/ps4-mesa/prebuilts` after every step succeeds. After Android's ELF checks it rechecks the sources without reapplying either overlay and writes `configuration.json` with the SHA-256 of each staged library. `provenance.py --verify "$OUT_DIR/ps4-mesa"` rejects missing, stale or extra libraries and records made under other pins or Meson options. Run it before packaging the prebuilts.

## Minigbm

The same manifest pins `external/minigbm` to `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471`.
The integrated build uses `ps4-minigbm-android17-ce79bb.patch` (SHA-256
`f4bc0ddcedabc6bcf4c63452d134c5eaf1a8632eb7571421fddf7432384b1a01`).
It preserves the five product8 allocator files and adds three gralloc changes.
The handle size uses the same native header size as the driver. Gralloc0
initializes callbacks in declaration order. Gralloc4 compares validated
unsigned dimensions and uses an unsigned plane index.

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

The product always installs the minigbm allocator and mapper, so
`build.sh` and `provenance.py "$ANDROID_BUILD_TOP"` check this overlay on
every run, whichever targets are named. `--minigbm` is still accepted and
has no further effect. The script checks the effective manifest and source pins before applying
zero-context hunks to a clean base. These hunks depend on the exact base. It verifies the complete tracked diff
and the new file independently of Git staging. Do not apply by line number
to another revision, combine warning candidates with this overlay, or
overwrite local changes on a failed check.

### Known defects while GBM is enabled

Both defects are in `dri_gbm.c` and stay dormant while `libgbm_mesa.so` is
absent. `provenance.py` refuses any Meson configuration other than
`gbm=disabled`, and the build record lists exactly the five libraries above.
Fix both before you package `libgbm_mesa.so` or change that guard.

- **Scanout breaks.** With the library present, `amdgpu_init` registers
  `TILE_TYPE_DRI` combinations with `BO_USE_SCANOUT` for the RGBA and XRGB
  formats, because `dri_query_modifiers` reports none. Client targets are
  then allocated by `gbm_bo_create`. GFX7 RadeonSI does not use modifiers,
  so the handle records `DRM_FORMAT_MOD_INVALID` for a possibly tiled
  layout. PS4 Composer imports only `DRM_FORMAT_MOD_LINEAR` and rejects
  every client target with `-EOPNOTSUPP`. Keep scanout buffers on the
  linear path, or force `MESA_GBM_BO_USE_LINEAR` for `BO_USE_SCANOUT` and
  record `DRM_FORMAT_MOD_LINEAR` only for a buffer known to be linear.
  Setting `debug.minigbm.amdgpu.linear_only=true` also avoids it.
- **Plane sizes can wrap.** `import_into_minigbm` computes each plane size
  as the next offset minus this offset in `uint32_t`, and the last as the
  DMA-BUF size minus its offset. If GBM returned plane offsets out of
  order, the handle would record sizes near 4 GiB. Whether Mesa does so for
  multi-plane AMD DCC layouts is not confirmed. Compute each
  size from the next larger offset, or the DMA-BUF size, and reject any
  offset at or beyond the DMA-BUF size. PS4 Composer accepts one plane
  only, and the PS4 GFX7 families use no DCC planes.
