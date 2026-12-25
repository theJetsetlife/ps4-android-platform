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

/* Facts the payload learned about the console (all optional). */
struct abl_facts {
  const char *model;       /* e.g. "CUH-1115A" */
  const char *southbridge; /* "aeolia", "belize", "baikal" */
  unsigned fw_version;     /* e.g. 900 */
  /* Extra kernel arguments for recovery only, e.g. the console's address as
   * "ip=10.0.0.13::0.0.0.0:255.255.255.0::eth0:off" so adbd and fastbootd
   * are reachable over TCP. NULL: none. */
  const char *recovery_cmdline;
  /* Kernel arguments the bootloader itself adds to every boot, locked or
   * not: only a development payload's netconsole target. NULL: none. */
  const char *debug_cmdline;
};

/* Trusted AVB public keys (avbtool extract_public_key format). */
struct abl_key {
  const uint8_t *data;
  size_t len;
  const char *name;
};

struct abl_ctx {
  const struct abl_disk *disk;
  struct gpt gpt;
  uint8_t misc[MISC_READ_SIZE];
  const struct gpt_part *misc_part;
  struct ab_ctrl ctrl;
  struct bcb bcb;
  struct abl_state state;
  const struct abl_key *keys;
  unsigned nkeys;
  struct abl_facts facts;
};

enum abl_vbstate { VB_GREEN, VB_YELLOW, VB_ORANGE };

struct abl_boot {
  enum boot_target target;
  int slot;
  enum abl_vbstate vbstate;
  const uint8_t *kernel; /* bzImage; points into avb data */
  size_t kernel_size;
  uint8_t *initrd;       /* malloc'd: vendor + generic ramdisks + bootconfig */
  size_t initrd_size;
  char cmdline[ABL_CMDLINE_MAX];
  unsigned vram_mb;
  void *avb_data;        /* AvbSlotVerifyData, owns kernel */
};

/* Read GPT, misc (BCB, A/B control, ps4-abl state). Repairs a missing or
 * corrupt A/B control in memory (written on the next misc commit). */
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

/*
 * Decide and load. For TARGET_BOOTLOADER nothing is loaded: the caller runs
 * the bootloader menu, then calls abl_load(TARGET_NORMAL or _RECOVERY).
 * Failed slots are marked unbootable and the next one is tried.
 */
int abl_decide(struct abl_ctx *c, struct boot_choice *ch);
int abl_load(struct abl_ctx *c, enum boot_target t, int slot, struct abl_boot *b);
void abl_boot_free(struct abl_boot *b);

/* Make slot the active one (as libboot_control SetActiveBootSlot) and
 * write the A/B control. */
int abl_set_active(struct abl_ctx *c, int slot);

/* Write a recovery request into the BCB ("boot-recovery" + args such as
 * "recovery\n--fastboot\n") and to misc. */
int abl_request_recovery(struct abl_ctx *c, const char *args);

/* Partition I/O by name (with slot suffix), bounds-checked. */
int abl_part_read(struct abl_ctx *c, const char *name, uint64_t off, void *buf,
                  size_t len);
int abl_part_write(struct abl_ctx *c, const char *name, uint64_t off,
                   const void *buf, size_t len);

#endif
