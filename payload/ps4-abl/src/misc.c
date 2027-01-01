/* SPDX-License-Identifier: BSD-2-Clause */
#include <string.h>

#include "misc.h"

static void copy_field(char *dst, const uint8_t *src, size_t n) {
  memcpy(dst, src, n);
  dst[n] = 0;
}

int misc_read_bcb(const uint8_t misc[MISC_BCB_SIZE], struct bcb *b) {
  copy_field(b->command, misc, 32);
  copy_field(b->status, misc + 32, 32);
  copy_field(b->recovery, misc + 64, 768);
  return ABL_OK;
}

void misc_clear_command(uint8_t misc[MISC_BCB_SIZE]) { memset(misc, 0, 32); }

void abl_state_default(struct abl_state *st) {
  memset(st, 0, sizeof *st);
  st->vram_mb = ABL_DEFAULT_VRAM_MB;
}

static const char *const channel_names[ABL_CHANNELS] = {"none", "stable", "beta", "dev"};

const char *abl_channel_name(uint32_t channel) {
  return channel < ABL_CHANNELS ? channel_names[channel] : "unknown";
}

uint32_t abl_channel_from_name(const char *name) {
  for (uint32_t i = ABL_CHANNEL_NONE + 1; i < ABL_CHANNELS; i++)
    if (!strcmp(name, channel_names[i]))
      return i;
  return ABL_CHANNEL_NONE;
}

int abl_state_decode(const uint8_t raw[MISC_STATE_SIZE], struct abl_state *st) {
  abl_state_default(st);
  if (abl_le32(raw) != ABL_STATE_MAGIC || abl_le32(raw + 4) != ABL_STATE_VERSION ||
      abl_crc32(0, raw, MISC_STATE_SIZE - 4) != abl_le32(raw + MISC_STATE_SIZE - 4))
    return ABL_EFORMAT;
  st->flags = abl_le32(raw + 8);
  st->vram_mb = abl_le32(raw + 12);
  for (int i = 0; i < ABL_ROLLBACK_SLOTS; i++)
    st->rollback[i] = abl_le64(raw + 16 + 8 * i);
  memcpy(st->extra_cmdline, raw + 272, ABL_EXTRA_CMDLINE);
  st->extra_cmdline[ABL_EXTRA_CMDLINE - 1] = 0;
  st->channel = abl_le32(raw + 496);
  st->next_channel = abl_le32(raw + 500);
  if (st->channel >= ABL_CHANNELS || st->next_channel >= ABL_CHANNELS) {
    abl_state_default(st);
    return ABL_EFORMAT;
  }
  return ABL_OK;
}

void abl_state_encode(const struct abl_state *st, uint8_t raw[MISC_STATE_SIZE]) {
  memset(raw, 0, MISC_STATE_SIZE);
  abl_put_le32(raw, ABL_STATE_MAGIC);
  abl_put_le32(raw + 4, ABL_STATE_VERSION);
  abl_put_le32(raw + 8, st->flags);
  abl_put_le32(raw + 12, st->vram_mb);
  for (int i = 0; i < ABL_ROLLBACK_SLOTS; i++) {
    abl_put_le32(raw + 16 + 8 * i, (uint32_t)st->rollback[i]);
    abl_put_le32(raw + 20 + 8 * i, (uint32_t)(st->rollback[i] >> 32));
  }
  size_t n = abl_strnlen(st->extra_cmdline, ABL_EXTRA_CMDLINE - 1);
  memcpy(raw + 272, st->extra_cmdline, n);
  abl_put_le32(raw + 496, st->channel);
  abl_put_le32(raw + 500, st->next_channel);
  abl_put_le32(raw + MISC_STATE_SIZE - 4, abl_crc32(0, raw, MISC_STATE_SIZE - 4));
}

int abl_diag_decode(const uint8_t raw[MISC_DIAG_SIZE], struct abl_diag *dg) {
  memset(dg, 0, sizeof *dg);
  if (abl_le32(raw) != ABL_DIAG_MAGIC || abl_le32(raw + 4) != ABL_DIAG_VERSION ||
      abl_crc32(0, raw, MISC_DIAG_SIZE - 4) != abl_le32(raw + MISC_DIAG_SIZE - 4))
    return ABL_EFORMAT;
  dg->boot_count = abl_le32(raw + 8);
  dg->kexec_count = abl_le32(raw + 12);
  dg->last_target = abl_le32(raw + 16);
  dg->last_slot = (int32_t)abl_le32(raw + 20);
  dg->last_error = (int32_t)abl_le32(raw + 24);
  memcpy(dg->last_reason, raw + 32, sizeof dg->last_reason - 1);
  dg->last_reason[sizeof dg->last_reason - 1] = 0;
  uint32_t log_len = abl_le32(raw + 252);
  if (log_len >= sizeof dg->log)
    log_len = (uint32_t)(sizeof dg->log - 1);
  memcpy(dg->log, raw + 256, log_len);
  dg->log[log_len] = 0;
  return ABL_OK;
}

void abl_diag_encode(const struct abl_diag *dg, uint8_t raw[MISC_DIAG_SIZE]) {
  memset(raw, 0, MISC_DIAG_SIZE);
  abl_put_le32(raw, ABL_DIAG_MAGIC);
  abl_put_le32(raw + 4, ABL_DIAG_VERSION);
  abl_put_le32(raw + 8, dg->boot_count);
  abl_put_le32(raw + 12, dg->kexec_count);
  abl_put_le32(raw + 16, dg->last_target);
  abl_put_le32(raw + 20, (uint32_t)dg->last_slot);
  abl_put_le32(raw + 24, (uint32_t)dg->last_error);
  size_t rlen = abl_strnlen(dg->last_reason, sizeof dg->last_reason - 1);
  memcpy(raw + 32, dg->last_reason, rlen);
  size_t llen = abl_strnlen(dg->log, sizeof dg->log - 1);
  abl_put_le32(raw + 252, (uint32_t)llen);
  memcpy(raw + 256, dg->log, llen);
  abl_put_le32(raw + MISC_DIAG_SIZE - 4, abl_crc32(0, raw, MISC_DIAG_SIZE - 4));
}

void abl_diag_append(struct abl_diag *dg, const char *line) {
  if (!line || !line[0])
    return;
  size_t cap = sizeof dg->log - 1;
  size_t cur = abl_strnlen(dg->log, cap);
  size_t add = strlen(line);
  int need_nl = (add == 0 || line[add - 1] != '\n') ? 1 : 0;
  size_t total = add + (size_t)need_nl;
  if (total >= cap) {
    /* Keep the tail of an oversized line. */
    const char *src = line + (add - (cap - (size_t)need_nl));
    size_t n = cap - (size_t)need_nl;
    memcpy(dg->log, src, n);
    if (need_nl)
      dg->log[n++] = '\n';
    dg->log[n] = 0;
    return;
  }
  if (cur + total > cap) {
    size_t drop = (cur + total) - cap;
    /* Advance to the next newline boundary if possible for clean lines. */
    const char *nl = memchr(dg->log + drop, '\n', cur - drop);
    if (nl)
      drop = (size_t)((nl + 1) - dg->log);
    if (drop < cur) {
      memmove(dg->log, dg->log + drop, cur - drop);
      cur -= drop;
    } else {
      cur = 0;
    }
  }
  memcpy(dg->log + cur, line, add);
  cur += add;
  if (need_nl)
    dg->log[cur++] = '\n';
  dg->log[cur] = 0;
}

int ab_ctrl_decode(const uint8_t raw[MISC_CTRL_SIZE], struct ab_ctrl *c) {
  memset(c, 0, sizeof *c);
  memcpy(c->raw, raw, MISC_CTRL_SIZE);
  if (abl_le32(raw + 4) != ABL_BOOT_CTRL_MAGIC)
    return ABL_EFORMAT;
  if (abl_crc32(0, raw, 28) != abl_le32(raw + 28))
    return ABL_EFORMAT;
  c->version = raw[8];
  if (c->version != ABL_BOOT_CTRL_VERSION)
    return ABL_EFORMAT;

  unsigned bits = raw[9] | (raw[10] << 8);
  c->nb_slot = bits & 7;
  c->recovery_tries_remaining = (bits >> 3) & 7;
  c->merge_status = (bits >> 6) & 7;
  if (c->nb_slot == 0 || c->nb_slot > AB_MAX_SLOTS)
    return ABL_EFORMAT;

  memcpy(c->slot_suffix, raw, 4);
  c->slot_suffix[3] = 0;
  for (int i = 0; i < AB_MAX_SLOTS; i++) {
    const uint8_t *s = raw + 12 + 2 * i;
    c->slot[i].priority = s[0] & 0xf;
    c->slot[i].tries_remaining = (s[0] >> 4) & 7;
    c->slot[i].successful_boot = s[0] >> 7;
    c->slot[i].verity_corrupted = s[1] & 1;
  }
  return ABL_OK;
}

void ab_ctrl_encode(const struct ab_ctrl *c, uint8_t raw[MISC_CTRL_SIZE]) {
  memcpy(raw, c->raw, MISC_CTRL_SIZE);
  memcpy(raw, c->slot_suffix, 4);
  raw[3] = 0;
  abl_put_le32(raw + 4, ABL_BOOT_CTRL_MAGIC);
  raw[8] = ABL_BOOT_CTRL_VERSION;

  unsigned bits = (c->nb_slot & 7) | ((c->recovery_tries_remaining & 7) << 3) |
                  ((c->merge_status & 7) << 6);
  raw[9] = (uint8_t)bits;
  raw[10] = (uint8_t)((raw[10] & ~1u) | ((bits >> 8) & 1));
  for (int i = 0; i < AB_MAX_SLOTS; i++) {
    uint8_t *s = raw + 12 + 2 * i;
    s[0] = (uint8_t)((c->slot[i].priority & 0xf) |
                     ((c->slot[i].tries_remaining & 7) << 4) |
                     ((c->slot[i].successful_boot & 1) << 7));
    s[1] = (uint8_t)((s[1] & ~1u) | (c->slot[i].verity_corrupted & 1));
  }
  abl_put_le32(raw + 28, abl_crc32(0, raw, 28));
}

void ab_ctrl_init(struct ab_ctrl *c, unsigned nb_slot, int current) {
  memset(c, 0, sizeof *c);
  if (nb_slot == 0 || nb_slot > AB_MAX_SLOTS)
    nb_slot = 2;
  c->version = ABL_BOOT_CTRL_VERSION;
  c->nb_slot = nb_slot;
  memcpy(c->slot_suffix, ab_suffix(current >= 0 ? current : 0), 3);
  for (unsigned i = 0; i < nb_slot; i++) {
    c->slot[i].priority = AB_DEFAULT_PRIORITY;
    c->slot[i].tries_remaining = AB_DEFAULT_TRIES;
    c->slot[i].successful_boot = (int)i == current;
  }
}

static int bootable(const struct ab_slot *s) {
  return s->priority > 0 && (s->successful_boot || s->tries_remaining > 0);
}

static int active_slot(const struct ab_ctrl *c) {
  int best = -1;
  for (unsigned i = 0; i < c->nb_slot; i++)
    if (best < 0 || c->slot[i].priority > c->slot[best].priority)
      best = (int)i;
  return best < 0 ? 0 : best;
}

void ab_mark_unbootable(struct ab_ctrl *c, int slot) {
  if (slot < 0 || (unsigned)slot >= c->nb_slot)
    return;
  c->slot[slot].priority = 0;
  c->slot[slot].tries_remaining = 0;
  c->slot[slot].successful_boot = 0;
}

int ab_choose(struct ab_ctrl *c, const struct bcb *b, struct boot_choice *out) {
  memset(out, 0, sizeof *out);

  if (!strcmp(b->command, "bootonce-bootloader")) {
    out->target = TARGET_BOOTLOADER;
    out->slot = active_slot(c);
    out->reason = "bootloader";
    return ABL_OK;
  }
  if (!strcmp(b->command, "boot-fastboot")) {
    out->target = TARGET_RECOVERY;
    out->slot = active_slot(c);
    out->reason = "fastboot";
    return ABL_OK;
  }
  if (!strcmp(b->command, "boot-rescue")) {
    out->target = TARGET_RECOVERY;
    out->slot = active_slot(c);
    out->reason = "rescue";
    return ABL_OK;
  }
  if (!strcmp(b->command, "boot-recovery")) {
    out->target = TARGET_RECOVERY;
    out->slot = active_slot(c);
    if (strstr(b->recovery, "--fastboot"))
      out->reason = "fastboot";
    else if (strstr(b->recovery, "--rescue"))
      out->reason = "rescue";
    else if (strstr(b->recovery, "--sideload"))
      out->reason = "sideload";
    else if (strstr(b->recovery, "--wipe_data"))
      out->reason = "wipe_data";
    else if (strstr(b->recovery, "--update_package"))
      out->reason = "ota";
    else
      out->reason = "recovery";
    return ABL_OK;
  }

  for (;;) {
    int best = -1;
    for (unsigned i = 0; i < c->nb_slot; i++)
      if (bootable(&c->slot[i]) &&
          (best < 0 || c->slot[i].priority > c->slot[best].priority))
        best = (int)i;
    if (best < 0)
      break;

    struct ab_slot *s = &c->slot[best];
    if (!s->successful_boot) {
      s->tries_remaining--;
      out->ctrl_changed = 1;
    }
    if (memcmp(c->slot_suffix, ab_suffix(best), 3)) {
      memcpy(c->slot_suffix, ab_suffix(best), 3);
      out->ctrl_changed = 1;
    }
    out->target = TARGET_NORMAL;
    out->slot = best;
    if (!strcmp(b->command, "boot-quiescent"))
      out->reason = "quiescent";
    else
      out->reason = "reboot";
    return ABL_OK;
  }

  /* Every slot used up its tries without a successful boot. */
  for (unsigned i = 0; i < c->nb_slot; i++)
    if (c->slot[i].priority && !c->slot[i].successful_boot &&
        !c->slot[i].tries_remaining) {
      c->slot[i].priority = 0;
      out->ctrl_changed = 1;
    }
  out->target = TARGET_RECOVERY;
  out->slot = active_slot(c);
  out->reason = "no_bootable_slot";
  return ABL_ENOSLOT;
}
