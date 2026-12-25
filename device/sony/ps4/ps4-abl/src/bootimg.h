/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Android boot image v3/v4 and vendor_boot v3/v4 (system/tools/mkbootimg
 * include/bootimg/bootimg.h).
 *
 * boot v3/v4 (page size fixed at 4096):
 *   0 "ANDROID!", 8 kernel_size, 12 ramdisk_size, 16 os_version,
 *   20 header_size, 24 reserved[4], 40 header_version,
 *   44 cmdline[1536], v4: 1580 signature_size.
 *   Layout: header page | kernel | ramdisk | signature (each page aligned).
 * vendor_boot v3/v4:
 *   0 "VNDRBOOT", 8 header_version, 12 page_size, 16 kernel_addr,
 *   20 ramdisk_addr, 24 vendor_ramdisk_size, 28 cmdline[2048],
 *   2076 tags_addr, 2080 name[16], 2096 header_size, 2100 dtb_size,
 *   2104 dtb_addr (u64); v4: 2112 table_size, 2116 entry_num,
 *   2120 entry_size, 2124 bootconfig_size.
 *   Layout: header | vendor ramdisks | dtb | ramdisk table | bootconfig.
 */
#ifndef ABL_BOOTIMG_H
#define ABL_BOOTIMG_H

#include "abl.h"

#define BOOT_PAGE 4096u
#define BOOT_HDR_V3_SIZE 1580u
#define BOOT_HDR_V4_SIZE 1584u
#define BOOT_CMDLINE_SIZE 1536u
#define VBOOT_HDR_V3_SIZE 2112u
#define VBOOT_HDR_V4_SIZE 2128u
#define VBOOT_CMDLINE_SIZE 2048u
#define VBOOT_TABLE_ENTRY_MIN 108u /* size, offset, type, name[32], board_id[16] */
#define VBOOT_MAX_RAMDISKS 16

/* A section inside the image: byte offset from the image start and size. */
struct img_span {
  uint64_t off;
  uint32_t size;
};

struct boot_img {
  unsigned version;
  struct img_span kernel, ramdisk, signature;
  char cmdline[BOOT_CMDLINE_SIZE + 1];
  uint32_t os_version;
};

struct vendor_ramdisk {
  struct img_span span; /* absolute offset in the image */
  uint32_t type;        /* VENDOR_RAMDISK_TYPE_* : 1 platform, 2 recovery, 3 dlkm */
  char name[33];
};

struct vendor_boot_img {
  unsigned version;
  uint32_t page_size;
  struct img_span ramdisks; /* the whole vendor ramdisk section */
  struct img_span dtb, bootconfig;
  struct vendor_ramdisk rd[VBOOT_MAX_RAMDISKS];
  unsigned rd_count; /* 0 on v3: then `ramdisks` is one ramdisk */
  char cmdline[VBOOT_CMDLINE_SIZE + 1];
};

/*
 * Parse a header page read from the start of a partition of `part_size`
 * bytes. Every span is checked to lie inside the partition.
 */
int boot_img_parse(const uint8_t *hdr, size_t hdr_len, uint64_t part_size,
                   struct boot_img *b);
int vendor_boot_parse_header(const uint8_t *hdr, size_t hdr_len,
                             uint64_t part_size, struct vendor_boot_img *v);
/* Parse the v4 ramdisk table (bytes read from v->table span). */
int vendor_boot_parse_table(struct vendor_boot_img *v, const uint8_t *table,
                            size_t len, uint32_t entry_num, uint32_t entry_size);
/* Where the v4 ramdisk table lives (needed before reading it). */
int vendor_boot_table_span(const uint8_t *hdr, const struct vendor_boot_img *v,
                           struct img_span *table, uint32_t *entry_num,
                           uint32_t *entry_size);

#endif
