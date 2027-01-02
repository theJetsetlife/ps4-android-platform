/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * The boot orchestrator: misc -> slot choice -> AVB -> kernel, initramfs and
 * command line for the kexec hand-off.
 */
#ifndef ABL_BOOT_H
#define ABL_BOOT_H

#include "abl.h"
#include "gpt.h"
#include "misc.h"

#define ABL_CMDLINE_MAX 4096
#define ABL_VERSION_STRING "ps4-abl-2.0"

/* Facts the payload or running kernel learned about the console (all optional). */
struct abl_facts {
  const char *model;       /* e.g. "CUH-1115A" or "CUH-2215B" */
  const char *southbridge; /* "aeolia", "belize", "baikal" */
  unsigned fw_version;     /* e.g. 900 */
  /* Extra kernel arguments for recovery only, e.g. the console's address as
   * "ip=192.0.2.13::0.0.0.0:255.255.255.0::eth0:off" so adbd and fastbootd
   * are reachable over TCP. NULL: none. */
  const char *recovery_cmdline;
  /* Kernel arguments the bootloader itself adds to every boot, locked or
   * not: only a development payload's netconsole target. NULL: none. */
  const char *debug_cmdline;
  /* Explicit bootreason override (e.g. "reboot,ota", "reboot,bootloader").
   * NULL: derived from boot_choice / BCB. */
  const char *boot_reason;
  /* When non-zero, boot recovery ramdisk into Linux-hosted ps4-abl-bootloader
   * mode (sets androidboot.ps4.bootloader_mode=1). */
  int bootloader_mode;
  /* Override hardware AMD-V/SVM detection for androidboot.hypervisor.vm.supported:
   * 0 = auto-detect via CPUID 0x80000001 ECX[2] (default), >0 = force 1, <0 = force 0. */
  int svm_override;
};

/* Trusted AVB public keys (avbtool extract_public_key format). */
struct abl_key {
  const uint8_t *data;
  size_t len;
  const char *name;
  uint32_t channel; /* enum abl_channel */
};

struct abl_ctx {
  const struct abl_disk *disk;
  struct gpt gpt;
  uint8_t misc[MISC_READ_SIZE];
  const struct gpt_part *misc_part;
  struct ab_ctrl ctrl;
  struct bcb bcb;
  struct abl_state state;
  struct abl_diag diag;
  const struct abl_key *keys;
  unsigned nkeys;
  uint32_t key_channel; /* of the key that signed the last verified vbmeta */
  unsigned refused;     /* bit n: slot n failed verification in this start */
  struct abl_facts facts;
};

/*
 * Verified Boot states as Android defines them:
 *  GREEN   locked, signed with a release channel's key
 *  YELLOW  locked, signed with a key that does not prove where the image comes
 *          from: the public AOSP test key
 *  ORANGE  unlocked, nothing is enforced
 *  RED     no Android slot passed verification, so Android does not start
 * A started image is never RED. The console then shows the bootloader menu.
 */
enum abl_vbstate { VB_GREEN, VB_YELLOW, VB_ORANGE, VB_RED };
/* "green", "yellow", "orange" or "red" */
const char *abl_vbstate_name(enum abl_vbstate s);
/* The warning for the user, or "" for GREEN. */
const char *abl_vbstate_warning(enum abl_vbstate s);

struct abl_boot {
  enum boot_target target;
  int slot;
  enum abl_vbstate vbstate;
  const uint8_t *kernel; /* bzImage; points into avb data or owned_kernel */
  size_t kernel_size;
  uint8_t *owned_kernel; /* malloc'd kernel buffer for fastboot boot */
  uint8_t *initrd;       /* malloc'd: vendor + generic ramdisks + bootconfig */
  size_t initrd_size;
  char cmdline[ABL_CMDLINE_MAX];
  unsigned vram_mb;
  void *avb_data;        /* AvbSlotVerifyData, owns kernel */
};

/* Read GPT, misc (BCB, A/B control, ps4-abl state, diagnostic log). Repairs a
 * missing or corrupt A/B control in memory (written on the next misc commit). */
int abl_open(struct abl_ctx *c, const struct abl_disk *d,
             const struct abl_key *keys, unsigned nkeys,
             const struct abl_facts *facts);

/* As abl_open, with the partition table supplied by the platform instead of
 * read from the disk: Linux opens each partition through its own node, laid
 * out in a virtual disk (only partition-relative offsets matter). */
int abl_open_parts(struct abl_ctx *c, const struct abl_disk *d, const struct gpt *g,
                   const struct abl_key *keys, unsigned nkeys,
                   const struct abl_facts *facts);

/* The only function that writes to the disk: the misc ranges ps4-abl owns
 * (BCB command, A/B control, ps4-abl state). */
int abl_commit_misc(struct abl_ctx *c, int bcb, int ctrl, int state);

/* Persist the diagnostic log record in misc. */
int abl_commit_diag(struct abl_ctx *c);
void abl_diag_record(struct abl_ctx *c, const char *event, int slot,
                     enum boot_target target, int err);

/*
 * Decide and load. For TARGET_BOOTLOADER nothing is loaded: the caller runs
 * the bootloader menu, then calls abl_load(TARGET_NORMAL or _RECOVERY).
 * Failed slots are marked unbootable and the next one is tried.
 */
int abl_decide(struct abl_ctx *c, struct boot_choice *ch);
/*
 * A changed lock state erases the user data before Android starts again. The
 * request is ABL_FLAG_WIPE_PENDING until abl_decide() hands it to recovery in
 * the BCB, and recovery clears it there when the wipe is done. Every path that
 * starts Android or replaces the BCB honours both forms.
 */
int abl_wipe_owed(const struct abl_ctx *c);
int abl_load(struct abl_ctx *c, enum boot_target t, int slot, struct abl_boot *b);
/* Load an in-memory Android boot image (fastboot boot; unlocked only). */
int abl_load_memory_boot(struct abl_ctx *c, const uint8_t *img, size_t img_len,
                         int slot, struct abl_boot *b);
void abl_boot_free(struct abl_boot *b);

/* Verify that `slot` passes strict LOCKED AVB verification (normal + recovery)
 * before permitting a bootloader relock. */
int abl_verify_slot_locked(struct abl_ctx *c, int slot);

/* Read AOSP PersistentDataBlock (frp_persist / frp) SHA-256 digest, marker
 * (0x19901873), and trailing OEM-unlock-allowed byte. Fail-closed (0). */
int abl_frp_unlock_allowed(struct abl_ctx *c, int *allowed_out);

/* Make slot the active one (as libboot_control SetActiveBootSlot) and
 * write the A/B control. */
int abl_set_active(struct abl_ctx *c, int slot);

/* Write a BCB command ("boot-recovery", "boot-rescue", "bootonce-bootloader",
 * etc.) + optional recovery args into misc. */
int abl_set_bcb_command(struct abl_ctx *c, const char *command, const char *args);

/* Write a recovery request into the BCB ("boot-recovery" + args such as
 * "recovery\n--fastboot\n") and to misc. */
int abl_request_recovery(struct abl_ctx *c, const char *args);

/* Partition I/O by name (with slot suffix), bounds-checked. */
int abl_part_read(struct abl_ctx *c, const char *name, uint64_t off, void *buf,
                  size_t len);
int abl_part_write(struct abl_ctx *c, const char *name, uint64_t off,
                   const void *buf, size_t len);

#endif
