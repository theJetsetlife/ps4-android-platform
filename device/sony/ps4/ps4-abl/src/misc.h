/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * The misc partition, in the AOSP format shared with recovery, the boot HAL
 * (libboot_control) and update_engine:
 *
 *   0     bootloader_message: command[32] status[32] recovery[768] stage[32]
 *   2048  bootloader_control (32 bytes, magic "BCAB" = 0x42414342 LE):
 *           0 slot_suffix[4]   4 magic   8 version (1)
 *           9..10 bit-packed: nb_slot bits 0-2, recovery_tries_remaining
 *                 bits 3-5, merge_status bits 6-8 (straddles into byte 10)
 *           11 reserved   12..19 slot_metadata[4] (2 bytes each)
 *           20..27 reserved   28 crc32_le over bytes 0..27
 *         slot_metadata byte 0: priority bits 0-3, tries_remaining bits 4-6,
 *         successful_boot bit 7; byte 1: verity_corrupted bit 0.
 *
 * Bit positions are those GCC/Clang give the packed bitfields on
 * little-endian x86; tests/conformance.c checks them against the AOSP header.
 */
#ifndef ABL_MISC_H
#define ABL_MISC_H

#include "abl.h"

#define MISC_BCB_SIZE 2048
#define MISC_CTRL_OFFSET 2048
#define MISC_CTRL_SIZE 32
#define ABL_BOOT_CTRL_MAGIC 0x42414342u
#define ABL_BOOT_CTRL_VERSION 1
#define AB_MAX_SLOTS 4
#define AB_DEFAULT_TRIES 7
#define AB_DEFAULT_PRIORITY 7

struct ab_slot {
  unsigned priority;        /* 0 = unbootable, 15 = highest */
  unsigned tries_remaining; /* 0..7 */
  unsigned successful_boot; /* 0/1 */
  unsigned verity_corrupted;
};

struct ab_ctrl {
  char slot_suffix[4];
  unsigned version;
  unsigned nb_slot;
  unsigned recovery_tries_remaining;
  unsigned merge_status; /* Virtual A/B snapshot merge state, kept as is */
  struct ab_slot slot[AB_MAX_SLOTS];
  uint8_t raw[MISC_CTRL_SIZE]; /* the bytes as read; preserves reserved */
};

struct bcb {
  char command[33];
  char status[33];
  char recovery[769];
};

int misc_read_bcb(const uint8_t misc[MISC_BCB_SIZE], struct bcb *b);
/* Clear the BCB command field in a misc buffer (for "bootonce-" commands). */
void misc_clear_command(uint8_t misc[MISC_BCB_SIZE]);

/* Decode; ABL_EFORMAT on bad magic, version or CRC. */
int ab_ctrl_decode(const uint8_t raw[MISC_CTRL_SIZE], struct ab_ctrl *c);
/* Encode (reserved bytes from c->raw kept), CRC filled in. */
void ab_ctrl_encode(const struct ab_ctrl *c, uint8_t raw[MISC_CTRL_SIZE]);
/* Fresh state as libboot_control writes it: n slots, priority 7, 7 tries,
 * `current` marked successful (or none if current < 0). */
void ab_ctrl_init(struct ab_ctrl *c, unsigned nb_slot, int current);

enum boot_target { TARGET_NORMAL, TARGET_RECOVERY, TARGET_BOOTLOADER };

/*
 * ps4-abl's own record, in the misc vendor area (2..16 KiB is reserved for
 * the bootloader by bootloader_message_core.h; bootloader_control uses the
 * first 32 bytes of it). 512 bytes at 8 KiB:
 *   0 "PABL"  4 version (1)  8 flags  12 vram_mb
 *   16 rollback_index[32] (u64 LE)  272 extra_cmdline[224] (NUL-terminated)
 *   496 channel  500 next_channel (enum abl_channel, 0 in older records)
 *   508 crc32 over bytes 0..507
 */
#define MISC_STATE_OFFSET 8192
#define MISC_STATE_SIZE 512
#define MISC_DIAG_OFFSET 8704
#define MISC_DIAG_SIZE 4096
#define MISC_READ_SIZE (16 * 1024)
#define ABL_STATE_MAGIC 0x4c424150u /* "PABL" */
#define ABL_STATE_VERSION 1
#define ABL_DIAG_MAGIC 0x474c4450u /* "PDLG" */
#define ABL_DIAG_VERSION 1
#define ABL_DIAG_LOG_MAX 3840
#define ABL_FLAG_UNLOCKED 1u
#define ABL_FLAG_WIPE_PENDING 2u
#define ABL_ROLLBACK_SLOTS 32
#define ABL_EXTRA_CMDLINE 224
#define ABL_DEFAULT_VRAM_MB 3072

/* Virtual A/B snapshot merge status values from AOSP boot_control_private.h */
#define AB_MERGE_STATUS_NONE 0u
#define AB_MERGE_STATUS_UNKNOWN 1u
#define AB_MERGE_STATUS_SNAPSHOTTED 2u
#define AB_MERGE_STATUS_MERGING 3u
#define AB_MERGE_STATUS_CANCELLED 4u

/*
 * Release channel. Each one has its own AVB key. A console starts without one
 * and takes the channel of the first image that boots successfully; from then
 * on only that channel's key is accepted.
 */
enum abl_channel {
  ABL_CHANNEL_NONE, /* not pinned yet; also the AOSP test key's channel */
  ABL_CHANNEL_STABLE,
  ABL_CHANNEL_BETA,
  ABL_CHANNEL_DEV,
  ABL_CHANNELS
};
const char *abl_channel_name(uint32_t channel);
/* ABL_CHANNEL_NONE for an unknown name. */
uint32_t abl_channel_from_name(const char *name);

struct abl_state {
  uint32_t flags;
  uint32_t vram_mb;
  uint64_t rollback[ABL_ROLLBACK_SLOTS];
  char extra_cmdline[ABL_EXTRA_CMDLINE]; /* honoured only when unlocked */
  uint32_t channel;
  uint32_t next_channel; /* asked for; abl_decide() switches and wipes */
};

/*
 * Persistent boot and kexec diagnostic record stored in misc at offset 8704
 * (4096 bytes, within the 2..16 KiB bootloader-reserved region):
 *   0   "PDLG" (u32 LE)
 *   4   version (1, u32 LE)
 *   8   boot_count (u32 LE)
 *   12  kexec_count (u32 LE)
 *   16  last_target (u32 LE)
 *   20  last_slot (i32 LE)
 *   24  last_error (i32 LE)
 *   28  reserved (u32 LE)
 *   32  last_reason[64]
 *   96  reserved2[156]
 *   252 log_len (u32 LE)
 *   256 log[3836] (NUL-terminated ring/tail of boot lines)
 *   4092 crc32 over bytes 0..4091
 */
struct abl_diag {
  uint32_t boot_count;
  uint32_t kexec_count;
  uint32_t last_target;
  int32_t last_slot;
  int32_t last_error;
  char last_reason[64];
  char log[3836];
};

/* ABL_EFORMAT on bad magic/version/CRC; *st is then the default (locked). */
int abl_state_decode(const uint8_t raw[MISC_STATE_SIZE], struct abl_state *st);
void abl_state_encode(const struct abl_state *st, uint8_t raw[MISC_STATE_SIZE]);
void abl_state_default(struct abl_state *st);

int abl_diag_decode(const uint8_t raw[MISC_DIAG_SIZE], struct abl_diag *dg);
void abl_diag_encode(const struct abl_diag *dg, uint8_t raw[MISC_DIAG_SIZE]);
void abl_diag_append(struct abl_diag *dg, const char *line);

/* Returns 1 when Virtual A/B snapshot merge/pending state blocks unsafe writes. */
static inline int ab_is_snapshot_active(const struct ab_ctrl *c) {
  return c->merge_status == AB_MERGE_STATUS_SNAPSHOTTED ||
         c->merge_status == AB_MERGE_STATUS_MERGING;
}

struct boot_choice {
  enum boot_target target;
  int slot;          /* slot to load the image from */
  int ctrl_changed;  /* ctrl must be written back before loading */
  const char *reason;/* androidboot.bootreason candidate, or NULL */
};

/*
 * The bootloader's slot policy:
 *  - a BCB "bootonce-bootloader" command -> bootloader mode (the caller
 *    clears it, so it applies once);
 *  - a BCB "boot-recovery" / "boot-fastboot" command -> recovery;
 *  - otherwise the bootable slot (priority > 0 and tries or successful) with
 *    the highest priority, lower index on a tie. If it has not booted
 *    successfully, one try is used up now; a slot with no tries left is
 *    marked unbootable (priority 0) and the next one is chosen;
 *  - no bootable slot -> recovery of the active slot.
 */
int ab_choose(struct ab_ctrl *c, const struct bcb *b, struct boot_choice *out);

/* Mark a slot unbootable after it failed to load or verify. */
void ab_mark_unbootable(struct ab_ctrl *c, int slot);

static inline const char *ab_suffix(int slot) {
  static const char *s[AB_MAX_SLOTS] = {"_a", "_b", "_c", "_d"};
  return (slot >= 0 && slot < AB_MAX_SLOTS) ? s[slot] : "";
}

#endif
