/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Linux bootconfig appended to the initrd
 * (Documentation/admin-guide/bootconfig.rst):
 *
 *   [initrd][text + NUL padding][size le32][checksum le32]["#BOOTCONFIG\n"]
 *
 * The padding (at least one NUL) puts the size word on a 4-byte boundary of
 * the whole initrd. size = padded text length; checksum = 32-bit sum of the
 * padded text bytes. The kernel reads it only with "bootconfig" on the
 * command line (CONFIG_BOOT_CONFIG=y, _FORCE not set in our kernel).
 *
 * The kernel rejects a key assigned twice ("Value is redefined"), so entries
 * are kept as a table and a later set() of the same key replaces the value.
 */
#ifndef ABL_BOOTCONFIG_H
#define ABL_BOOTCONFIG_H

#include "abl.h"

#define BOOTCONFIG_MAGIC "#BOOTCONFIG\n"
#define BOOTCONFIG_MAGIC_LEN 12
#define BOOTCONFIG_MAX 32768 /* kernel XBC_DATA_MAX */
#define BOOTCONFIG_KEY_MAX 96
#define BOOTCONFIG_VAL_MAX 384
#define BOOTCONFIG_ENTRIES 128

struct bootconfig {
  struct {
    char key[BOOTCONFIG_KEY_MAX];
    char val[BOOTCONFIG_VAL_MAX];
  } e[BOOTCONFIG_ENTRIES];
  unsigned n;
  int overflow;
};

void bootconfig_init(struct bootconfig *bc);
/* key = value; a key that exists is replaced. Rejects '"' or newline in the
 * value and anything but [A-Za-z0-9._-] in the key. */
int bootconfig_set(struct bootconfig *bc, const char *key, const char *value);
const char *bootconfig_get(const struct bootconfig *bc, const char *key);
void bootconfig_del(struct bootconfig *bc, const char *key);
/*
 * Merge vendor_boot's bootconfig section: one `key = value` (or key=value,
 * value optionally double-quoted) per line, '#' comments. Other syntax
 * (blocks, arrays, +=) is rejected with ABL_EFORMAT rather than guessed at.
 */
int bootconfig_merge_text(struct bootconfig *bc, const char *text, size_t len);
/*
 * Write the trailer after `used` bytes of `buf` (capacity `cap`).
 * Returns the new total length, or 0 when it does not fit or overflowed.
 */
size_t bootconfig_append(const struct bootconfig *bc, uint8_t *buf,
                         size_t used, size_t cap);

#endif
