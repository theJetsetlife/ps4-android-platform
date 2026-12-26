# Engineering handoff

## Current checkpoint

**December 26, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#24` (on SSD, booted) · ps4-abl 2.0 + A/B OTA + Live Hardware QA**

The original PS4 (`CUH-1115A`, Aeolia, 9.00) boots through `ps4-abl 2.0` into
Android 17 (`7.3.0-ps4-boot-test+ #24`, `SELinux=Enforcing`, `slot=_a`,
`dm-verity` active, `ro.boot.verifiedbootstate=green`, `ro.boot.flash.locked=1`,
`ro.oem_unlock_supported=1`, `ro.boot.hypervisor.vm.supported=0` via live CPUID
SVM probing, zero `bootanim` AVCs). All 24 AIDL HALs (including `IBootControl`,
`IOemLock`, `IDrmFactory/clearkey`), `update_engine`, `update_verifier` (marking
slot `_a` successful on `sys.boot_completed=1`), `PersistentDataBlockService`,
`Ps4SystemUpdater` (Settings → System → System update), HDMI screen recording,
Mesa RADV exact 3,072 MiB VRAM heap, Mesa RadeonSI `u_trace_fini` NULL-deref
fix (`libgallium_dri.so`), and Berberis ARM64 non-FMA3 Jaguar JIT
(`libberberis_arm64.so`, zero FMA3 `0x1f......` JIT breaks) are **flashed and
physically validated** on hardware.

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

| Artifact (development image; flashed to SSD & SHA-256 read-back verified) | SHA-256 |
| --- | --- |
| Linux `7.3.0-ps4-boot-test+` `#24` `bzImage` (patches 1-14; on SSD, booted) | `a675a50f613edb83704eb66f1e3455869ecb9cd32c28bda075a1f6c1c878065b` |
| `EFI-SYSTEM.img` (128 MiB FAT32, `#24` + updated `vbmeta` digest; on SSD) | `f65cefc7af8fa1b736be58fdd1ee6f28149e55c914b57494bc750b6f8a06fb57` |
| `boot_a` (`boot.img`, 128 MiB v4 + AVB hash footer; on SSD) | `a05a9a6a511c5f0dc8cf874247bc2f06cdfa19b4ac71a895a17114ea1c25b2f6` |
| `vbmeta_a` (`vbmeta_a.img`, 8 MiB padded SHA256_RSA4096; on SSD) | `443c74127ed7e8f8d6921be64fcc7ed78051ca7040eeb1583d9b79f751a75212` |
| `system.img` (`super` `system_a`, 3.6 GiB EROFS + AVB hashtree; on SSD) | `3f61d86b4e66920c6e7e1707fc6f68e99ee0e5292e31f37ff851bf492dcce739` |
| `init_boot_a` (`init_boot.img`, 16 MiB; on SSD) | `4f1ab02dfc196f5d35edfdb1db3fcf459b0d0fb530d70acc3bd3eabe01022b05` |
| Linux `7.3.0-ps4-boot-test+` `#23` `bzImage` (patches 1-13; superseded) | `79376622ceb95e85d479fb8a270122a33e5b9651ba0b4b10fc9f00612720ba85` |
| Linux `7.3.0-ps4-boot-test+` `#22` `bzImage` (patches 1-12; superseded) | `8992af3932073716e8b7f3c7c5c6a9d16e5202a1c586befe5c10485306390579` |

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
