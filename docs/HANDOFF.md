# Engineering handoff

## Current checkpoint

**December 26, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#28` (slot `_b`, live OTA validated) · ps4-abl 2.0 + A/B OTA + Mesa RADV ASTC→BC3**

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

1. Run the full live `kexec` transition matrix on kernel `#24` (CUH-1115A) with
   UDP 6666 netconsole: `System → Bootloader (is-userspace=no, TCP 5554) →
   FastbootD (is-userspace=yes, TCP 5554) → Recovery (ADB 5555) → Rescue →
   System`, verifying `boot_id`, LED blue+white→white handoff, `ro.boot.bootreason`,
   and zero `ps4_abl` shutdown AVCs.
2. Execute a live A/B OTA update (`slot _a → _b → _a`) via `Ps4SystemUpdater` /
   `update_engine` and verify automatic kexec reboot, `update_verifier` slot
   marking, and rollback behavior.
3. Repeat kernel `#24` boot, kexec transition matrix, and dynamic SVM (`vm.supported=1`)
   validation on PS4 Slim (`CUH-2215B`, Baikal).

## Universal SSD flashing

End users can flash the precompiled, pre-signed `ps4-android17-cp2a-eng.raw` (or `.raw.zst`)
to any external USB 3.0 SSD (`>= 24 GB`, 512B sectors) on Linux, macOS, or Windows using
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
