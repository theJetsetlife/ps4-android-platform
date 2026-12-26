/* SPDX-License-Identifier: BSD-2-Clause */
#include <string.h>

#include "bootimg.h"

static void copy_str(char *dst, const uint8_t *src, size_t n) {
  size_t i = 0;
  while (i < n && src[i]) {
    dst[i] = (char)src[i];
    i++;
  }
  dst[i] = 0;
}

static int span(struct img_span *s, uint64_t off, uint32_t size,
                uint64_t part_size) {
  s->off = off;
  s->size = size;
  return abl_fits(off, size, part_size) ? ABL_OK : ABL_EFORMAT;
}

int boot_img_parse(const uint8_t *h, size_t len, uint64_t part_size,
                   struct boot_img *b) {
  memset(b, 0, sizeof *b);
  if (len < BOOT_HDR_V4_SIZE || memcmp(h, "ANDROID!", 8))
    return ABL_EFORMAT;
  b->version = abl_le32(h + 40);
  if (b->version != 3 && b->version != 4)
    return ABL_EFORMAT; /* v0-v2 carry a page size; not built for the PS4 */

  uint32_t hsize = abl_le32(h + 20);
  if (hsize != (b->version == 4 ? BOOT_HDR_V4_SIZE : BOOT_HDR_V3_SIZE))
    return ABL_EFORMAT;

  uint32_t ks = abl_le32(h + 8), rs = abl_le32(h + 12);
  uint32_t ss = b->version == 4 ? abl_le32(h + 1580) : 0;
  uint64_t off = BOOT_PAGE;
  if (span(&b->kernel, off, ks, part_size))
    return ABL_EFORMAT;
  off += abl_align_up(ks, BOOT_PAGE);
  if (span(&b->ramdisk, off, rs, part_size))
    return ABL_EFORMAT;
  off += abl_align_up(rs, BOOT_PAGE);
  if (span(&b->signature, off, ss, part_size))
    return ABL_EFORMAT;

  b->os_version = abl_le32(h + 16);
  copy_str(b->cmdline, h + 44, BOOT_CMDLINE_SIZE);
  return ABL_OK;
}

int vendor_boot_parse_header(const uint8_t *h, size_t len, uint64_t part_size,
                             struct vendor_boot_img *v) {
  memset(v, 0, sizeof *v);
  if (len < VBOOT_HDR_V4_SIZE || memcmp(h, "VNDRBOOT", 8))
    return ABL_EFORMAT;
  v->version = abl_le32(h + 8);
  if (v->version != 3 && v->version != 4)
    return ABL_EFORMAT;
  v->page_size = abl_le32(h + 12);
  uint32_t ps = v->page_size;
  if (ps < 2048 || ps > 65536 || (ps & (ps - 1)))
    return ABL_EFORMAT;
  uint32_t hsize = abl_le32(h + 2096);
  if (hsize != (v->version == 4 ? VBOOT_HDR_V4_SIZE : VBOOT_HDR_V3_SIZE))
    return ABL_EFORMAT;

  uint64_t off = abl_align_up(hsize, ps);
  if (span(&v->ramdisks, off, abl_le32(h + 24), part_size))
    return ABL_EFORMAT;
  off += abl_align_up(v->ramdisks.size, ps);
  if (span(&v->dtb, off, abl_le32(h + 2100), part_size))
    return ABL_EFORMAT;
  off += abl_align_up(v->dtb.size, ps);
  if (v->version == 4) {
    off += abl_align_up(abl_le32(h + 2112), ps); /* ramdisk table */
    if (span(&v->bootconfig, off, abl_le32(h + 2124), part_size))
      return ABL_EFORMAT;
  }
  copy_str(v->cmdline, h + 28, VBOOT_CMDLINE_SIZE);
  return ABL_OK;
}

int vendor_boot_table_span(const uint8_t *h, const struct vendor_boot_img *v,
                           struct img_span *t, uint32_t *num, uint32_t *esz) {
  if (v->version != 4)
    return ABL_ENOENT;
  uint32_t ps = v->page_size;
  t->off = v->dtb.off + abl_align_up(v->dtb.size, ps);
  t->size = abl_le32(h + 2112);
  *num = abl_le32(h + 2116);
  *esz = abl_le32(h + 2120);
  if (*esz < VBOOT_TABLE_ENTRY_MIN || *num > VBOOT_MAX_RAMDISKS ||
      (uint64_t)*num * *esz > t->size)
    return ABL_EFORMAT;
  return ABL_OK;
}

int vendor_boot_parse_table(struct vendor_boot_img *v, const uint8_t *t,
                            size_t len, uint32_t num, uint32_t esz) {
  if ((uint64_t)num * esz > len || num > VBOOT_MAX_RAMDISKS)
    return ABL_EFORMAT;
  v->rd_count = 0;
  for (uint32_t i = 0; i < num; i++) {
    const uint8_t *e = t + (size_t)i * esz;
    struct vendor_ramdisk *r = &v->rd[v->rd_count];
    uint32_t size = abl_le32(e), off = abl_le32(e + 4);
    /* Offsets are relative to the vendor ramdisk section. */
    if (!abl_fits(off, size, v->ramdisks.size))
      return ABL_EFORMAT;
    r->span.off = v->ramdisks.off + off;
    r->span.size = size;
    r->type = abl_le32(e + 8);
    copy_str(r->name, e + 12, 32);
    v->rd_count++;
  }
  return ABL_OK;
}
