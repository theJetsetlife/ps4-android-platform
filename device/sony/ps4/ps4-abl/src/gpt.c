/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * GUID Partition Table reader (UEFI 2.x, chapter 5.3).
 *
 * Header at LBA 1 (primary) or the last LBA (backup):
 *   0 "EFI PART", 8 revision, 12 header size, 16 header CRC32,
 *   24 my LBA, 32 alternate LBA, 40 first usable, 48 last usable,
 *   56 disk GUID, 72 entries LBA, 80 entry count, 84 entry size,
 *   88 entry-array CRC32.
 * Entry: 0 type GUID, 16 unique GUID, 32 first LBA, 40 last LBA,
 *   48 attributes, 56 name (72 bytes UTF-16LE).
 */
#include <string.h>

#include "gpt.h"

#define HDR_MIN 92
#define ENTRY_MIN 128
#define MAX_ENTRY_BYTES (GPT_MAX_PARTS * 512u)

static uint8_t entry_buf[MAX_ENTRY_BYTES];

static int is_zero(const uint8_t *p, size_t n) {
  while (n--)
    if (*p++)
      return 0;
  return 1;
}

static int read_one(const struct abl_disk *d, uint64_t hdr_lba, uint64_t lbas,
                    struct gpt *g) {
  uint8_t hdr[512];
  uint32_t ss = d->sector_size;

  if (ss < 512 || ss > 4096 || (ss & (ss - 1)))
    return ABL_EFORMAT; /* only the first 512 bytes of the header LBA are read */
  if (d->read(d->ctx, hdr_lba * ss, hdr, sizeof hdr))
    return ABL_EIO;
  if (memcmp(hdr, "EFI PART", 8))
    return ABL_EFORMAT;

  uint32_t hsize = abl_le32(hdr + 12);
  if (hsize < HDR_MIN || hsize > sizeof hdr)
    return ABL_EFORMAT;
  uint32_t want = abl_le32(hdr + 16);
  memset(hdr + 16, 0, 4);
  if (abl_crc32(0, hdr, hsize) != want) {
    abl_log("gpt: header CRC mismatch at LBA %llu",
            (unsigned long long)hdr_lba);
    return ABL_EFORMAT;
  }
  if (abl_le64(hdr + 24) != hdr_lba)
    return ABL_EFORMAT;

  uint64_t first_use = abl_le64(hdr + 40), last_use = abl_le64(hdr + 48);
  uint64_t ent_lba = abl_le64(hdr + 72);
  uint32_t n = abl_le32(hdr + 80), esz = abl_le32(hdr + 84);
  if (first_use > last_use || last_use >= lbas)
    return ABL_EFORMAT;
  if (esz < ENTRY_MIN || esz > 512 || esz % 8 || n == 0 ||
      (uint64_t)n * esz > MAX_ENTRY_BYTES || ent_lba >= lbas)
    return ABL_EFORMAT;

  size_t bytes = (size_t)n * esz;
  if (!abl_fits(ent_lba * ss, bytes, d->size))
    return ABL_EFORMAT;
  if (d->read(d->ctx, ent_lba * ss, entry_buf, bytes))
    return ABL_EIO;
  if (abl_crc32(0, entry_buf, bytes) != abl_le32(hdr + 88)) {
    abl_log("gpt: entry array CRC mismatch");
    return ABL_EFORMAT;
  }

  g->count = 0;
  for (uint32_t i = 0; i < n && g->count < GPT_MAX_PARTS; i++) {
    const uint8_t *e = entry_buf + (size_t)i * esz;
    if (is_zero(e, 16))
      continue; /* unused entry */
    struct gpt_part *p = &g->part[g->count];
    p->index = i + 1;
    memcpy(p->type_guid, e, 16);
    memcpy(p->part_guid, e + 16, 16);
    p->first_lba = abl_le64(e + 32);
    p->last_lba = abl_le64(e + 40);
    p->attrs = abl_le64(e + 48);
    if (p->first_lba < first_use || p->last_lba > last_use ||
        p->first_lba > p->last_lba)
      return ABL_EFORMAT;
    for (int c = 0; c < GPT_NAME_MAX; c++) {
      uint16_t u = abl_le16(e + 56 + 2 * c);
      p->name[c] = u == 0 ? 0 : (u < 0x80 ? (char)u : '?');
      if (!u)
        break;
    }
    p->name[GPT_NAME_MAX] = 0;
    g->count++;
  }
  return ABL_OK;
}

int gpt_read(const struct abl_disk *d, struct gpt *g) {
  uint64_t lbas = d->size / d->sector_size;
  int r;

  memset(g, 0, sizeof *g);
  if (lbas < 4)
    return ABL_EFORMAT;
  r = read_one(d, 1, lbas, g);
  if (r == ABL_OK)
    return ABL_OK;
  abl_log("gpt: primary unusable (%s), trying backup", abl_strerror(r));
  r = read_one(d, lbas - 1, lbas, g);
  if (r == ABL_OK)
    g->used_backup = 1;
  return r;
}

const struct gpt_part *gpt_find(const struct gpt *g, const char *name) {
  for (unsigned i = 0; i < g->count; i++)
    if (!strcmp(g->part[i].name, name))
      return &g->part[i];
  return NULL;
}
