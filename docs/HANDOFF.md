# Engineering handoff

## Current checkpoint

**December 26, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#28` (slot `_b`, live OTA validated) · ps4-abl 2.0 + A/B OTA + Mesa RADV ASTC→BC3**

### Stability audit — 2026-12-27

The current working-tree kernel artifact is build `#32`, SHA-256
`94ec4455a0bf80a23931e5b6c50b63ebe8317189a2a8b35e297c06ff7f6716ce`; the
prebuilt README still records `#24`, while the checkpoint below records the
last Product 38 `#28` validation. A retained local output artifact is byte
identical. Its embedded config SHA-256 is
`f99d281c53015cc883da2098014d3873539a48e01acb0fa016713f6126eca3ea`; metadata
identifies Android Clang 20.0.0 based on r547379. The matching source worktree
is based on `d43da64c7ce678a14384409d1625556551df93d1` but has 49 tracked
changes and 13 untracked files. There is no #32 build log or clean, ordered
source snapshot connecting those changes to the image. This is partial
provenance evidence, not reproducibility or qualification; do not treat this
binary as the validated `#24` or `#28` image.
During read-only Kbuild inspection, a host-toolchain mismatch regenerated some
derived config files in that retained output directory. The `.config` file was
restored byte-for-byte to the config extracted from the image; do not use the
directory's other generated config headers as build evidence.

Host verification passed after syncing the mount verifier with the current
init memory settings: `python3 -B -m unittest discover -s tools/tests`
(155 tests, 7 skipped), `python3 -B tools/check_docs.py`, and
`python3 -B reproduce/check.py`. No ADB device was attached during this audit,
and the updater has no device exercise or physical validation. The targeted
`Ps4SystemUpdater` module build did complete successfully in the preserved
AOSP output; its APK is
`out/target/product/ps4/system/system_ext/priv-app/Ps4SystemUpdater/Ps4SystemUpdater.apk`
with SHA-256
`af7f9af87c33f73db6650a9228e7c4ad59b21aebf405f4bd2a87d383443cd584`.
This is a module-only host build, not an integrated Product 38 image build.
The product fragment now has a tested, explicit ADB mode switch: the default
eng/userdebug path remains authenticated (`ro.adb.secure=1`), while a private
eng/userdebug bring-up build may set `PS4_ADB_AUTH_REQUIRED=false` to select
`ro.adb.secure=0` with the existing TCP listener on port `5555`. The makefile
test covers both modes and rejects that switch for `user` builds. This source
configuration has not yet been included in a rebuilt Product 38 image or
exercised on a console. `tools/verify_product.py` now requires the explicit
`--allow-unauthenticated-adb` option before accepting `ro.adb.secure=0`; the
default verifier remains fail-closed for authenticated images.
The kernel, Wi-Fi, graphics, and memory changes have no new integrated Product
38 build or physical validation. The `#32` kernel config
has `CONFIG_SYNC_FILE=y` but `CONFIG_SW_SYNC` disabled. The Composer KMS path
returns page-flip events rather than a sync-file out-fence, so it waits for
flip/vblank completion
before returning the HWC present fence. This is correct but can add one refresh
interval. The graphics C host suite passes 10/10; the Composer C++ target and
live frame pacing remain unverified.
The updater now reserves one operation at a time through the asynchronous
UpdateEngine completion callback, exposes cancellation as a separate state,
and checks staged-update state before honoring a reboot notification. Download
resume releases and reacquires its operation reservation; the scheduled-check
preference controls a persisted, network-constrained JobScheduler job and
cancels legacy alarms; failed UpdateEngine callback binding fails closed; and
callback-driven service notifications are marshalled to the main thread. The
app offers no automatic reboot path. These changes are source-reviewed but
have not been compiled or exercised on a device.
The next stability gate is resolving the kernel source snapshot and build
record, then running the integrated Product 38 image build before making
runtime claims.

The preserved `/mnt/boot28/cleanroom/android17-full` AOSP staging tree is not a
Git checkout. Its `device/sony/ps4/ps4_android.mk` predates the current
ADB-auth switch (and still contains the removed HWUI cache properties), so its
existing output cannot be treated as a build of this working tree until the
board sources are restaged. A separate stopped Kbuild process in
`/mnt/boot28/pw3-kernel` is building an ARM64 `Image`, not the Product 38 x86
`bzImage`, and has produced no completed `Image` artifact; it is not evidence
that the integrated PS4 build finished.

`tools/build_product.sh` previously rejected Product 38's declared Linux 7.3
kernel because its guard expected historical ACK 6.18.21. The guard now
requires the 7.3.0 release prefix. `bash -n` and the script's x86 bzImage
release parser pass on the current `#32` prebuilt; this does not qualify its
source or boot behavior. The output tree is 129 GiB with 23 GiB free. The
targeted updater build completed successfully against that tree (209
Soong/Ninja steps; see `out/ps4-updater-build-resume.log`). A full product
build still needs an incremental-space estimate and additional headroom.

An Android 17 source audit found the configured `ro.hwui.*cache*` properties
have no consumers in the checked HWUI/framework source, so those eleven
entries were removed from `ps4_android.mk`. The configured SurfaceFlinger and
lmkd property names are present in the checked Android 17 source. Their
runtime effects remain unmeasured on PS4 hardware.

### Aeolia Wi-Fi gate

The working-tree `BoardConfig.mk` removes the prior
`initcall_blacklist=mwifiex_sdio_init` workaround. Android 17's
`WifiNative.handleIfaceCreationWhenVendorHalNotSupported()` only returns the
configured `wifi.interface` name (`wlan0`); it does not initialize or repair
the kernel driver. The available candidate kernel source checkout has no
working-tree changes under `drivers/net/wireless/marvell/mwifiex`, and it is
not proven to be the source snapshot for `#32`. Therefore there is no source
or build evidence that `#32` fixes the Aeolia `mwifiex_sdio` boot issue. Keep
Wi-Fi and Aeolia boot behavior unqualified until the image-to-source mapping
is established and a boot log confirms the driver no longer blocks Android.

The other reported console is **Belize B0**, southbridge value `0x20200`.
`googlebook-loader-elf` extracts `(sb_val >> 16) & 0xf`, so this value maps to
family `2` (`SB_BELIZE`); `ps4-abl` carries that as `belize`. The candidate
kernel worktree has explicit Belize PCI-ID matches in the southbridge and
xHCI drivers, while its early platform detector distinguishes Baikal from the
combined Aeolia-or-Belize path. No B0-specific branch is present in those
paths. This establishes source-level coverage for generic Belize handling,
but does not prove the `#32` kernel image contains the candidate code or boots
this Belize B0 console. Android 17 init queues the `shutdown` trigger before
its final reboot call, and the local PS4 rc binds that trigger to
`ps4-abl-kexec`; kexec-versus-poweroff still needs physical capture.

The reboot failure path is fail-stop: if `kexec_file_load` fails, the userspace
loader logs and returns, Android init continues to its reboot syscall, and the
candidate PS4 kernel restart hook halts when it finds no loaded image or a
failed kexec. That can leave HDMI dark and look like the console powered off;
it is not a successful Android reboot. Netconsole is needed to distinguish
that path from a successful handoff. The kernel candidate is unqualified, so
this remains source-level evidence.

The original PS4 (`CUH-1115A`, Aeolia, 9.00) is running **slot `_b`** updated
over-the-air from Internet Archive (`https://archive.org/download/ps4-android17-ota/`):
Android 17 (`7.3.0-ps4-boot-test+ #28`, `SELinux=Enforcing`, `slot=_b`,
`dm-verity` active on `system_b`, `ro.boot.verifiedbootstate=green`,
`ro.boot.flash.locked=1`, `ro.oem_unlock_supported=1`,
`ro.boot.hypervisor.vm.supported=0` via live CPUID SVM probing — confirmed
hardware-disabled on `CUH-1115A` `DG1002FGF84HT` even with `MSR 0xc0011005`
bit 34 = 1 and `MSR 0xc0010114` `SVMDIS=0`). `update_engine` streamed all
1,946 payload operations (`boot_b`, `init_boot_b`, `recovery_b`, `system_b`,
`vbmeta_b`), verified all 5 partition hashes + `otacerts.zip`, marked slot `_b`
active, and `update_verifier` marked slot `_b` successful (`b_succ=1`) at
`sys.boot_completed=1` (28 s boot). Mesa RADV **ASTC → BC3** hardware-compressed
transcoding (`mesa3d-radv-astc-bc3.patch`, `vulkan.radeon.so` SHA-256
`842103e31f5602a9a17bffdc0bdecf0113150f6af102b17be9a06c8c2649542b`) is live on
slot `_b`.

Rebooting and A/B OTA transitions are exclusively kexec-based
([OTA & Bootloader architecture](OTA-AND-BOOTLOADER.md),
[reboot path](BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux)). On live hardware
testing of `adb reboot bootloader` with kernel `#23`, Android `init` wrote
`bootonce-bootloader` to `misc`, `ps4-abl-kexec` verified AVB (`slot _a recovery: OK`)
and loaded the target kernel+ramdisk cleanly (`exited with status 0`), and the
kernel entered `ps4: restart: executing the kernel ps4-abl loaded`, before
powering off after `Synchronizing SCSI cache`. Kernel `#24`
([android-mainline-7.3.0-ps4-kexec-reliability.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-reliability.patch))
fixes all six root-caused handoff defects and is now flashed and boot-validated;
live kexec transition matrix testing on `#24` is the next physical check.

| Status | What |
| --- | --- |
| Physically validated on PS4 Fat (CUH-1115A, Aeolia) | `ps4-abl 2.0` payload with dynamic CPUID `SVM` detection (`androidboot.hypervisor.vm.supported=0` on 28nm Aeolia where AMD-V is silicon-fused off, `1` on Baikal/Slim); kernel `#24` Android 17 boot (`SELinux=Enforcing`, `dm-verity` verified, `slot=_a`, `verifiedbootstate=green`, `flash.locked=1`, 0 `bootanim` AVCs); `IBootControl` + `update_verifier` slot `_a` success marking; `IOemLock` + `OemLockService` + `PersistentDataBlockService`; `update_engine` + `Ps4SystemUpdater` (`u:r:ps4_updater_app:s0`, priority 100 over GMS, Internet Archive `@android-ota-updates` endpoint); `IDrmFactory/clearkey`; HDMI screen recording (`debug.stagefright.c2inputsurface=-1`, `1920x1080` AVC MP4); Mesa RADV exact 3,072 MiB `DEVICE_LOCAL` VRAM heap (`mesa3d-ps4-radv-vram-heap.patch`, zero leak on 40-iter `x86_64` & ARM64 Vulkan probes); Mesa RadeonSI `si_utrace_fini` / `u_trace_fini` NULL-deref fix (`mesa3d-radeonsi-utrace-fini-null.patch`, `libgallium_dri.so` live); Berberis `libberberis_proxy_libvulkan.so` NULL out-struct guard (`berberis-vulkan-nullable-holder.patch`) + quiet hot-path logging (`openbook_bridge_check` 4/4 PASS); Berberis ARM64 non-FMA3 (`!host_platform::kHasFMA`) JIT (`libberberis_arm64.so` live, zero FMA3 `0x1f......` JIT breaks); `ps4-abl-kexec` shutdown AVB verification + `kexec_file_load` + `frp_persist` AVC removal (`0e905c04...` live); `vendor_mesa_prop` + `vold` `super_block_device` SELinux cleanup |
| Built & host-tested (pending live `#24` kexec run) | Kernel `#24` Linux→Linux `kexec` handoff fixes (patch 14: `< 0x7efe8000` low-RAM kexec cap, early GPU IH/CP/RLC/MEC/SDMA halt + `0x30005` GRBM reset before `disable_iommus()`, preserved PCI Bus Master on `00:00.*`/`00:01.*`/`00:14.{4,6}`, `sky2` D0 retention, Aeolia/Baikal HPET shutdown, drained ICC LED reply) |
| Open hardware validation | Full live `kexec` transition matrix (`System ↔ Bootloader ↔ FastbootD ↔ Recovery ↔ Rescue`) on kernel `#24` (CUH-1115A), end-to-end live A/B OTA slot `_a → _b → _a` reboot, and PS4 Slim (`CUH-2215B` Baikal) hardware validation |

| Artifact (verified on live PS4 Fat slot `_b` via Internet Archive OTA `ps4-android17-ota`) | SHA-256 |
| --- | --- |
| Linux `7.3.0-ps4-boot-test+` `#28` `bzImage` (patches 1-15; live on slot `_b`) | `35d41ccc670c2e846ccb210896f046c524bf1e9990ae215ce8ab935e3ead7593` |
| `vulkan.radeon.so` (Mesa RADV ASTC→BC3 4x VRAM patch; live on slot `_b`) | `842103e31f5602a9a17bffdc0bdecf0113150f6af102b17be9a06c8c2649542b` |
| `boot_b` (`boot.img`, 128 MiB v4 + AVB hash footer; OTA slot `_b`) | `8a308ab47d2fdbc7bfd1376bfdcedf4532736b2078ae5ae22ab28fc7dfcad3de` |
| `vbmeta_b` (`vbmeta.img`, SHA256_RSA4096; OTA slot `_b`) | `c2b809255c39e10883ef30022108508cf7b0315866259921a7534b7dc26cb740` |
| `system_b` (`system.img`, 3.7 GiB EROFS + AVB hashtree; OTA slot `_b`) | `c683ebc1531e707cd541361b3eab50117c491643da60e4a5a14c494d38b369f8` |
| `init_boot_b` (`init_boot.img`, 16 MiB; OTA slot `_b`) | `4f1ab02dfc196f5d35edfdb1db3fcf459b0d0fb530d70acc3bd3eabe01022b05` |
| `recovery_b` (`recovery.img`, 32 MiB; OTA slot `_b`) | `91a05f704de59c39ca18f7a2daacc4f2044b28c81873b7c24dfd4daa735915d3` |
| Linux `7.3.0-ps4-boot-test+` `#24` `bzImage` (patches 1-14; superseded) | `a675a50f613edb83704eb66f1e3455869ecb9cd32c28bda075a1f6c1c878065b` |

### Changes since the December 24 checkpoint

- **Boot loop fixed**: Ruby's `DisplayCaptureService` shares `android.uid.system`
  and must carry the platform signature;
  [stage_ruby_apps.py](../tools/stage_ruby_apps.py) re-signs apps in a platform
  shared user with the platform key.
- **Complete kexec bootloader, Recovery, Fastboot/FastbootD, OEM unlock, and A/B OTA**
  ([OTA-AND-BOOTLOADER.md](OTA-AND-BOOTLOADER.md)):
  - `ps4-abl 2.0` ([device/sony/ps4/ps4-abl](../device/sony/ps4/ps4-abl), synced by
    [sync_ps4_abl.py](../tools/sync_ps4_abl.py)) with Linux-hosted HDMI OEM
    bootloader UI & TCP 5554 Fastboot (`ps4-abl-bootloader`, `is-userspace=no`),
    FRP SHA-256 OEM unlock enforcement, locked AVB pre-relock verification,
    `fastboot boot`, snapshot-merge safety guard, `boot-rescue` (`init` patch
    [init-reboot-rescue-target.patch](../patches/android17/init-reboot-rescue-target.patch)),
    and persistent `misc` diagnostics (`PDLG`).
  - Native Android 17 A/B OTA (`AB_OTA_UPDATER := true` over `boot`, `init_boot`,
    `recovery`, `system`, `vbmeta`), `com.android.hardware.boot` +
    `android.hardware.boot-service.default_recovery`, `update_engine`,
    `update_engine_sideload`, `update_verifier` (on `sys.boot_completed=1`),
    `bootctl`, `android.hardware.oemlock-service.ps4` ([hardware/ps4/oemlock](../hardware/ps4/oemlock)),
    and `Ps4SystemUpdater` ([device/sony/ps4/updater](../device/sony/ps4/updater))
    targeting Internet Archive (`@android-ota-updates`) with Google Drive fallback.
  - Kernel patches 13–14
    ([android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch),
    [android-mainline-7.3.0-ps4-kexec-reliability.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-reliability.patch))
    for PS4 Slim (Baikal) kexec MSI/bus-master shutdown and full Aeolia/Baikal
    Linux→Linux kexec handoff hardening (`#24`).
  - Live QA graphics & native-bridge fixes (`#24` system image): Mesa RADV exact
    3,072 MiB VRAM heap, Mesa RadeonSI `u_trace_fini` NULL-deref fix, Berberis
    nullable Vulkan holder guard + non-FMA3 Jaguar ARM64 JIT, and `ps4-abl-kexec`
    `frp_persist` / `bootanim` SELinux cleanup.
  - Official AOSP release/signing tooling ([tools/release](../tools/release)) and
    automated qualification tests (`test_boot_transitions.py`, `test_ota_lifecycle.py`,
    `test_release_pipeline.py`).
- **ClearKey AIDL DRM** ([DRM-INTEGRATION.md](DRM-INTEGRATION.md)): added
  `android.hardware.drm-service.clearkey`, `sepolicy/hal_drm_clearkey.te`, and
  [tools/check_drm.sh](../tools/check_drm.sh).

### Next physical checks

1. Resolve source and build provenance for candidate kernel `#32`
   (`bzImage` SHA-256
   `94ec4455a0bf80a23931e5b6c50b63ebe8317189a2a8b35e297c06ff7f6716ce`) and
   rebuild it reproducibly before qualifying the image.
2. After flashing the full-disk raw image, verify Android reaches the desktop
   and capture boot logs on Aeolia and Belize B0 (`0x20200`). Start UDP 6666
   netconsole before connecting ADB and keep both active together. Record
   `boot_id`, slot, verified boot state, update services, and shutdown AVCs.
3. On the exact raw-flashed candidate, run the live `kexec` matrix:
   `System → Bootloader (is-userspace=no, TCP 5554) → FastbootD
   (is-userspace=yes, TCP 5554) → Recovery (ADB 5555) → Rescue → System`.
   Verify `boot_id`, LED blue+white→white handoff, `ro.boot.bootreason`, and
   zero `ps4_abl` shutdown AVCs. Repeat the matrix and dynamic SVM
   (`vm.supported=1`) checks on PS4 Slim (`CUH-2215B`, Baikal).
4. After the raw-flashed baseline passes post-install checks, test a separate
   compatible follow-on A/B OTA (`slot _a → _b → _a`) through
   `Ps4SystemUpdater` / `update_engine`; verify kexec reboot, `update_verifier`
   slot marking, and rollback behavior. This qualifies future updates and is
   not the delivery path for the current major modification.

## Universal SSD flashing

This major modification is delivered only as a full-disk raw image flashed to
an SSD; the no-OTA rule is specific to this modification. The Settings updater
remains available for later compatible releases. The image may be transported
as a compressed `.raw.zst` release asset. End users can flash the precompiled,
pre-signed `ps4-android17-cp2a-eng.raw` to any external USB 3.0 SSD (`>= 24 GB`,
512B sectors) on Linux, macOS, or Windows using
[tools/flash_ps4_ssd.py](../tools/flash_ps4_ssd.py), which detects physical drives (hiding OS
and image-host drives), prompts for custom `userdata` capacity (`2 GiB` up to full SSD), and
rewrites CRC32-verified Primary and Backup GPT tables in pure Python.

## Reproducibility & verification

Run from the repository root:

```bash
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
python3 -B -m unittest discover -s tools/tests
```

See [reproduce/README.md](../reproduce/README.md) and
[reproduce/product38/README.md](../reproduce/product38/README.md) for the full
source replay instructions and pinned patch checksums.

[Full history](HISTORY.md) · [Documentation index](README.md)
