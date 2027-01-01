/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Which vbmeta keys a build accepts. Loads slot _a from a disk image with the
 * PS4 layout and reports what a locked console does with it.
 *
 * usage: keys_test DISK boot.img init_boot.img vbmeta.img green|refused
 */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/boot.h"

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

static int f_read(void *ctx, uint64_t off, void *buf, size_t len) {
  return fseeko(ctx, (off_t)off, SEEK_SET) || fread(buf, 1, len, ctx) != len;
}
static int f_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  return fseeko(ctx, (off_t)off, SEEK_SET) || fwrite(buf, 1, len, ctx) != len || fflush(ctx);
}
static void log_stderr(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
  va_end(ap);
}
static struct abl_ctx ctx;
static int put(const char *part, const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return 1;
  fseek(f, 0, SEEK_END);
  size_t n = (size_t)ftell(f);
  rewind(f);
  uint8_t *b = malloc(n);
  int bad = !b || fread(b, 1, n, f) != n || abl_part_write(&ctx, part, 0, b, n) != ABL_OK;
  free(b);
  fclose(f);
  return bad;
}

int main(int argc, char **argv) {
  if (argc != 6) return 2;
  static struct abl_facts facts = {.model = "CUH-7015B", .southbridge = "belize", .fw_version = 900};
  FILE *f = fopen(argv[1], "r+b");
  if (!f) return 2;
  struct abl_disk disk = {f, 128ull << 30, 512, f_read, f_write};
  abl_log = log_stderr;
  if (abl_open(&ctx, &disk, abl_trusted_keys, abl_trusted_key_count, &facts) != ABL_OK ||
      put("boot_a", argv[2]) || put("init_boot_a", argv[3]) || put("vbmeta_a", argv[4]))
    return 2;
  struct abl_boot b;
  int r = abl_load(&ctx, TARGET_NORMAL, 0, &b);
  const char *got = r == ABL_EVERIFY ? "refused" : r == ABL_OK && b.vbstate == VB_GREEN ? "green" : "other";
  if (r == ABL_OK) abl_boot_free(&b);
  printf("%s (expected %s)\n", got, argv[5]);
  fclose(f);
  return strcmp(got, argv[5]) != 0;
}
