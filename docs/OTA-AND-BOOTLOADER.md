# PS4 Android 17 Bootloader, Recovery, Fastboot, OEM Unlock & OTA Architecture

This document describes the production-oriented Android 17 boot management,
exclusive kexec handoff, Fastboot / FastbootD, OEM unlocking, Android Verified
Boot (AVB), and A/B OTA update architecture for the PS4 Android Platform
(targeting both **PS4 Fat CUH-1115A / Aeolia** and **PS4 Slim CUH-2215B / Baikal**).

## 1. Exclusive kexec architecture

A PlayStation 4 hardware reset always returns to Sony's Orbis OS. Therefore,
every transition requiring a kernel replacement uses **Linux `kexec_file_load`**
exclusively (no UEFI, no EDK2, no GRUB, no firmware reset fallback):

- **Initial cold boot from Orbis:** `googlebook-loader-elf` embeds `ps4-abl`
  (`platform/orbis/abl_orbis.c`), reads GPT + `misc` from `/dev/daN`, verifies
  the active A/B slot with unmodified AOSP `libavb`, assembles kernel + ramdisk +
  `bootconfig`, and kexecs into Linux.
- **Every subsequent Android / Recovery / Bootloader / FastbootD / OTA reboot:**
  1. Android (`PowerManager`, `ShutdownThread`, `adb reboot ...`), Recovery,
     FastbootD, or `ps4-abl-bootloader` writes the target BCB to `misc` and
     sets `sys.powerctl`.
  2. `init` executes the `on shutdown` trigger, launching `ps4-abl-kexec` in
     the dedicated `ps4_abl` SELinux domain (the sole domain carrying the
     `kexec_loader` attribute).
  3. `ps4-abl-kexec` flushes filesystems (`sync()`), reads `misc` (BCB +
     `bootloader_control` + `abl_state` + `abl_diag`), verifies the destination
     slot with `libavb`, stages kernel + ramdisk + `bootconfig` in memfds, and
     loads them via `kexec_file_load`.
  4. On `LINUX_REBOOT_CMD_RESTART` / `RESTART2`, the kernel executes
     `kernel_kexec()` (never falling back to hardware reset: patch 12 halts with
     `ps4: restart: STOP: ...` if no image is loaded).
  5. Hardware quiescing and kexec handoff (`#24`, patches 11–14):
     - **Low-RAM kexec segment cap (patch 14):** `kexec-bzimage64.c` caps
       `purgatory`, `boot_params`, `bzImage`, and `initrd` strictly below
       `0x7efe8000` (matching `ps4-kexec-common`'s `KDEST_LIMIT`) instead of
       allocating above 4 GiB in high GDDR5 memory.
     - **GPU (Liverpool / Gladius, patches 11 & 14):** `amdgpu_drv.c` skips PM
       firmware unload on `kexec_in_progress`, halts GPU IH ring DMA
       (`mmIH_RB_CNTL`/`mmIH_CNTL`), RLC, CP ME, CP MEC, SDMA0/1, masks
       `CP_INT_CNTL_RING0`, soft-resets `GRBM_SOFT_RESET` (`0x30005`) and
       `SRBM_SOFT_RESET` (`0x00100140`), and releases PCI MSI **before**
       `disable_iommus()`.
     - **PCI Bus Master & Ethernet (patch 14):** `pci_device_shutdown()`
       preserves PCI Bus Master on PS4 root/IOMMU (`00:00.*`), GPU/audio
       (`00:01.*`), and southbridge PCIe glue & DDR3/SPM (`00:14.4`, `00:14.6`);
       `aeolia_probe()` / `baikal_probe()` explicitly call `pci_set_master()`;
       and `sky2` closes netdevs and masks `B0_IMSK` without entering
       `PCI_D3hot` / `sky2_power_aux()`.
     - **PS4 Fat (Aeolia) & PS4 Slim (Baikal) MSIs, HPET & ICC (patches 11, 13, 14):**
       `aeolia_shutdown()` masks all 8 southbridge function MSIs;
       `baikal_shutdown()` disables PCI MSI/MSI-X across all 8 Baikal functions;
       `ps4_kexec_quiesce()` stops Aeolia/Baikal HPET timers (and `hpet_disable()`
       does not re-enable `HPET_CFG_ENABLE` during PS4 kexec); and
       `ps4sb_icc_led_atomic(0xff, 0xff)` sets the blue+white checkpoint LED,
       drains Syscon's reply (with stale-reply draining on next boot in
       `ps4sb_icc_init()`), and holds 250 ms before `relocate_kernel()`.

## 2. Boot mode transition matrix (all 11 modes)

| From \ To | Android System | Bootloader (`ps4-abl-bootloader`) | Recovery | FastbootD |
| --- | --- | --- | --- | --- |
| **System** | `adb reboot` / `PowerManager.reboot()` → kexec | `adb reboot bootloader` → BCB `bootonce-bootloader` → kexec (`bootloader_mode=1`) | `adb reboot recovery` → BCB `boot-recovery` → kexec | `adb reboot fastboot` → BCB `boot-recovery --fastboot` → kexec |
| **Bootloader** | Menu "Start Android" / `fastboot reboot` / `fastboot continue` → kexec | Menu "Restart bootloader" / `fastboot reboot-bootloader` → kexec | Menu "Recovery mode" / `fastboot reboot-recovery` → kexec | Menu "FastbootD" / `fastboot reboot-fastboot` → kexec |
| **Recovery** | Menu "Reboot system now" → kexec | Menu "Reboot to bootloader" → BCB `bootonce-bootloader` → kexec | `Reboot("recovery")` → kexec | Menu "Enter fastboot" (in-process AOSP switch or kexec) |
| **FastbootD** | `fastboot reboot` → kexec | `fastboot reboot-bootloader` → BCB `bootonce-bootloader` → kexec | `fastboot reboot-recovery` / Menu "Enter recovery" → in-process or kexec | `fastboot reboot-fastboot` → kexec |

Additional supported modes:
- **ADB Sideload:** `adb reboot sideload` / `adb reboot sideload-auto-reboot` →
  BCB `boot-recovery` + `--sideload` / `--sideload_auto_reboot` → kexec.
- **Rescue Mode:** `adb reboot rescue` (via `patches/android17/init-reboot-rescue-target.patch`)
  or Recovery "Enter rescue mode" or Bootloader menu "Rescue mode" → BCB
  `boot-rescue` → kexec → `recovery --rescue` (`minadbd --rescue`).
- **OTA Update Recovery:** BCB `boot-recovery` + `--update_package=...` → kexec.
- **Factory Reset:** BCB `boot-recovery` + `--wipe_data` → kexec.
- **Safe Mode:** `persist.sys.safemode=1` + `sys.powerctl=reboot,safemode` → kexec
  preserving `androidboot.bootreason=reboot,safemode`.
- **Power Off:** `sys.shutdown.requested=0*` loads no kexec image and executes
  `LINUX_REBOOT_CMD_POWER_OFF`.

## 3. Bootloader Fastboot vs Userspace FastbootD

Because every PS4 USB controller (Aeolia, Belize, Baikal) is an xHCI **host-only**
controller with no USB Device Controller (UDC), USB gadget mode is unavailable.
Both Bootloader Fastboot and Userspace FastbootD serve the standard Android
Fastboot TCP v1 (`FB01`) protocol over Ethernet on **TCP port 5554**
(`fastboot -s tcp:<ps4-ip>`). Neither falsely advertises USB gadget transport.

| Aspect | Bootloader Fastboot (`ps4-abl-bootloader`) | Userspace FastbootD (`fastbootd`) |
| --- | --- | --- |
| `getvar is-userspace` | `no` | `yes` |
| Scope | Raw GPT partitions, A/B slot switching, `fastboot boot`, OEM lock/unlock, `oem` diagnostics | Dynamic/logical partitions inside `super`, `create-logical-partition`, `delete-logical-partition`, `resize-logical-partition`, `snapshot-update`, slot-aware flashing |
| Lock-state source | `abl_state` in `misc` + `frp_persist` SHA-256 | `ro.boot.verifiedbootstate` (`green`, `yellow` or `orange`) set by `ps4-abl` |
| UI & Input | HDMI `/dev/fb0` OEM bootloader UI + `/dev/input/event*` (USB keyboard & DualShock 4/DualSense) | Native AOSP Recovery/FastbootD UI |

### Verified Boot warnings

| State | Meaning | What happens |
|---|---|---|
| Green | Locked, signed with a release channel key | Android starts |
| Yellow | Locked, signed with the public AOSP test key, which anybody can use | Android starts; the menu shows a warning |
| Orange | Unlocked; the software is not verified | Android starts; the menu shows a warning |
| Red | Locked, and no Android slot passes its signature check | Android does not start; the bootloader menu opens with the reason |

Red needs one recovery image that still verifies, in either slot. Without one,
`ps4-abl` stops and names the error.

Damage that dm-verity finds while Android runs makes the kernel restart without
Android's shutdown, so `ps4-abl-kexec --fallback` loads the next kernel in
advance: the other slot while a new slot is unproven and the other one is
proven, otherwise the bootloader menu with the red warning. Host tests cover
which image is loaded. The restart itself has not been tested on a console.

## 4. OEM unlocking lifecycle & trust boundaries

1. **Developer Options toggle (`OemLockService`):**
   - Product sets `ro.oem_unlock_supported=1` and `ro.frp.pst=/dev/block/by-name/frp_persist`.
   - `android.hardware.oemlock-service.ps4` (`hardware/ps4/oemlock/`) implements
     AIDL `IOemLock` V1 and persists unlock eligibility in
     `/dev/block/by-name/desktop_security_persist` (CRC32-protected `"POEM"` record).
   - `OemLockService` simultaneously synchronizes the OEM unlock allowed bit to
     `PersistentDataBlockService` (`/dev/block/by-name/frp_persist`, last byte,
     protected by a full-partition SHA-256 digest and `0x19901873` marker).
2. **Unlocking (`fastboot flashing unlock`):**
   - `ps4-abl` reads and cryptographically verifies `frp_persist` SHA-256 +
     marker + last byte (`get_unlock_ability` returns `1` only when allowed AND
     a physical console input device is attached).
   - Requires explicit on-console physical confirmation (USB keyboard / DualShock).
     Input devices may be connected at any time. Keys pressed before the
     question is on the screen do not answer it.
   - Sets `ABL_FLAG_UNLOCKED | ABL_FLAG_WIPE_PENDING` in `misc`. Before Android
     can boot again, `abl_decide()` writes `boot-recovery --wipe_data`. The wipe
     is repeated if the power is lost before recovery finishes it.
   - Until recovery has erased the data, `abl_load()` starts recovery instead of
     Android, `fastboot boot` is refused, and a new reboot request puts the wipe
     back into the state (`abl_wipe_owed()`).
   - Flashing or erasing `misc` keeps the lock state, an owed wipe and the
     rollback indexes. Only `flashing lock` and `flashing unlock` change the
     lock state.
3. **Relocking (`fastboot flashing lock`):**
   - Requires explicit physical confirmation.
   - Runs strict locked AVB verification (`abl_verify_slot_locked()`) across the
     active slot's `vbmeta`, `boot`, `init_boot`, and `recovery`. Relocking is
     **rejected** if the installed boot chain cannot pass locked AVB.
   - Sets `ABL_FLAG_WIPE_PENDING` and clears `ABL_FLAG_UNLOCKED`.
4. **Separate critical partition lock:** `flashing lock_critical` /
   `unlock_critical` honestly return `FAIL` because the PS4 removable USB SSD
   has no hardware-isolated critical firmware partition boundary.
5. **Data format:** `/data` and `/metadata` are ext4 with 4 KiB blocks and
   256-byte inodes. The installer writes a small `/data` that Android grows to
   the partition size. Recovery's wipe creates a full-size file system with the
   defaults of `mke2fs`, which also enable metadata checksums. Android adds
   quota and verity before it mounts either form. A wipe erases `/data` and
   `/metadata`, not `frp_persist` or `desktop_security_persist`.
   **`/data` is not encrypted** (`ro.crypto.state=unsupported`): the lock state
   does not protect the data from someone who takes the SSD, and a wipe creates
   a new file system but does not overwrite every old block.
6. **Reported properties:** `ro.boot.flash.locked`, `ro.boot.verifiedbootstate`,
   `ro.boot.vbmeta.device_state`, `ro.oem_unlock_supported`.

### Explicit security & trust limitations

> [!WARNING]
> **No hardware Root of Trust.** The PS4 Android platform boots from a Linux
> kexec environment launched via an Orbis payload off a **removable USB 3.0 SSD**.
> There are no programmable Android verified-boot eFuses, no hardware RPMB, no
> TEE/StrongBox, and no hardware rollback counter storage.
>
> - AVB keys are embedded in `ps4-abl` and rollback indexes / lock state reside
>   in `misc`, `frp_persist`, and `desktop_security_persist` on the removable SSD.
> - An attacker with offline physical access to the SSD can modify partitions
>   directly on another computer.
> - AVB, dm-verity, SELinux Enforcing, and OEM lock policies therefore provide
>   **runtime integrity, accidental-tamper detection, OTA authenticity, and
>   Android-contract compliance**, NOT hardware-backed attestation or physical
>   anti-tamper guarantees. Never claim hardware-backed Verified Boot or
>   StrongBox attestation on this platform.

## 5. A/B OTA architecture & bootloader update separation

### Storage decision: Physical A/B inside 14 GiB dynamic `super`

Audit of `tools/ps4-layout.sfdisk` and `device/sony/ps4/BoardConfig.mk`:
- `super` is **14 GiB** (`BOARD_PS4_DYNAMIC_PARTITIONS_SIZE := 7,515,144,192`,
  ~7 GiB per slot) while `system.img` is ~3.86 GiB.
- Dedicated physical A/B slots already exist for `boot_a/b` (128 MiB),
  `init_boot_a/b` (16 MiB), `recovery_a/b` (32 MiB), and `vbmeta_a/b` (8 MiB).
- **Physical A/B (`AB_OTA_UPDATER := true`, `AB_OTA_PARTITIONS := boot init_boot
  recovery system vbmeta`)** therefore fits both full slots simultaneously with
  >6 GiB headroom, zero COW snapshot space exhaustion risk on `/data`, instant
  rollback on boot failure, and zero first-stage `snapuserd` kexec latency.
- `ps4-abl` still preserves and checks AOSP `merge_status` (`SNAPSHOTTED` /
  `MERGING`) in `bootloader_control` and blocks unsafe Fastboot operations if
  Virtual A/B snapshots are ever active.

### Single authoritative boot-state contract

`misc` offset 2048 (`struct bootloader_control`, magic `BCAB`, CRC32) is shared
byte-for-byte (verified by `ps4-abl/tests/conformance.cc` against AOSP headers)
between:
- `ps4-abl` (Orbis payload, `ps4-abl-kexec`, `ps4-abl-bootloader`)
- `com.android.hardware.boot` (AOSP AIDL Boot Control HAL in Android)
- `android.hardware.boot-service.default_recovery` (AOSP AIDL Boot Control HAL in Recovery / FastbootD)
- `update_engine`, `update_engine_sideload`, `update_verifier`, `bootctl`, and `vold` checkpointing.

`ps4-abl` never prematurely marks a slot successful. After an OTA reboot via
kexec, Android runs `update_verifier` at `post-fs-data`, which reads the new
slot's blocks listed in the package's `care_map.pb`. The `vold` checkpoint commit
calls `IBootControl::markBootSuccessful()` at the end of the boot. If the
new slot fails verification or crashes 7 times without marking successful,
`ps4-abl` automatically rolls back to the previous viable slot.

### Bootloader update separation

- **OTA-managed (A/B redundant & automatically recoverable):** `boot` (Linux
  7.3.0 kernel + kexec quiesce), `init_boot`, `recovery` (containing
  `ps4-abl-kexec`, `ps4-abl-bootloader`, `recovery`, `fastbootd`,
  `update_engine_sideload`), `system` (containing `ps4-abl-kexec`,
  `Ps4SystemUpdater`, `update_engine`, `com.android.hardware.boot`), and `vbmeta`.
  Every OTA writes ONLY to the inactive slot and never overwrites the working
  slot's bootloader or recovery path.
- **Outside OTA (manual host update):** The initial Orbis bootstrap payload
  (`googlebook-loader-elf`) runs inside Orbis before Linux starts and does not
  reside on the Android SSD. When updated, operators send the new `.elf` to the
  PS4 payload loader (`port 9021`) independently of Android OTA.

## 6. Settings integration & untrusted OTA distribution

`Ps4SystemUpdater` (`device/sony/ps4/updater/`, privileged `system_ext` app)
registers `android.settings.SYSTEM_UPDATE_SETTINGS` so **Settings → System →
System update** launches it natively.

External hosting — primary on Cloudflare R2 (default endpoint
`https://pub-60220a27808e43909522d135dbda2e29.r2.dev/manifest-%s.json`). Only an OTA that passed on a console is uploaded,
and the bucket holds one full OTA at a time, so remove the old package before
uploading the next. Store it as Standard: the free allowance does not cover
Infrequent Access. Optional fallback mirrors on a public Google Drive `OTA` folder
(`--gdrive-full-id` / `--gdrive-inc-id`, normalized to
`https://drive.usercontent.google.com/download?id=<ID>&export=download&confirm=t`
with `text/html` quota/interstitial rejection) — is treated as **untrusted
storage**:
1. `manifest-<channel>.json` (`stable` / `beta` / `dev`) carries an RSA-4096
   signature (`SHA256withRSA`) verified against the public key embedded in
   `Ps4SystemUpdater`.
2. Device/product/ABI compatibility, monotonic `build_utc` downgrade protection,
   and monotonic `sequence` replay protection are enforced before download.
3. Resumable HTTP/HTTPS download validates `206 Partial Content` + `Content-Range`,
   falls back across configured mirrors, and checks full SHA-256 before passing
   the uncompressed `payload.bin` offset/size and `payload_properties.txt` to
   `android.os.UpdateEngine`.
4. `update_engine` independently verifies the A/B payload cryptographic signature
   against `/system/etc/security/otacerts.zip` before modifying the inactive slot.

For local updater testing, use the [loopback OTA test server](LOCAL-OTA-TESTING.md).
It serves an unsigned `dev` manifest and full OTA ZIP only on `127.0.0.1`, reached
from the PS4 through `adb reverse`; release manifests and package signatures are
not rewritten or published through this test path.

## 7. Release channels, keys and build variants

| Channel | Build | Who has the private AVB key | ADB |
|---|---|---|---|
| `stable` | `user` | the project owner only | approved computers only |
| `beta` | `user` | the beta team | approved computers only |
| `dev` | `userdebug` | the development team | the team's keys are in the image (`PS4_ADB_KEYS`) |

`tools/release/build_release.sh` takes `PS4_CHANNEL`, `PS4_AVB_KEY` and `OUT_DIR`
and refuses an image signed by another channel's key. One Android checkout serves
all three. Use one `OUT_DIR` for `user` and another for `userdebug`.

Every `ps4-abl` knows the three public keys (`payload/ps4-abl/keys/`). A console
takes the channel of the first channel image that starts successfully. From then on it
accepts only that key. Until then it also accepts AOSP's public test key, so that
existing consoles can update. Anybody can sign with the test key: remove it from
`keys/trusted.mk` when no console needs that step.

**Changing the channel erases all data.** In System update, press the build
details seven times to show the switch. The updater installs the other channel's
build and asks `ps4-abl` for the change (`ps4-abl-kexec --request-channel`).
At the restart `ps4-abl` checks the new slot with the new key. If it is good, the
new channel and the data wipe are recorded in one write. If not, nothing changes.
The other channel needs a build newer than the installed one, because
`update_engine` refuses an older one.

This is software verification. Somebody who can write to the disk from Orbis
can replace the record in `misc` and the loader payload.

### Network access to recovery, fastbootd and the bootloader menu

With `ro.adb.secure=1` all three accept only computers approved in Android. At
shutdown Android copies the approved keys to `/metadata/ps4-adb`, and recovery
loads them. A data wipe erases them. Fastboot listens inside the console only:

    adb connect <ps4-ip>:5555
    adb forward tcp:5554 tcp:5554
    fastboot -s tcp:127.0.0.1 getvar all

Recovery uses Ethernet. Wi-Fi there is planned for r5.6. The loader payload's own bootloader
menu on Orbis has no ADB, so its fastboot port stays open to the local network. A
locked console refuses flashing there.

### APK and OTA signing keys

Release tooling lives in `tools/release/`:
- `generate_release_keys.py`: generates offline RSA-4096 APK/OTA, AVB, and
  manifest keys strictly outside Git.
- `build_release_ota.py`: runs official AOSP `sign_target_files_apks` and
  `ota_from_target_files` (full and incremental OTAs from retained previous
  `target_files.zip`) and emits signed `manifest-<channel>.json`.
- `verify_ota_artifact.py`: validates OTA ZIP structure (`CrAU` magic,
  `ZIP_STORED` `payload.bin`, `ota-type=AB`) and manifest signatures/checksums.

### Migration from `eng` (test-keys) to `userdebug`/`user` (`release-keys`)

> [!IMPORTANT]
> **In-place migration from `eng` test-keys to `release-keys` CANNOT safely
> preserve `/data`.**
>
> Switching APK signing keys (`platform`, `releasekey`, `shared`, `media`,
> `networkstack`) changes package signing certificates recorded in
> `/data/system/packages.xml` and SELinux `mac_permissions.xml` `seinfo`
> assignments, causing `PackageManagerService` signature mismatches and UID
> conflicts on existing `/data`. In addition, switching `BOARD_AVB_KEY_PATH`
> from AOSP `testkey_rsa4096.pem` to the offline release AVB key requires
> updating the embedded key in `ps4-abl` simultaneously.
>
> **Required migration procedure:**
> 1. Build the channel image, then sign it with `build_release_ota.py --keys-dir
>    KEYS --aosp-top TREE --avb-key KEY --manifest-key KEY --wipe-data yes`. The update itself
>    then asks recovery to erase `/data`.
> 2. Builds up to r5.4 know only the public test keys. They refuse this update
>    without changing anything. Such a console needs a clean installation with the
>    new loader, or first an update signed with the test keys that carries the
>    new `ps4-abl` and the channel's OTA certificate (`PRODUCT_EXTRA_OTA_KEYS`).
> 3. From that first `release-keys` build onward, all subsequent full and
>    incremental OTAs preserve installed apps, accounts, settings, internal
>    storage, OEM unlock eligibility, and bootloader lock state.

### Planned: change the keys without a wipe

Decided by the project owner on January 2, 2027. Nobody has r5.5 yet, so every user
can still keep their data. Both key sets are trusted for a short time; the old one is
dropped later. Nothing below was tested.

1. **Bridge update**, signed with the old test keys. It brings a `ps4-abl` and a loader
   that accept the old and the new AVB key, and the new OTA certificate
   (`PRODUCT_EXTRA_OTA_KEYS`).
2. **r5.5**, signed with the new keys:
   - *System apps:* an APK signing lineage from the old to the new key. Android's
     `verifySignatures()` accepts it through the `INSTALLED_DATA` capability. Packages
     that share a user ID are checked separately (`SHARED_USER_ID`). Give the old key
     nothing else, because it is public. `sign_target_files_apks` has no lineage
     option, so this step needs a change there.
   - *Screen lock and logins:* on a locked console KeyMint binds stored keys to the
     boot key, the lock state and the boot state. The
     [draft patch](../patches/android17/keymint-key-handover-draft.patch) opens them
     with the old key once and reports them as outdated, so that keystore saves them
     again. An unlocked console uses an all-zero key and should not need this.
   - *Modules:* replace the public APEX keys as well.
3. **A later release** drops the old keys. The updater must not let anyone skip r5.5.

Check in particular which boot state older builds reported (green or yellow), and going
back to the old slot after the first start of r5.5: the old version cannot read keys that
were already saved again. New installations get only the new keys.

**Test:** an older installation with apps, accounts and a screen lock must keep all of
them. Test the clean installation separately.
