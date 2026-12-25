/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/avb/libavb/libavb.h"
#include "bootconfig.h"
#include "bootimg.h"
#include "boot.h"

/* ------------------------------------------------------------------ */
/* Partition I/O                                                       */
/* ------------------------------------------------------------------ */

static const struct gpt_part *part(struct abl_ctx *c, const char *name) {
  return gpt_find(&c->gpt, name);
}

int abl_part_read(struct abl_ctx *c, const char *name, uint64_t off, void *buf,
                  size_t len) {
  const struct gpt_part *p = part(c, name);
  if (!p)
    return ABL_ENOENT;
  if (!abl_fits(off, len, gpt_size(c->disk, p)))
    return ABL_EFORMAT;
  return c->disk->read(c->disk->ctx, gpt_offset(c->disk, p) + off, buf, len)
             ? ABL_EIO
             : ABL_OK;
}

int abl_part_write(struct abl_ctx *c, const char *name, uint64_t off,
                   const void *buf, size_t len) {
  const struct gpt_part *p = part(c, name);
  if (!p)
    return ABL_ENOENT;
  if (!c->disk->write)
    return ABL_EIO;
  if (!abl_fits(off, len, gpt_size(c->disk, p)))
    return ABL_EFORMAT;
  return c->disk->write(c->disk->ctx, gpt_offset(c->disk, p) + off, buf, len)
             ? ABL_EIO
             : ABL_OK;
}

/* ------------------------------------------------------------------ */
/* misc                                                                */
/* ------------------------------------------------------------------ */

static unsigned count_slots(struct abl_ctx *c) {
  unsigned n = 0;
  char name[40];
  while (n < AB_MAX_SLOTS) {
    snprintf(name, sizeof name, "boot%s", ab_suffix((int)n));
    if (!part(c, name))
      break;
    n++;
  }
  return n ? n : 1;
}

static int open_common(struct abl_ctx *c);

int abl_open(struct abl_ctx *c, const struct abl_disk *d,
             const struct abl_key *keys, unsigned nkeys,
             const struct abl_facts *facts) {
  int r;

  memset(c, 0, sizeof *c);
  c->disk = d;
  c->keys = keys;
  c->nkeys = nkeys;
  if (facts)
    c->facts = *facts;
  if ((r = gpt_read(d, &c->gpt)))
    return r;
  return open_common(c);
}

int abl_open_parts(struct abl_ctx *c, const struct abl_disk *d, const struct gpt *g,
                   const struct abl_key *keys, unsigned nkeys,
                   const struct abl_facts *facts) {
  memset(c, 0, sizeof *c);
  c->disk = d;
  c->keys = keys;
  c->nkeys = nkeys;
  if (facts)
    c->facts = *facts;
  c->gpt = *g;
  return open_common(c);
}

static int open_common(struct abl_ctx *c) {
  int r;
  const struct abl_disk *d = c->disk;

  c->misc_part = part(c, "misc");
  if (!c->misc_part || gpt_size(d, c->misc_part) < MISC_READ_SIZE) {
    abl_log("misc partition missing or too small");
    return ABL_ENOENT;
  }
  if ((r = abl_part_read(c, "misc", 0, c->misc, MISC_READ_SIZE)))
    return r;
  misc_read_bcb(c->misc, &c->bcb);
  if (ab_ctrl_decode(c->misc + MISC_CTRL_OFFSET, &c->ctrl)) {
    abl_log("misc: no valid A/B control, starting fresh");
    ab_ctrl_init(&c->ctrl, count_slots(c), -1);
  }
  if (abl_state_decode(c->misc + MISC_STATE_OFFSET, &c->state))
    abl_log("misc: no ps4-abl state, defaults (locked, VRAM %u MiB)",
            c->state.vram_mb);
  return ABL_OK;
}

int abl_commit_misc(struct abl_ctx *c, int bcb, int ctrl, int state) {
  int r = ABL_OK;
  if (bcb && !r)
    r = abl_part_write(c, "misc", 0, c->misc, MISC_BCB_SIZE);
  if (ctrl && !r) {
    ab_ctrl_encode(&c->ctrl, c->misc + MISC_CTRL_OFFSET);
    r = abl_part_write(c, "misc", MISC_CTRL_OFFSET, c->misc + MISC_CTRL_OFFSET,
                       MISC_CTRL_SIZE);
  }
  if (state && !r) {
    abl_state_encode(&c->state, c->misc + MISC_STATE_OFFSET);
    r = abl_part_write(c, "misc", MISC_STATE_OFFSET,
                       c->misc + MISC_STATE_OFFSET, MISC_STATE_SIZE);
  }
  if (r)
    abl_log("misc: write failed (%s)", abl_strerror(r));
  return r;
}

/* ------------------------------------------------------------------ */
/* Decision                                                            */
/* ------------------------------------------------------------------ */

static void set_bcb_recovery(struct abl_ctx *c, const char *args) {
  memset(c->misc, 0, MISC_BCB_SIZE);
  memcpy(c->misc, "boot-recovery", 13);
  memcpy(c->misc + 64, args, strlen(args));
  misc_read_bcb(c->misc, &c->bcb);
}

int abl_request_recovery(struct abl_ctx *c, const char *args) {
  if (strlen(args) >= 768)
    return ABL_EFORMAT;
  set_bcb_recovery(c, args);
  return abl_commit_misc(c, 1, 0, 0);
}

int abl_set_active(struct abl_ctx *c, int slot) {
  struct ab_ctrl *a = &c->ctrl;
  if (slot < 0 || (unsigned)slot >= a->nb_slot)
    return ABL_ENOSLOT;
  for (unsigned i = 0; i < a->nb_slot; i++)
    if ((int)i != slot && a->slot[i].priority >= 15)
      a->slot[i].priority = 14;
  a->slot[slot].priority = 15;
  a->slot[slot].tries_remaining = AB_DEFAULT_TRIES;
  a->slot[slot].successful_boot = 0;
  memcpy(a->slot_suffix, ab_suffix(slot), 3);
  return abl_commit_misc(c, 0, 1, 0);
}

int abl_decide(struct abl_ctx *c, struct boot_choice *ch) {
  /* A lock-state change asks for a data wipe before Android starts again. */
  if (c->state.flags & ABL_FLAG_WIPE_PENDING) {
    set_bcb_recovery(c, "recovery\n--wipe_data\n--reason=lock_state_change\n");
    c->state.flags &= ~ABL_FLAG_WIPE_PENDING;
    if (abl_commit_misc(c, 1, 0, 1))
      return ABL_EIO; /* never boot Android with a pending wipe unrecorded */
  }

  int r = ab_choose(&c->ctrl, &c->bcb, ch);
  if (ch->target == TARGET_BOOTLOADER) {
    misc_clear_command(c->misc); /* "bootonce" */
    misc_read_bcb(c->misc, &c->bcb);
    abl_commit_misc(c, 1, 0, 0);
    return ABL_OK;
  }
  if (ch->ctrl_changed && abl_commit_misc(c, 0, 1, 0))
    return ABL_EIO; /* a try we cannot record must not be spent */
  return r == ABL_ENOSLOT ? ABL_OK : r;
}

/* ------------------------------------------------------------------ */
/* AvbOps                                                              */
/* ------------------------------------------------------------------ */

static struct abl_ctx *ops_ctx(AvbOps *ops) { return ops->user_data; }

static AvbIOResult op_read(AvbOps *ops, const char *name, int64_t offset,
                           size_t n, void *buf, size_t *out_n) {
  struct abl_ctx *c = ops_ctx(ops);
  const struct gpt_part *p = part(c, name);
  if (!p)
    return AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
  uint64_t size = gpt_size(c->disk, p), off;
  if (offset < 0) {
    if ((uint64_t)-offset > size)
      return AVB_IO_RESULT_ERROR_RANGE_OUTSIDE_PARTITION;
    off = size - (uint64_t)-offset;
  } else {
    off = (uint64_t)offset;
    if (off > size)
      return AVB_IO_RESULT_ERROR_RANGE_OUTSIDE_PARTITION;
  }
  if (n > size - off)
    n = (size_t)(size - off);
  if (n && c->disk->read(c->disk->ctx, gpt_offset(c->disk, p) + off, buf, n))
    return AVB_IO_RESULT_ERROR_IO;
  *out_n = n;
  return AVB_IO_RESULT_OK;
}

static AvbIOResult op_size(AvbOps *ops, const char *name, uint64_t *out) {
  struct abl_ctx *c = ops_ctx(ops);
  const struct gpt_part *p = part(c, name);
  if (!p)
    return AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
  *out = gpt_size(c->disk, p);
  return AVB_IO_RESULT_OK;
}

static AvbIOResult op_key(AvbOps *ops, const uint8_t *key, size_t len,
                          const uint8_t *meta, size_t meta_len, bool *trusted) {
  struct abl_ctx *c = ops_ctx(ops);
  (void)meta;
  (void)meta_len;
  *trusted = false;
  for (unsigned i = 0; i < c->nkeys; i++)
    if (c->keys[i].len == len && !memcmp(c->keys[i].data, key, len)) {
      *trusted = true;
      abl_log("avb: vbmeta signed by trusted key %s", c->keys[i].name);
    }
  return AVB_IO_RESULT_OK;
}

static AvbIOResult op_rb_read(AvbOps *ops, size_t loc, uint64_t *out) {
  struct abl_ctx *c = ops_ctx(ops);
  if (loc >= ABL_ROLLBACK_SLOTS)
    return AVB_IO_RESULT_ERROR_NO_SUCH_VALUE;
  *out = c->state.rollback[loc];
  return AVB_IO_RESULT_OK;
}

static AvbIOResult op_rb_write(AvbOps *ops, size_t loc, uint64_t v) {
  struct abl_ctx *c = ops_ctx(ops);
  if (loc >= ABL_ROLLBACK_SLOTS)
    return AVB_IO_RESULT_ERROR_NO_SUCH_VALUE;
  c->state.rollback[loc] = v;
  return abl_commit_misc(c, 0, 0, 1) ? AVB_IO_RESULT_ERROR_IO : AVB_IO_RESULT_OK;
}

static AvbIOResult op_unlocked(AvbOps *ops, bool *out) {
  *out = (ops_ctx(ops)->state.flags & ABL_FLAG_UNLOCKED) != 0;
  return AVB_IO_RESULT_OK;
}

/* GPT GUIDs: first three fields little-endian, as Linux prints PARTUUID. */
static void guid_str(const uint8_t g[16], char out[37]) {
  snprintf(out, 37,
           "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
           g[3], g[2], g[1], g[0], g[5], g[4], g[7], g[6], g[8], g[9], g[10],
           g[11], g[12], g[13], g[14], g[15]);
}

static AvbIOResult op_guid(AvbOps *ops, const char *name, char *buf,
                           size_t len) {
  const struct gpt_part *p = part(ops_ctx(ops), name);
  if (!p)
    return AVB_IO_RESULT_ERROR_NO_SUCH_PARTITION;
  if (len < 37)
    return AVB_IO_RESULT_ERROR_INSUFFICIENT_SPACE;
  guid_str(p->part_guid, buf);
  return AVB_IO_RESULT_OK;
}

/* ------------------------------------------------------------------ */
/* Command line and bootconfig                                         */
/* ------------------------------------------------------------------ */

struct cmdline {
  char s[ABL_CMDLINE_MAX];
  size_t len;
  int overflow;
};

static void cl_add(struct cmdline *cl, const char *tok, size_t n) {
  if (cl->len + n + 2 > sizeof cl->s) {
    cl->overflow = 1;
    return;
  }
  if (cl->len)
    cl->s[cl->len++] = ' ';
  memcpy(cl->s + cl->len, tok, n);
  cl->len += n;
  cl->s[cl->len] = 0;
}

/* Keys ps4-abl owns; any value from an image or libavb is replaced. */
static const char *const owned_keys[] = {
    "androidboot.slot_suffix", "androidboot.force_normal_boot",
    "androidboot.verifiedbootstate", "androidboot.bootreason",
    "androidboot.ps4.model", "androidboot.ps4.southbridge",
    "androidboot.ps4.fw", "androidboot.bootloader", NULL};

static int owned(const char *key, size_t n) {
  for (const char *const *k = owned_keys; *k; k++)
    if (strlen(*k) == n && !memcmp(*k, key, n))
      return 1;
  return 0;
}

/*
 * Split a kernel command line (double quotes group). androidboot.* go to
 * bootconfig (GKI rule), the rest to the kernel command line.
 */
static int split_cmdline(const char *s, struct cmdline *cl,
                         struct bootconfig *bc) {
  while (*s) {
    while (*s == ' ' || *s == '\t' || *s == '\n')
      s++;
    if (!*s)
      break;
    const char *t = s;
    int q = 0;
    while (*s && (q || (*s != ' ' && *s != '\t' && *s != '\n'))) {
      if (*s == '"')
        q = !q;
      s++;
    }
    size_t n = (size_t)(s - t);
    if (n > 12 && !memcmp(t, "androidboot.", 12)) {
      const char *eq = memchr(t, '=', n);
      size_t kl = eq ? (size_t)(eq - t) : n;
      if (owned(t, kl))
        continue;
      char key[BOOTCONFIG_KEY_MAX], val[BOOTCONFIG_VAL_MAX];
      const char *vs = eq ? eq + 1 : "";
      size_t vl = eq ? n - kl - 1 : 0;
      if (vl >= 2 && vs[0] == '"' && vs[vl - 1] == '"') {
        vs++;
        vl -= 2;
      }
      if (kl >= sizeof key || vl >= sizeof val)
        return ABL_EFORMAT;
      memcpy(key, t, kl);
      key[kl] = 0;
      memcpy(val, vs, vl);
      val[vl] = 0;
      if (bootconfig_set(bc, key, val))
        return ABL_EFORMAT;
    } else if (n == 10 && !memcmp(t, "bootconfig", 10)) {
      continue; /* added once at the end */
    } else {
      cl_add(cl, t, n);
    }
  }
  return cl->overflow ? ABL_ENOSPC : ABL_OK;
}

/* ------------------------------------------------------------------ */
/* Load                                                                */
/* ------------------------------------------------------------------ */

static const AvbPartitionData *loaded(const AvbSlotVerifyData *d,
                                      const char *name) {
  for (size_t i = 0; i < d->num_loaded_partitions; i++)
    if (!strcmp(d->loaded_partitions[i].partition_name, name))
      return &d->loaded_partitions[i];
  return NULL;
}

struct piece {
  const uint8_t *p;
  size_t n;
};

static int vendor_ramdisks(const AvbPartitionData *vb, enum boot_target t,
                           struct piece *out, unsigned *nout,
                           struct vendor_boot_img *v) {
  *nout = 0;
  if (vendor_boot_parse_header(vb->data, vb->data_size, vb->data_size, v))
    return ABL_EFORMAT;
  if (v->version == 3) {
    out[(*nout)++] = (struct piece){vb->data + v->ramdisks.off, v->ramdisks.size};
    return ABL_OK;
  }
  struct img_span ts;
  uint32_t num, esz;
  if (vendor_boot_table_span(vb->data, v, &ts, &num, &esz) ||
      !abl_fits(ts.off, ts.size, vb->data_size) ||
      vendor_boot_parse_table(v, vb->data + ts.off, ts.size, num, esz))
    return ABL_EFORMAT;
  for (unsigned i = 0; i < v->rd_count; i++) {
    /* Normal boot: platform, DLKM and untyped fragments; recovery: all. */
    if (t == TARGET_NORMAL && v->rd[i].type == 2)
      continue;
    out[(*nout)++] = (struct piece){vb->data + v->rd[i].span.off, v->rd[i].span.size};
  }
  return ABL_OK;
}

void abl_boot_free(struct abl_boot *b) {
  free(b->initrd);
  if (b->avb_data)
    avb_slot_verify_data_free(b->avb_data);
  memset(b, 0, sizeof *b);
}

static int load_slot_inner(struct abl_ctx *c, enum boot_target t, int slot,
                           struct abl_boot *b) {
  static const char *const req_normal[] = {"boot", "init_boot", "vendor_boot", NULL};
  /* recovery.img may carry no kernel (BOARD_EXCLUDE_KERNEL_FROM_RECOVERY_IMAGE):
   * then the same slot's verified boot kernel and command line are used. */
  static const char *const req_recovery[] = {"boot", "recovery", "vendor_boot", NULL};
  const int unlocked = (c->state.flags & ABL_FLAG_UNLOCKED) != 0;
  AvbOps ops;
  AvbSlotVerifyData *d = NULL;
  int r;

  memset(b, 0, sizeof *b);
  b->target = t;
  b->slot = slot;
  memset(&ops, 0, sizeof ops);
  ops.user_data = c;
  ops.read_from_partition = op_read;
  ops.get_size_of_partition = op_size;
  ops.validate_vbmeta_public_key = op_key;
  ops.read_rollback_index = op_rb_read;
  ops.write_rollback_index = op_rb_write;
  ops.read_is_device_unlocked = op_unlocked;
  ops.get_unique_guid_for_partition = op_guid;

  AvbSlotVerifyResult vr = avb_slot_verify(
      &ops, t == TARGET_NORMAL ? req_normal : req_recovery, ab_suffix(slot),
      unlocked ? AVB_SLOT_VERIFY_FLAGS_ALLOW_VERIFICATION_ERROR
               : AVB_SLOT_VERIFY_FLAGS_NONE,
      AVB_HASHTREE_ERROR_MODE_RESTART_AND_INVALIDATE, &d);
  abl_log("avb: slot %s %s: %s", ab_suffix(slot),
          t == TARGET_NORMAL ? "android" : "recovery",
          avb_slot_verify_result_to_string(vr));
  if (!d) {
    /* Out of memory and disk errors say nothing about the slot: report
     * them as such, so the caller stops instead of marking it unbootable. */
    if (vr == AVB_SLOT_VERIFY_RESULT_ERROR_OOM)
      return ABL_ENOMEM;
    if (vr == AVB_SLOT_VERIFY_RESULT_ERROR_IO)
      return ABL_EIO;
    return ABL_EVERIFY;
  }
  b->avb_data = d;
  b->vbstate = vr == AVB_SLOT_VERIFY_RESULT_OK && !unlocked ? VB_GREEN : VB_ORANGE;

  /* Only images libavb loaded (hence described by vbmeta) are used. */
  const AvbPartitionData *bootp = loaded(d, "boot");
  const AvbPartitionData *recp = t == TARGET_RECOVERY ? loaded(d, "recovery") : NULL;
  const AvbPartitionData *ib = t == TARGET_NORMAL ? loaded(d, "init_boot") : NULL;
  const AvbPartitionData *vb = loaded(d, "vendor_boot");
  struct boot_img bi, ri, ii;
  int have_boot = bootp && boot_img_parse(bootp->data, bootp->data_size,
                                          bootp->data_size, &bi) == ABL_OK;
  int have_rec = recp && boot_img_parse(recp->data, recp->data_size,
                                        recp->data_size, &ri) == ABL_OK;
  if (t == TARGET_RECOVERY && !have_rec) {
    abl_log("no usable recovery image in slot %s", ab_suffix(slot));
    return ABL_EFORMAT;
  }
  /* The kernel image: recovery's own if it has one, else boot. */
  const AvbPartitionData *img;
  const struct boot_img *kimg;
  if (t == TARGET_RECOVERY && ri.kernel.size) {
    img = recp;
    kimg = &ri;
  } else if (have_boot && bi.kernel.size) {
    img = bootp;
    kimg = &bi;
  } else {
    abl_log("no usable kernel in slot %s", ab_suffix(slot));
    return ABL_EFORMAT;
  }
  b->kernel = img->data + kimg->kernel.off;
  b->kernel_size = kimg->kernel.size;

  struct piece pieces[VBOOT_MAX_RAMDISKS + 1];
  unsigned np = 0;
  static struct vendor_boot_img v;
  memset(&v, 0, sizeof v);
  if (vb && (r = vendor_ramdisks(vb, t, pieces, &np, &v)))
    return r;
  if (t == TARGET_RECOVERY) {
    if (ri.ramdisk.size)
      pieces[np++] = (struct piece){recp->data + ri.ramdisk.off, ri.ramdisk.size};
  } else if (ib && boot_img_parse(ib->data, ib->data_size, ib->data_size, &ii) == ABL_OK &&
             ii.ramdisk.size) {
    pieces[np++] = (struct piece){ib->data + ii.ramdisk.off, ii.ramdisk.size};
  } else if (have_boot && bi.ramdisk.size) {
    pieces[np++] = (struct piece){bootp->data + bi.ramdisk.off, bi.ramdisk.size};
  }
  if (!np) {
    abl_log("no ramdisk in slot %s", ab_suffix(slot));
    return ABL_EFORMAT;
  }

  /* Command line: image, vendor, libavb, then the dev-only extra line. */
  static struct bootconfig bc;
  struct cmdline *cl = calloc(1, sizeof *cl);
  if (!cl)
    return ABL_ENOSPC;
  bootconfig_init(&bc);
  if (vb && v.version == 4 && v.bootconfig.size &&
      bootconfig_merge_text(&bc, (const char *)vb->data + v.bootconfig.off,
                            v.bootconfig.size)) {
    free(cl);
    abl_log("vendor_boot bootconfig not understood");
    return ABL_EFORMAT;
  }
  r = split_cmdline(kimg->cmdline, cl, &bc);
  if (!r && t == TARGET_RECOVERY && kimg != &ri && ri.cmdline[0])
    r = split_cmdline(ri.cmdline, cl, &bc);
  if (!r && t == TARGET_RECOVERY && c->facts.recovery_cmdline)
    r = split_cmdline(c->facts.recovery_cmdline, cl, &bc);
  if (!r && c->facts.debug_cmdline)
    r = split_cmdline(c->facts.debug_cmdline, cl, &bc);
  if (!r && vb)
    r = split_cmdline(v.cmdline, cl, &bc);
  if (!r && d->cmdline)
    r = split_cmdline(d->cmdline, cl, &bc);
  if (!r && unlocked && c->state.extra_cmdline[0])
    r = split_cmdline(c->state.extra_cmdline, cl, &bc);
  if (!r)
    cl_add(cl, "bootconfig", 10);
  if (r || cl->overflow) {
    free(cl);
    return r ? r : ABL_ENOSPC;
  }

  bootconfig_set(&bc, "androidboot.slot_suffix", ab_suffix(slot));
  if (t == TARGET_NORMAL)
    bootconfig_set(&bc, "androidboot.force_normal_boot", "1");
  bootconfig_set(&bc, "androidboot.verifiedbootstate",
                 b->vbstate == VB_GREEN ? "green" : "orange");
  bootconfig_set(&bc, "androidboot.bootloader", "ps4-abl");
  if (c->facts.model)
    bootconfig_set(&bc, "androidboot.ps4.model", c->facts.model);
  if (c->facts.southbridge)
    bootconfig_set(&bc, "androidboot.ps4.southbridge", c->facts.southbridge);
  if (c->facts.fw_version) {
    char fw[16];
    snprintf(fw, sizeof fw, "%u", c->facts.fw_version);
    bootconfig_set(&bc, "androidboot.ps4.fw", fw);
  }
  if (bc.overflow) {
    free(cl);
    return ABL_ENOSPC;
  }
  memcpy(b->cmdline, cl->s, cl->len + 1);
  free(cl);

  /* initramfs = vendor ramdisks + generic ramdisk + bootconfig. Each piece
   * starts 4-byte aligned; the kernel skips the NUL padding between them. */
  size_t total = 0;
  for (unsigned i = 0; i < np; i++)
    total += abl_align_up(pieces[i].n, 4);
  size_t cap = total + BOOTCONFIG_MAX + 64;
  b->initrd = malloc(cap);
  if (!b->initrd)
    return ABL_ENOSPC;
  size_t used = 0;
  for (unsigned i = 0; i < np; i++) {
    memcpy(b->initrd + used, pieces[i].p, pieces[i].n);
    used += pieces[i].n;
    while (used % 4)
      b->initrd[used++] = 0;
  }
  b->initrd_size = bootconfig_append(&bc, b->initrd, used, cap);
  if (!b->initrd_size)
    return ABL_ENOSPC;
  b->vram_mb = c->state.vram_mb;

  /* A verified, previously successful slot raises the stored rollback
   * indexes (never on a first, untested boot). */
  if (t == TARGET_NORMAL && b->vbstate == VB_GREEN &&
      c->ctrl.slot[slot].successful_boot) {
    int changed = 0;
    for (int i = 0; i < ABL_ROLLBACK_SLOTS && i < AVB_MAX_NUMBER_OF_ROLLBACK_INDEX_LOCATIONS; i++)
      if (d->rollback_indexes[i] > c->state.rollback[i]) {
        c->state.rollback[i] = d->rollback_indexes[i];
        changed = 1;
      }
    if (changed)
      abl_commit_misc(c, 0, 0, 1);
  }
  abl_log("boot: slot %s %s, %s, kernel %zu, initrd %zu, cmdline %zu",
          ab_suffix(slot), t == TARGET_NORMAL ? "android" : "recovery",
          b->vbstate == VB_GREEN ? "green" : "orange", b->kernel_size,
          b->initrd_size, strlen(b->cmdline));
  return ABL_OK;
}

/* A failed load leaves nothing allocated behind. */
static int load_slot(struct abl_ctx *c, enum boot_target t, int slot,
                     struct abl_boot *b) {
  int r = load_slot_inner(c, t, slot, b);
  if (r)
    abl_boot_free(b);
  return r;
}

int abl_load(struct abl_ctx *c, enum boot_target t, int slot, struct abl_boot *b) {
  for (;;) {
    int r = load_slot(c, t, slot, b);
    if (r == ABL_OK)
      return ABL_OK;
    if (t != TARGET_NORMAL)
      return r; /* recovery failing has nowhere further to go */
    /* Only a bad image condemns a slot. Memory or disk trouble is the
     * environment's: stop with the reason and leave the A/B state alone. */
    if (r == ABL_ENOMEM || r == ABL_EIO || r == ABL_ENOSPC) {
      abl_log("slot %s not loaded (%s); A/B state unchanged", ab_suffix(slot),
              abl_strerror(r));
      return r;
    }

    /* This slot cannot boot: mark it, then let the policy pick again. */
    ab_mark_unbootable(&c->ctrl, slot);
    abl_commit_misc(c, 0, 1, 0);
    struct boot_choice ch;
    ab_choose(&c->ctrl, &c->bcb, &ch);
    if (ch.ctrl_changed)
      abl_commit_misc(c, 0, 1, 0);
    if (ch.target != TARGET_NORMAL) {
      abl_log("no bootable slot left, trying recovery");
      return load_slot(c, TARGET_RECOVERY, ch.slot, b);
    }
    slot = ch.slot;
  }
}
