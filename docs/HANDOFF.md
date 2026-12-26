# Engineering handoff

## Current checkpoint

**December 26, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#23` (on SSD) · ps4-abl 2.0 + A/B OTA + Live Hardware QA**

The original PS4 (CUH-1115A, Aeolia, 9.00) boots through `ps4-abl 2.0` into
Android 17 (`7.3.0-ps4-boot-test+ #23`, `SELinux=Enforcing`, `slot=_a`,
`dm-verity` active, `ro.boot.verifiedbootstate=green`, `ro.boot.flash.locked=1`,
`ro.oem_unlock_supported=1`, `ro.boot.hypervisor.vm.supported=0` via live CPUID
SVM probing). All 24 AIDL HALs (including `IBootControl`, `IOemLock`,
`IDrmFactory/clearkey`), `update_engine`, `update_verifier` (marking slot `_a`
successful on `sys.boot_completed=1`), `PersistentDataBlockService`,
`Ps4SystemUpdater` (Settings → System → System update), HDMI screen recording,
and Berberis ARM64 native bridge are **physically validated** on hardware.

Rebooting and A/B OTA transitions are exclusively kexec-based
([OTA & Bootloader architecture](OTA-AND-BOOTLOADER.md),
[reboot path](BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux)). On live hardware
testing of `adb reboot bootloader` with kernel `#23`, Android `init` wrote
`bootonce-bootloader` to `misc`, `ps4-abl-kexec` verified AVB (`slot _a recovery: OK`)
and loaded the target kernel+ramdisk cleanly (`exited with status 0`), and the
kernel entered `ps4: restart: executing the kernel ps4-abl loaded` →
`ps4: kexec: 0000:00:01.0 (0x1002:0x9920): registers at 0x00000000e4800000`,
before powering off during the kernel-side kexec hand-off (see open items below).

| Status | What |
| --- | --- |
| Physically validated on PS4 Fat (CUH-1115A, Aeolia) | `ps4-abl 2.0` payload with dynamic CPUID `SVM` detection (`androidboot.hypervisor.vm.supported=0` on 28nm Aeolia where AMD-V is silicon-fused off, `1` on Baikal/Slim); kernel `#23` Android 17 boot (`SELinux=Enforcing`, `dm-verity` verified); `IBootControl` + `update_verifier` slot `_a` success marking; `IOemLock` + `OemLockService` + `PersistentDataBlockService`; `update_engine` + `Ps4SystemUpdater` (`u:r:ps4_updater_app:s0`, priority 100 over GMS, Internet Archive `@android-ota-updates` endpoint); `IDrmFactory/clearkey`; HDMI screen recording (`debug.stagefright.c2inputsurface=-1`, `1920x1080` AVC MP4); Mesa RADV exact 3,072 MiB `DEVICE_LOCAL` VRAM heap (`mesa3d-ps4-radv-vram-heap.patch`, zero leak on 40-iter `x86_64` & ARM64 Vulkan probes); Berberis `libberberis_proxy_libvulkan.so` NULL out-struct guard (`berberis-vulkan-nullable-holder.patch`) + quiet hot-path logging (`openbook_bridge_check` 4/4 PASS); `vendor_mesa_prop` + `vold` `super_block_device` SELinux cleanup; `ps4-abl-kexec` shutdown trigger AVB verification + `kexec_file_load` succeeding in `ps4_abl` domain |
| Built & host-tested (staged, not yet flashed) | Mesa RadeonSI `si_utrace_fini` / `u_trace_fini` NULL-deref fix under `-ENOMEM` ([mesa3d-radeonsi-utrace-fini-null.patch](../patches/android17/mesa3d-radeonsi-utrace-fini-null.patch), `libgallium_dri.so` rebuilt); Berberis ARM64 non-FMA3 (`!host_platform::kHasFMA`) JIT translation across `lite_translator` and `heavy_optimizer` (`libberberis_arm64.so` rebuilt, eliminating Jaguar `FMADD`/`FMSUB`/`FMLA`/`FMLS` interpreter traps); `ps4-abl-kexec` removal of unused `frp_persist` open from `abl_linux.c` (eliminates shutdown `dac_override`/`dac_read_search` AVCs); `bootanim` `vendor_mesa_prop` rule |
| Open hardware issue | Linux→Linux `kexec` jump on kernel `#23` powers off the console after `Synchronizing SCSI cache` (`pci_clear_master` on GPU/Aeolia in `pci_device_shutdown`, missing Aeolia HPET stop / `CP_INT_CNTL_RING0` / `0x30005` GRBM reset, and `top_down` >4 GiB `kexec_file_load` buffer placement under investigation for kernel `#24`). Full live kexec transition matrix (`System ↔ Bootloader ↔ FastbootD ↔ Recovery ↔ Rescue`) and PS4 Slim (`CUH-2215B` Baikal) hardware validation remain pending kernel `#24`. |

| Artifact (development image with netconsole; not a public release) | SHA-256 |
| --- | --- |
| Linux `7.3.0-ps4-boot-test+` `#23` `bzImage` (patches 1-13, Baikal kexec quiesce; built, not yet flashed) | `79376622ceb95e85d479fb8a270122a33e5b9651ba0b4b10fc9f00612720ba85` |
| `ps4-android17-cp2a-eng.raw.zst` (kernel `#22`, first build; superseded) | `3b7eff99cde3d7a48ac3b7653bc2611cbc93b5fe76b08b34394e2e8efbb5d6fe` |
| `ps4-android17-cp2a-eng.raw.zst` (kernel `#22` + by-name link rule; on the SSD) | `ec1e785abeb9d2fd12658945d55894b189d171f8cb5e93450470e36dc2ad96c0` |
| Linux `7.3.0-ps4-boot-test+` `#22` `bzImage` (patches 1-12) | `8992af3932073716e8b7f3c7c5c6a9d16e5202a1c586befe5c10485306390579` |
| `#21` `bzImage` (patches 1-11; booted Android) | `9b1d1310e9aabbb622a14dcd06e3bf46498c222f48168ba151dfbe525c968552` |
| `#20` `bzImage` (patches 1-10; booted Android and recovery) | `1cdd2b1f4fe19d7f5e082dc90ea061658b6ddb9bda3be198e25edd470dc2253c` |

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
  - Kernel patch 13 ([android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch](../patches/kernel/android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch))
    for PS4 Slim (Baikal) kexec MSI/bus-master shutdown.
  - Official AOSP release/signing tooling ([tools/release](../tools/release)) and
    automated qualification tests (`test_boot_transitions.py`, `test_ota_lifecycle.py`,
    `test_release_pipeline.py`).
- **ClearKey AIDL DRM** ([DRM-INTEGRATION.md](DRM-INTEGRATION.md)): added
  `android.hardware.drm-service.clearkey`, `sepolicy/hal_drm_clearkey.te`, and
  [tools/check_drm.sh](../tools/check_drm.sh).

### Next physical checks

1. Boot `#22` with the development payload; confirm `uname -v` shows `#22`.
2. Before any reboot, prove the load **in the `ps4_abl` domain**: running
   `ps4-abl-kexec 1` from an adb root shell runs as `su` and proves nothing
   about the rc (run 19 loaded by hand, then failed in the rc). Check for no
   `avc: denied ... ps4_abl` in the kernel log after boot, and that
   netconsole shows `ps4-abl: ... loaded` from the shutdown trigger. The
   tool unloads any earlier image before it loads. Never send a reboot
   unless the load can succeed.
3. `adb reboot`: LED blue and white at the jump, then white, then Android
   again without the PS4 system. A stop prints `ps4: restart: STOP: ...`.
4. `adb reboot recovery`, recovery's "Reboot to bootloader" (fastbootd), and
   fastbootd's `fastboot reboot`.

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
