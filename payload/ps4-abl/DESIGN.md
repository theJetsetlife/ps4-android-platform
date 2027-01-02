# PS4 Android Bootloader (ps4-abl): design

A bootloader of our own for Android on every PS4 model. It provides no UEFI and
does not use GBL. It boots Android boot images straight from the SSD with A/B
slots, AVB, `misc` boot requests (recovery, fastbootd) and Virtual A/B
compatible slot state.

## Where it runs

ps4-abl runs **inside the payload, while Orbis still owns the hardware**:

    nexHEN / GoldHEN  ->  ps4-abl (ELF payload, Orbis user + ring 0)  ->  kexec  ->  Android kernel

Orbis already drives the display, USB and storage on every model (Aeolia,
Belize, Baikal; Fat, Slim and Pro). So ps4-abl reads the SSD through the Orbis
disk node and needs **no display, USB, SATA or ICC driver of its own**. The
first pixel we own is drawn by the Android kernel (amdgpu), and that path is
already proven on the Fat and the Slim. This is also why the PS4-EDK2 Fat
display problem does not exist here.

## Boot flow

1. **Detect:** firmware version, southbridge and GPU (existing `fw_detect` and
   `sb_detect`), then kernel privileges (existing `escalate`).
2. **Disk:** open the SSD as a raw disk (`/dev/daN`, the USB mass-storage node
   that is not the internal `da0`). Read and check the primary GPT (header CRC,
   entry-array CRC). If the primary fails, use the backup GPT.
3. **misc:** read `bootloader_message` (offset 0) and `bootloader_control`
   (offset 2048, magic `BCAB`, CRC32), in the AOSP `libboot_control` format, so
   `android.hardware.boot-service.default` and `update_engine` share it unchanged.
4. **Choose the target:**
   - `command == "boot-recovery"` or `"boot-fastboot"` -> recovery of the
     active slot (recovery handles fastbootd).
   - Otherwise: the bootable slot with the highest priority.
     - If it is not `successful_boot`, decrement `tries_remaining`. At 0 it is
       unbootable.
     - With no bootable slot left -> recovery.
   - Write `misc` back **before** loading anything (crash-safe retry count).
5. **Load:** `boot_X` (v4: kernel), `init_boot_X` (v4: generic ramdisk), and
   `vendor_boot_X` when present (v4: vendor ramdisks, vendor cmdline, bootconfig).
6. **Verify (AVB):** `vbmeta_X` with libavb, chained to `boot`, `init_boot` and
   `vendor_boot`. Verification is mandatory and never disabled:
   - LOCKED: any failure -> next slot, then recovery.
   - LOCKED with the public test key: boot YELLOW. No slot verifies: RED, the
     bootloader menu starts instead of Android.
   - UNLOCKED (dev): boot ORANGE state with `androidboot.verifiedbootstate=orange`.
7. **Assemble:**
   - cmdline = boot cmdline + vendor cmdline (no slot or verified-boot facts;
     those go in bootconfig).
   - initramfs = vendor ramdisk(s) + generic ramdisk + bootconfig trailer
     (`androidboot.slot_suffix`, `.bootreason`, `.verifiedbootstate`,
     `.vbmeta.digest`, `.vbmeta.device_state`, `.ps4.model`, `.ps4.southbridge`).
   - The kexec blob still prepends its firmware cpio (GPU firmware, EDID, HDD key).
8. **Hand off:** existing kexec path (syscall 11 to ring 0, kexec_load, reboot).

## What is ours and what is not

| Part | Source |
|---|---|
| GPT, misc / A/B state, boot image v4 parser, bootconfig writer, slot policy, disk I/O, cmdline assembly, logging | **ours**, written in this repo |
| kexec hand-off, firmware offsets, southbridge detection | **ours**, existing googlebook-loader-elf |
| AVB verification | AOSP `external/avb` libavb, **unmodified** (vetted crypto; we write only its I/O ops) |
| CRC32 / SHA-256 | ours (CRC32), libavb's (SHA-256) |

Hardware references (Linux ps4 drivers, PS4-EDK2, Orbis dumps) are read-only
facts. No code is copied from them.

## Not in the bootloader (on purpose)

- **Bootloader-level fastboot.** fastbootd (in recovery) flashes every
  partition, including boot, init_boot, vbmeta and misc. Use
  `adb reboot fastboot` or a `misc` `boot-fastboot` request.
- **Lock / unlock** is a ps4-abl setting, persisted in a `misc` vendor area.
  Changing it wipes userdata on the next boot, as Android requires.

## Rules

- Every on-disk format is checked against its AOSP header (`bootimg.h`,
  `bootloader_message.h`, `boot_control_private.h`, `bootconfig`) and host-tested
  against real images from our build before any console run.
- Every parser is bounds-checked: no length from disk is trusted.
- Writes go only to `misc`, and only through one function.
- One binary for every PS4 model and every supported firmware.

## Open (RED until proven on hardware)

- R1: the SSD appears as a raw `/dev/daN` node to the escalated payload under Orbis.
  Fallback: user-space USB mass storage over `/dev/ugen*`.
- R2: raw writes to that node are allowed (needed for the `misc` retry count).
- R3: a combined image size of ~25 MB through kexec_load (existing limits:
  kernel 128 MiB, initramfs 64 MiB).
