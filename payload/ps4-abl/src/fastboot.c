/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bootimg.h"
#include "fastboot.h"

#define FB_RESP 256
#define SPARSE_MAGIC 0xed26ff3au

struct fb {
  struct abl_ctx *c;
  const struct fb_io *io;
  const struct fb_ui *ui;
  uint8_t *dl;      /* downloaded data */
  size_t dl_size;
  uint8_t pkt[4096];
  size_t pkt_len;
};

/* ---------------- framing ---------------- */

static int send_pkt(struct fb *f, const void *data, size_t n) {
  uint8_t h[8];
  for (int i = 0; i < 8; i++)
    h[i] = (uint8_t)((uint64_t)n >> (56 - 8 * i));
  return f->io->write(f->io->ctx, h, 8) || f->io->write(f->io->ctx, data, n);
}

static int recv_len(struct fb *f, uint64_t *n) {
  uint8_t h[8];
  if (f->io->read(f->io->ctx, h, 8))
    return -1;
  *n = 0;
  for (int i = 0; i < 8; i++)
    *n = (*n << 8) | h[i];
  return 0;
}

static int recv_cmd(struct fb *f) {
  uint64_t n;
  if (recv_len(f, &n) || n == 0 || n >= sizeof f->pkt)
    return -1;
  if (f->io->read(f->io->ctx, f->pkt, (size_t)n))
    return -1;
  f->pkt[n] = 0;
  f->pkt_len = (size_t)n;
  return 0;
}

static int reply(struct fb *f, const char *kind, const char *fmt, ...) {
  char buf[FB_RESP];
  size_t k = strlen(kind);
  memcpy(buf, kind, k);
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf + k, sizeof buf - k, fmt, ap);
  va_end(ap);
  if (n < 0)
    n = 0;
  if ((size_t)n >= sizeof buf - k)
    n = (int)(sizeof buf - k - 1);
  return send_pkt(f, buf, k + (size_t)n);
}
#define OKAY(...) reply(f, "OKAY", __VA_ARGS__)
#define FAIL(...) reply(f, "FAIL", __VA_ARGS__)
#define INFO(...) reply(f, "INFO", __VA_ARGS__)

/* ---------------- helpers ---------------- */

static int unlocked(struct fb *f) {
  return (f->c->state.flags & ABL_FLAG_UNLOCKED) != 0;
}

static int cur_slot(struct fb *f) {
  const struct ab_ctrl *a = &f->c->ctrl;
  for (unsigned i = 0; i < a->nb_slot; i++)
    if (!memcmp(a->slot_suffix, ab_suffix((int)i), 3))
      return (int)i;
  return 0;
}

static int slot_from_letter(struct fb *f, const char *s) {
  if (s[0] == '_')
    s++;
  if (s[0] >= 'a' && s[0] < 'a' + (int)f->c->ctrl.nb_slot && !s[1])
    return s[0] - 'a';
  return -1;
}

/* "boot" -> "boot_a" (current slot) when only the slotted name exists. */
static const char *resolve(struct fb *f, const char *name, char *out, size_t cap) {
  if (gpt_find(&f->c->gpt, name)) {
    snprintf(out, cap, "%s", name);
    return out;
  }
  snprintf(out, cap, "%s%s", name, ab_suffix(cur_slot(f)));
  return gpt_find(&f->c->gpt, out) ? out : NULL;
}

static int has_slot(struct fb *f, const char *name) {
  char n[64];
  snprintf(n, sizeof n, "%s_a", name);
  return gpt_find(&f->c->gpt, n) != NULL;
}

/* ---------------- getvar ---------------- */

static const char *merge_name(unsigned m) {
  switch (m) {
  case 2: return "snapshotted";
  case 3: return "merging";
  default: return "none";
  }
}

static const char *part_type_name(const char *part) {
  if (!strcmp(part, "userdata") || !strcmp(part, "metadata"))
    return "ext4";
  if (!strcmp(part, "EFI-SYSTEM"))
    return "vfat";
  return "raw";
}

static int unlock_ability_allowed(struct fb *f) {
  if (!f->ui || !f->ui->confirm)
    return 0;
  int frp_allowed = 0;
  int r = abl_frp_unlock_allowed(f->c, &frp_allowed);
  if (r != ABL_OK)
    return 0;
  return frp_allowed ? 1 : 0;
}

static int getvar_one(struct fb *f, const char *v, char *out, size_t cap) {
  struct abl_ctx *c = f->c;
  const struct gpt_part *p;
  int s;
  char name[64];

  if (!strcmp(v, "version")) snprintf(out, cap, "0.4");
  else if (!strcmp(v, "version-bootloader")) snprintf(out, cap, "%s", ABL_VERSION_STRING);
  else if (!strcmp(v, "version-baseband")) snprintf(out, cap, "N/A");
  else if (!strcmp(v, "product")) snprintf(out, cap, "ps4");
  else if (!strcmp(v, "variant")) snprintf(out, cap, "%s", c->facts.southbridge ? c->facts.southbridge : "ps4");
  else if (!strcmp(v, "hw-revision")) snprintf(out, cap, "%s", c->facts.model ? c->facts.model : "PS4");
  else if (!strcmp(v, "serialno")) snprintf(out, cap, "%s", c->facts.model ? c->facts.model : "ps4");
  else if (!strcmp(v, "secure")) snprintf(out, cap, "%s", unlocked(f) ? "no" : "yes");
  else if (!strcmp(v, "unlocked")) snprintf(out, cap, "%s", unlocked(f) ? "yes" : "no");
  else if (!strcmp(v, "off-mode-charge")) snprintf(out, cap, "0");
  else if (!strcmp(v, "battery-voltage")) snprintf(out, cap, "0");
  else if (!strcmp(v, "battery-soc-ok")) snprintf(out, cap, "yes");
  else if (!strcmp(v, "max-download-size")) snprintf(out, cap, "0x%x", FB_MAX_DOWNLOAD);
  else if (!strcmp(v, "current-slot")) snprintf(out, cap, "%c", 'a' + cur_slot(f));
  else if (!strcmp(v, "slot-count")) snprintf(out, cap, "%u", c->ctrl.nb_slot);
  else if (!strcmp(v, "is-userspace")) snprintf(out, cap, "no");
  else if (!strcmp(v, "super-partition-name")) snprintf(out, cap, "super");
  else if (!strcmp(v, "snapshot-update-status")) snprintf(out, cap, "%s", merge_name(c->ctrl.merge_status));
  else if (!strcmp(v, "ps4-vram-mb")) snprintf(out, cap, "%u", c->state.vram_mb);
  else if (!strcmp(v, "ps4-southbridge")) snprintf(out, cap, "%s", c->facts.southbridge ? c->facts.southbridge : "unknown");
  else if (!strcmp(v, "ps4-channel")) snprintf(out, cap, "%s", abl_channel_name(c->state.channel));
  else if (!strcmp(v, "ps4-unlock-ability")) snprintf(out, cap, "%d", unlock_ability_allowed(f));
  else if (!strncmp(v, "has-slot:", 9)) snprintf(out, cap, "%s", has_slot(f, v + 9) ? "yes" : "no");
  else if (!strncmp(v, "is-logical:", 11)) snprintf(out, cap, "no");
  else if (!strncmp(v, "partition-size:", 15) && (p = gpt_find(&c->gpt, resolve(f, v + 15, name, sizeof name) ? name : "")))
    snprintf(out, cap, "0x%llx", (unsigned long long)gpt_size(c->disk, p));
  else if (!strncmp(v, "partition-type:", 15) && resolve(f, v + 15, name, sizeof name))
    snprintf(out, cap, "%s", part_type_name(name));
  else if (!strncmp(v, "slot-successful:", 16) && (s = slot_from_letter(f, v + 16)) >= 0)
    snprintf(out, cap, "%s", c->ctrl.slot[s].successful_boot ? "yes" : "no");
  else if (!strncmp(v, "slot-unbootable:", 16) && (s = slot_from_letter(f, v + 16)) >= 0)
    snprintf(out, cap, "%s", c->ctrl.slot[s].priority ? "no" : "yes");
  else if (!strncmp(v, "slot-retry-count:", 17) && (s = slot_from_letter(f, v + 17)) >= 0)
    snprintf(out, cap, "%u", c->ctrl.slot[s].tries_remaining);
  else
    return -1;
  return 0;
}

static int cmd_getvar(struct fb *f, const char *v) {
  char out[FB_RESP];
  if (strcmp(v, "all")) {
    if (getvar_one(f, v, out, sizeof out))
      return FAIL("GetVar Variable Not found");
    return OKAY("%s", out);
  }
  static const char *const simple[] = {
      "version", "version-bootloader", "version-baseband", "product", "variant",
      "hw-revision", "serialno", "secure", "unlocked", "off-mode-charge",
      "battery-voltage", "battery-soc-ok", "max-download-size", "current-slot",
      "slot-count", "is-userspace", "super-partition-name",
      "snapshot-update-status", "ps4-vram-mb", "ps4-southbridge",
      "ps4-channel", "ps4-unlock-ability", NULL};
  for (const char *const *k = simple; *k; k++)
    if (!getvar_one(f, *k, out, sizeof out) && INFO("%s:%s", *k, out))
      return -1;
  for (unsigned s = 0; s < f->c->ctrl.nb_slot; s++) {
    const struct ab_slot *a = &f->c->ctrl.slot[s];
    if (INFO("slot-successful:%c:%s", 'a' + s, a->successful_boot ? "yes" : "no") ||
        INFO("slot-unbootable:%c:%s", 'a' + s, a->priority ? "no" : "yes") ||
        INFO("slot-retry-count:%c:%u", 'a' + s, a->tries_remaining))
      return -1;
  }
  for (unsigned i = 0; i < f->c->gpt.count; i++) {
    const struct gpt_part *p = &f->c->gpt.part[i];
    if (INFO("partition-size:%s:0x%llx", p->name,
             (unsigned long long)gpt_size(f->c->disk, p)) ||
        INFO("partition-type:%s:%s", p->name, part_type_name(p->name)))
      return -1;
  }
  return OKAY("");
}

/* ---------------- download / flash / erase ---------------- */

static int cmd_download(struct fb *f, const char *arg) {
  char *end;
  unsigned long n = strtoul(arg, &end, 16);
  if (*end || n == 0 || n > FB_MAX_DOWNLOAD)
    return FAIL("download size invalid (max 0x%x)", FB_MAX_DOWNLOAD);
  free(f->dl);
  f->dl_size = 0;
  f->dl = malloc(n);
  if (!f->dl)
    return FAIL("out of memory");
  if (reply(f, "DATA", "%08lx", n))
    return -1;
  size_t got = 0;
  while (got < n) {
    uint64_t len;
    if (recv_len(f, &len) || len == 0 || len > n - got)
      return -1;
    if (f->io->read(f->io->ctx, f->dl + got, (size_t)len))
      return -1;
    got += (size_t)len;
  }
  f->dl_size = n;
  return OKAY("");
}

static int write_zeros(struct abl_ctx *c, const char *part, uint64_t off, uint64_t n) {
  static uint8_t zero[1 << 20];
  while (n) {
    size_t k = n > sizeof zero ? sizeof zero : (size_t)n;
    int r = abl_part_write(c, part, off, zero, k);
    if (r)
      return r;
    off += k;
    n -= k;
  }
  return ABL_OK;
}

static int write_fill(struct abl_ctx *c, const char *part, uint64_t off,
                      uint64_t n, uint32_t fill) {
  static uint8_t buf[1 << 16];
  if (fill == 0)
    return write_zeros(c, part, off, n);
  for (size_t i = 0; i < sizeof buf; i += 4)
    abl_put_le32(buf + i, fill);
  while (n) {
    size_t k = n > sizeof buf ? sizeof buf : (size_t)n;
    int r = abl_part_write(c, part, off, buf, k);
    if (r)
      return r;
    off += k;
    n -= k;
  }
  return ABL_OK;
}

/*
 * Android sparse image (system/core/libsparse/sparse_format.h). The client
 * splits big images into several sparse downloads; each one carries its
 * absolute position as leading DONT_CARE chunks, so offsets add up from 0.
 */
static int flash_sparse(struct fb *f, const char *part, const char **why) {
  const uint8_t *d = f->dl;
  size_t n = f->dl_size;
  uint64_t psize = gpt_size(f->c->disk, gpt_find(&f->c->gpt, part));

  *why = "bad sparse image";
  if (n < 28 || abl_le16(d + 4) != 1)
    return ABL_EFORMAT;
  uint32_t fhs = abl_le16(d + 8), chs = abl_le16(d + 10), blk = abl_le32(d + 12);
  uint32_t total_blks = abl_le32(d + 16), chunks = abl_le32(d + 20);
  if (fhs < 28 || chs < 12 || blk == 0 || blk % 4 || fhs > n)
    return ABL_EFORMAT;
  if ((uint64_t)total_blks * blk > psize) {
    *why = "image is larger than the partition";
    return ABL_ENOSPC;
  }
  size_t pos = fhs;
  uint64_t out = 0;
  for (uint32_t i = 0; i < chunks; i++) {
    if (!abl_fits(pos, chs, n))
      return ABL_EFORMAT;
    uint16_t type = abl_le16(d + pos);
    uint64_t blocks = abl_le32(d + pos + 4), total = abl_le32(d + pos + 8);
    uint64_t bytes = blocks * blk;
    if (total < chs || !abl_fits(pos, total, n) || !abl_fits(out, bytes, psize))
      return ABL_EFORMAT;
    const uint8_t *body = d + pos + chs;
    uint64_t body_len = total - chs;
    int r = ABL_OK;
    switch (type) {
    case 0xCAC1: /* raw */
      if (body_len != bytes)
        return ABL_EFORMAT;
      r = abl_part_write(f->c, part, out, body, (size_t)bytes);
      break;
    case 0xCAC2: /* fill */
      if (body_len != 4)
        return ABL_EFORMAT;
      r = write_fill(f->c, part, out, bytes, abl_le32(body));
      break;
    case 0xCAC3: /* don't care */
      break;
    case 0xCAC4: /* crc32 */
      bytes = 0;
      break;
    default:
      return ABL_EFORMAT;
    }
    if (r) {
      *why = "write failed";
      return r;
    }
    out += bytes;
    pos += (size_t)total;
  }
  return ABL_OK;
}

static int locked_refusal(struct fb *f, const char *what) {
  return FAIL("%s is not allowed when the bootloader is locked", what);
}

static int snapshot_blocks_part(struct fb *f, const char *part) {
  if (!ab_is_snapshot_active(&f->c->ctrl))
    return 0;
  return !strcmp(part, "super") || !strcmp(part, "userdata") ||
         !strcmp(part, "metadata");
}

/*
 * misc was just flashed or erased: follow its new content, but keep the lock
 * state, an owed data wipe, the rollback indexes and the channel. Only `flashing lock` and
 * `flashing unlock` change those, and both erase the user data.
 */
static int misc_replaced(struct fb *f, uint32_t flags, const uint64_t *rollback,
                         uint32_t channel) {
  struct abl_ctx *c = f->c;
  int r = abl_part_read(c, "misc", 0, c->misc, MISC_READ_SIZE);
  if (r)
    return r;
  misc_read_bcb(c->misc, &c->bcb);
  if (ab_ctrl_decode(c->misc + MISC_CTRL_OFFSET, &c->ctrl))
    ab_ctrl_init(&c->ctrl, 2, -1);
  abl_state_decode(c->misc + MISC_STATE_OFFSET, &c->state);
  c->state.flags = flags;
  c->state.channel = channel;
  c->state.next_channel = ABL_CHANNEL_NONE;
  memcpy(c->state.rollback, rollback, sizeof c->state.rollback);
  return abl_commit_misc(c, 0, 0, 1);
}

static uint32_t flags_to_keep(const struct abl_ctx *c) {
  return c->state.flags | (abl_wipe_owed(c) ? ABL_FLAG_WIPE_PENDING : 0);
}

static int cmd_flash(struct fb *f, const char *arg) {
  char part[64];
  if (!unlocked(f))
    return locked_refusal(f, "Flashing");
  if (!f->dl)
    return FAIL("no data downloaded");
  if (!resolve(f, arg, part, sizeof part))
    return FAIL("partition %s does not exist", arg);
  if (snapshot_blocks_part(f, part))
    return FAIL("Flashing %s is not allowed while a snapshot update is in progress (%s)",
                part, merge_name(f->c->ctrl.merge_status));
  const struct gpt_part *p = gpt_find(&f->c->gpt, part);
  const uint32_t flags = flags_to_keep(f->c);
  uint64_t rollback[ABL_ROLLBACK_SLOTS];
  memcpy(rollback, f->c->state.rollback, sizeof rollback);
  if (f->dl_size >= 4 && abl_le32(f->dl) == SPARSE_MAGIC) {
    const char *why;
    if (flash_sparse(f, part, &why))
      return FAIL("%s: %s", part, why);
  } else {
    if (f->dl_size > gpt_size(f->c->disk, p))
      return FAIL("image (%zu bytes) does not fit %s", f->dl_size, part);
    if (abl_part_write(f->c, part, 0, f->dl, f->dl_size))
      return FAIL("write to %s failed", part);
  }
  if (!strcmp(part, "misc") && misc_replaced(f, flags, rollback, f->c->state.channel))
    return FAIL("misc was written, but the lock state could not be restored");
  if (f->ui && f->ui->status) {
    char s[96];
    snprintf(s, sizeof s, "fastboot: flashed %s", part);
    f->ui->status(f->ui->ctx, s);
  }
  return OKAY("");
}

/*
 * erase: partitions up to 256 MiB are zeroed fully. Larger ones (super,
 * userdata) get their first and last 16 MiB zeroed: that removes every
 * filesystem superblock, the LP metadata and the AVB footer, so the
 * partition reads as empty; the client then formats userdata if asked.
 */
static int cmd_erase(struct fb *f, const char *arg) {
  char part[64];
  if (!unlocked(f))
    return locked_refusal(f, "Erasing");
  if (!resolve(f, arg, part, sizeof part))
    return FAIL("partition %s does not exist", arg);
  if (snapshot_blocks_part(f, part))
    return FAIL("Erasing %s is not allowed while a snapshot update is in progress (%s)",
                part, merge_name(f->c->ctrl.merge_status));
  uint64_t size = gpt_size(f->c->disk, gpt_find(&f->c->gpt, part));
  const uint64_t edge = 16ull << 20;
  const uint32_t flags = flags_to_keep(f->c);
  uint64_t rollback[ABL_ROLLBACK_SLOTS];
  memcpy(rollback, f->c->state.rollback, sizeof rollback);
  int r;
  if (size <= 256ull << 20)
    r = write_zeros(f->c, part, 0, size);
  else
    r = write_zeros(f->c, part, 0, edge) ? ABL_EIO
                                         : write_zeros(f->c, part, size - edge, edge);
  if (r)
    return FAIL("erase of %s failed", part);
  if (!strcmp(part, "misc") && misc_replaced(f, flags, rollback, f->c->state.channel))
    return FAIL("misc was erased, but the lock state could not be restored");
  return OKAY("");
}

static int cmd_set_active(struct fb *f, const char *arg) {
  if (!unlocked(f))
    return locked_refusal(f, "Changing the active slot");
  if (ab_is_snapshot_active(&f->c->ctrl))
    return FAIL("Changing active slot is not allowed while a snapshot update is in progress (%s)",
                merge_name(f->c->ctrl.merge_status));
  int s = slot_from_letter(f, arg);
  if (s < 0)
    return FAIL("invalid slot %s", arg);
  if (abl_set_active(f->c, s))
    return FAIL("misc write failed");
  return OKAY("");
}

/* ---------------- lock state, oem ---------------- */

static int cmd_flashing(struct fb *f, const char *arg) {
  int want_unlock;
  if (!strcmp(arg, "get_unlock_ability"))
    return INFO("get_unlock_ability: %d", unlock_ability_allowed(f)) || OKAY("");
  if (!strcmp(arg, "lock_critical") || !strcmp(arg, "unlock_critical"))
    return FAIL("separate critical partition lock is not supported on PS4 removable SSD");
  if (!strcmp(arg, "unlock")) want_unlock = 1;
  else if (!strcmp(arg, "lock")) want_unlock = 0;
  else return FAIL("unknown flashing command %s", arg);

  if (want_unlock == unlocked(f))
    return FAIL("the bootloader is already %s", want_unlock ? "unlocked" : "locked");
  if (ab_is_snapshot_active(&f->c->ctrl))
    return FAIL("lock state change is not allowed while a snapshot update is in progress");
  if (want_unlock) {
    int frp_allowed = 0;
    int fr = abl_frp_unlock_allowed(f->c, &frp_allowed);
    if (fr != ABL_OK || !frp_allowed)
      return FAIL("OEM unlocking is not allowed; enable 'OEM unlocking' in Android Developer Options first");
  } else {
    /* Reject relocking when the installed boot chain cannot satisfy locked AVB. */
    if (abl_verify_slot_locked(f->c, cur_slot(f)) != ABL_OK)
      return FAIL("cannot lock bootloader: active slot %c fails locked AVB verification",
                  'a' + cur_slot(f));
  }
  if (!f->ui || !f->ui->confirm)
    return FAIL("no physical input device at the console to confirm");
  if (INFO("confirm on the PS4 (all user data will be erased)"))
    return -1;
  if (!f->ui->confirm(f->ui->ctx, want_unlock ? "Unlock the bootloader? This erases all user data."
                                              : "Lock the bootloader? This erases all user data."))
    return FAIL("not confirmed at the console");
  if (want_unlock)
    f->c->state.flags |= ABL_FLAG_UNLOCKED;
  else
    f->c->state.flags &= ~ABL_FLAG_UNLOCKED;
  f->c->state.flags |= ABL_FLAG_WIPE_PENDING;
  if (abl_commit_misc(f->c, 0, 0, 1))
    return FAIL("misc write failed");
  abl_diag_record(f->c, want_unlock ? "flashing unlock" : "flashing lock",
                  cur_slot(f), TARGET_BOOTLOADER, ABL_OK);
  abl_commit_diag(f->c);
  return OKAY("");
}

static int cmd_oem(struct fb *f, const char *arg) {
  if (!strcmp(arg, "device-info")) {
    if (INFO("Verity mode: enforcing") ||
        INFO("Device unlocked: %s", unlocked(f) ? "true" : "false") ||
        INFO("Device critical unlocked: false") ||
        INFO("OEM unlock allowed: %s", unlock_ability_allowed(f) ? "true" : "false") ||
        INFO("Active slot: %c", 'a' + cur_slot(f)) ||
        INFO("Snapshot merge status: %s", merge_name(f->c->ctrl.merge_status)) ||
        INFO("Security model: Software AVB (Linux kexec, no hardware RoT)"))
      return -1;
    return OKAY("");
  }
  if (!strcmp(arg, "boot-diagnostics")) {
    if (INFO("boot_count=%u kexec_count=%u last_slot=%d last_err=%d reason=%s",
             f->c->diag.boot_count, f->c->diag.kexec_count, f->c->diag.last_slot,
             f->c->diag.last_error,
             f->c->diag.last_reason[0] ? f->c->diag.last_reason : "none"))
      return -1;
    const char *p = f->c->diag.log;
    while (p && *p) {
      const char *nl = strchr(p, '\n');
      size_t n = nl ? (size_t)(nl - p) : strlen(p);
      if (n > 200) n = 200;
      if (n && INFO("log: %.*s", (int)n, p))
        return -1;
      p = nl ? nl + 1 : NULL;
    }
    return OKAY("");
  }
  if (!strncmp(arg, "vram ", 5) || !strncmp(arg, "cmdline", 7)) {
    if (!unlocked(f))
      return locked_refusal(f, "Changing ps4-abl settings");
    if (!strncmp(arg, "vram ", 5)) {
      unsigned long mb = strtoul(arg + 5, NULL, 10);
      if (mb < 256 || mb > 4096 || (mb & (mb - 1)))
        return FAIL("vram must be a power of two from 256 to 4096 MiB");
      f->c->state.vram_mb = (uint32_t)mb;
    } else {
      const char *t = arg[7] == ' ' ? arg + 8 : arg + 7;
      if (strlen(t) >= ABL_EXTRA_CMDLINE)
        return FAIL("cmdline longer than %d bytes", ABL_EXTRA_CMDLINE - 1);
      snprintf(f->c->state.extra_cmdline, ABL_EXTRA_CMDLINE, "%s", t);
    }
    return abl_commit_misc(f->c, 0, 0, 1) ? FAIL("misc write failed") : OKAY("");
  }
  if (!strncmp(arg, "channel ", 8)) {
    /* Unlocked: any image starts, and locking again erases the user data. */
    uint32_t channel = abl_channel_from_name(arg + 8);
    if (!unlocked(f))
      return locked_refusal(f, "Changing the channel");
    if (!channel)
      return FAIL("channel must be stable, beta or dev");
    f->c->state.channel = channel;
    f->c->state.next_channel = ABL_CHANNEL_NONE;
    memset(f->c->state.rollback, 0, sizeof f->c->state.rollback);
    return abl_commit_misc(f->c, 0, 0, 1) ? FAIL("misc write failed") : OKAY("");
  }
  return FAIL("unknown oem command");
}

/* ---------------- session ---------------- */

enum fb_exit fb_serve_ex(struct abl_ctx *c, const struct fb_io *io,
                         const struct fb_ui *ui, struct fb_result *out) {
  struct fb *f = calloc(1, sizeof *f);
  enum fb_exit ex = FB_EXIT_DISCONNECT;
  uint8_t hs[4];

  if (out)
    memset(out, 0, sizeof *out);
  if (!f)
    return FB_EXIT_DISCONNECT;
  f->c = c;
  f->io = io;
  f->ui = ui;
  if (io->read(io->ctx, hs, 4) || memcmp(hs, "FB", 2) || hs[2] < '0' ||
      hs[2] > '9' || hs[3] < '0' || hs[3] > '9' || (hs[2] == '0' && hs[3] == '0') ||
      io->write(io->ctx, "FB01", 4))
    goto out;

  while (recv_cmd(f) == 0) {
    const char *cmd = (const char *)f->pkt;
    int r = 0;
    abl_log("fastboot: %s", strncmp(cmd, "oem cmdline", 11) ? cmd : "oem cmdline ...");
    if (!strncmp(cmd, "getvar:", 7)) r = cmd_getvar(f, cmd + 7);
    else if (!strncmp(cmd, "download:", 9)) r = cmd_download(f, cmd + 9);
    else if (!strncmp(cmd, "flash:", 6)) r = cmd_flash(f, cmd + 6);
    else if (!strncmp(cmd, "erase:", 6)) r = cmd_erase(f, cmd + 6);
    else if (!strncmp(cmd, "set_active:", 11)) r = cmd_set_active(f, cmd + 11);
    else if (!strncmp(cmd, "flashing ", 9)) r = cmd_flashing(f, cmd + 9);
    else if (!strncmp(cmd, "oem ", 4)) r = cmd_oem(f, cmd + 4);
    else if (!strcmp(cmd, "boot")) {
      struct boot_img bi;
      if (!unlocked(f)) {
        r = locked_refusal(f, "Booting an image");
      } else if (abl_wipe_owed(f->c)) {
        r = FAIL("the lock state changed: run 'fastboot reboot' to erase the user data first");
      } else if (!f->dl || !f->dl_size) {
        r = FAIL("no image downloaded");
      } else if (!out) {
        r = FAIL("boot command unsupported in this host environment");
      } else if (boot_img_parse(f->dl, f->dl_size, f->dl_size, &bi) != ABL_OK || !bi.kernel.size) {
        r = FAIL("downloaded image is not a valid Android boot image");
      } else {
        out->boot_img = f->dl;
        out->boot_img_size = f->dl_size;
        f->dl = NULL;
        f->dl_size = 0;
        OKAY("");
        ex = FB_EXIT_BOOT_MEM;
        break;
      }
    }
    else if (!strcmp(cmd, "reboot") || !strcmp(cmd, "continue")) { OKAY(""); ex = FB_EXIT_CONTINUE; break; }
    else if (!strcmp(cmd, "reboot-bootloader")) { OKAY(""); ex = FB_EXIT_BOOTLOADER; break; }
    else if (!strcmp(cmd, "reboot-recovery")) { OKAY(""); ex = FB_EXIT_RECOVERY; break; }
    else if (!strcmp(cmd, "reboot-fastboot")) { OKAY(""); ex = FB_EXIT_FASTBOOTD; break; }
    else if (!strcmp(cmd, "reboot-rescue")) { OKAY(""); ex = FB_EXIT_RESCUE; break; }
    else if (!strcmp(cmd, "powerdown")) { OKAY(""); ex = FB_EXIT_POWEROFF; break; }
    else r = FAIL("unknown command");
    if (r)
      break;
  }
out:
  free(f->dl);
  free(f);
  return ex;
}

enum fb_exit fb_serve(struct abl_ctx *c, const struct fb_io *io,
                      const struct fb_ui *ui) {
  return fb_serve_ex(c, io, ui, NULL);
}
