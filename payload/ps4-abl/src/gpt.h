/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef ABL_GPT_H
#define ABL_GPT_H

#include "abl.h"

#define GPT_MAX_PARTS 128
#define GPT_NAME_MAX 36 /* UTF-16 code units in an entry; stored here as ASCII */

struct gpt_part {
  char name[GPT_NAME_MAX + 1];
  uint8_t type_guid[16];
  uint8_t part_guid[16];
  uint64_t first_lba, last_lba; /* inclusive */
  uint64_t attrs;
  unsigned index; /* 1-based GPT entry number (FreeBSD daNpI, Linux sdXI) */
};

struct gpt {
  struct gpt_part part[GPT_MAX_PARTS];
  unsigned count;
  int used_backup; /* 1 if the primary header or its entries were bad */
};

/*
 * Read and check the GPT (header CRC, entry-array CRC, LBA ranges). Falls back
 * to the backup header at the last LBA. Names with non-ASCII characters are
 * kept with '?' in their place.
 */
int gpt_read(const struct abl_disk *d, struct gpt *g);

/* Partition by exact name, or NULL. */
const struct gpt_part *gpt_find(const struct gpt *g, const char *name);

/* Byte offset and size of a partition. */
static inline uint64_t gpt_offset(const struct abl_disk *d,
                                  const struct gpt_part *p) {
  return p->first_lba * d->sector_size;
}
static inline uint64_t gpt_size(const struct abl_disk *d,
                                const struct gpt_part *p) {
  return (p->last_lba - p->first_lba + 1) * d->sector_size;
}

#endif
