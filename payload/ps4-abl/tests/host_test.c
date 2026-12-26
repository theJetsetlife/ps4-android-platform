/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Host tests: slot policy, GPT, bootconfig, and boot images.
 * Usage: host_test [boot.img init_boot.img [disk.img]]
 */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/abl.h"
#include "../src/bootconfig.h"
#include "../src/bootimg.h"
#include "../src/gpt.h"
#include "../src/misc.h"

static int fails;
#define CHECK(c)                                                   \
  do {                                                             \
    if (!(c)) {                                                    \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
      fails++;                                                     \
    }                                                              \
  } while (0)

static void log_stderr(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fputs("  abl: ", stderr);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
  va_end(ap);
}

/* ---------------- slot policy ---------------- */

static struct bcb bcb_cmd(const char *cmd) {
  struct bcb b;
  memset(&b, 0, sizeof b);
  snprintf(b.command, sizeof b.command, "%s", cmd);
  return b;
}

static void test_policy(void) {
  struct ab_ctrl c;
  struct boot_choice ch;
  struct bcb none = bcb_cmd("");

  /* Fresh install, slot a successful: boots a without using a try. */
  ab_ctrl_init(&c, 2, 0);
  CHECK(ab_choose(&c, &none, &ch) == ABL_OK);
  CHECK(ch.target == TARGET_NORMAL && ch.slot == 0 && !ch.ctrl_changed);

  /* update_engine set b active (priority 15, 7 tries, not successful). */
  c.slot[1].priority = 15;
  c.slot[1].tries_remaining = 7;
  c.slot[1].successful_boot = 0;
  c.slot[0].priority = 14;
  for (int i = 7; i > 0; i--) {
    CHECK(ab_choose(&c, &none, &ch) == ABL_OK);
    CHECK(ch.slot == 1 && ch.ctrl_changed);
    CHECK(c.slot[1].tries_remaining == (unsigned)i - 1);
  }
  /* All tries used: falls back to a. */
  CHECK(ab_choose(&c, &none, &ch) == ABL_OK);
  CHECK(ch.slot == 0 && !memcmp(c.slot_suffix, "_a", 3));

  /* boot-recovery and boot-fastboot go to recovery, slot untouched. */
  struct bcb rec = bcb_cmd("boot-recovery"), fb = bcb_cmd("boot-fastboot");
  ab_ctrl_init(&c, 2, 0);
  CHECK(ab_choose(&c, &rec, &ch) == ABL_OK && ch.target == TARGET_RECOVERY);
  CHECK(ab_choose(&c, &fb, &ch) == ABL_OK && ch.target == TARGET_RECOVERY);
  CHECK(!ch.ctrl_changed);

  /* Nothing bootable: recovery with ENOSLOT. */
  ab_ctrl_init(&c, 2, -1);
  ab_mark_unbootable(&c, 0);
  ab_mark_unbootable(&c, 1);
  CHECK(ab_choose(&c, &none, &ch) == ABL_ENOSLOT);
  CHECK(ch.target == TARGET_RECOVERY);

  /* CRC and magic are enforced. */
  uint8_t raw[MISC_CTRL_SIZE];
  ab_ctrl_init(&c, 2, 0);
  ab_ctrl_encode(&c, raw);
  CHECK(ab_ctrl_decode(raw, &c) == ABL_OK);
  raw[12] ^= 1;
  CHECK(ab_ctrl_decode(raw, &c) == ABL_EFORMAT);
}

/* ---------------- bootconfig ---------------- */

static void test_bootconfig(void) {
  static struct bootconfig bc;
  static uint8_t buf[65536];
  for (size_t initrd = 0; initrd < 8; initrd++) {
    bootconfig_init(&bc);
    const char vendor[] = "# comment\nandroidboot.hardware = \"x\"\nandroidboot.slot_suffix=_a\n";
    CHECK(bootconfig_merge_text(&bc, vendor, sizeof vendor) == ABL_OK);
    CHECK(bootconfig_set(&bc, "androidboot.slot_suffix", "_b") == ABL_OK); /* replaces */
    CHECK(bootconfig_set(&bc, "bad\"key", "x") == ABL_EFORMAT);
    CHECK(bootconfig_set(&bc, "k", "bad\"v") == ABL_EFORMAT);
    CHECK(bootconfig_merge_text(&bc, "a += b\n", 7) == ABL_EFORMAT);
    CHECK(bootconfig_merge_text(&bc, "a { b = c }\n", 12) == ABL_EFORMAT);
    memset(buf, 0xAA, initrd);
    size_t n = bootconfig_append(&bc, buf, initrd, sizeof buf);
    CHECK(n > initrd);
    /* Parse it back the way init/main.c get_boot_config_from_initrd does. */
    CHECK(!memcmp(buf + n - 12, BOOTCONFIG_MAGIC, 12));
    uint32_t size = abl_le32(buf + n - 20), csum = abl_le32(buf + n - 16);
    CHECK((n - 20) % 4 == 0);
    CHECK(size <= n - 20 - initrd);
    const uint8_t *d = buf + n - 20 - size;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < size; i++) sum += d[i];
    CHECK(sum == csum);
    CHECK(strstr((const char *)d, "androidboot.slot_suffix = \"_b\"\n") != NULL);
    CHECK(strstr((const char *)d, "_a") == NULL); /* no duplicate key */
    CHECK(d[size - 1] == 0);
  }
}

/* ---------------- GPT over a file ---------------- */

struct file_disk { FILE *f; };

static int fd_read(void *ctx, uint64_t off, void *buf, size_t len) {
  struct file_disk *d = ctx;
  if (fseeko(d->f, (off_t)off, SEEK_SET)) return -1;
  return fread(buf, 1, len, d->f) == len ? 0 : -1;
}

static int open_disk(const char *path, struct abl_disk *d, struct file_disk *fd) {
  fd->f = fopen(path, "rb");
  if (!fd->f) return -1;
  fseeko(fd->f, 0, SEEK_END);
  d->ctx = fd;
  d->size = (uint64_t)ftello(fd->f);
  d->sector_size = 512;
  d->read = fd_read;
  d->write = NULL;
  return 0;
}

static void test_disk(const char *path) {
  struct abl_disk d;
  struct file_disk fd;
  static struct gpt g;
  if (open_disk(path, &d, &fd)) {
    fprintf(stderr, "cannot open %s\n", path);
    fails++;
    return;
  }
  CHECK(gpt_read(&d, &g) == ABL_OK);
  printf("gpt: %u partitions%s\n", g.count, g.used_backup ? " (backup)" : "");
  const char *need[] = {"boot_a", "boot_b", "init_boot_a", "vbmeta_a", "misc", "super"};
  for (unsigned i = 0; i < sizeof need / sizeof *need; i++) {
    const struct gpt_part *p = gpt_find(&g, need[i]);
    printf("  %-12s %s", need[i], p ? "" : "MISSING\n");
    if (p)
      printf("LBA %llu-%llu (%llu MiB)\n", (unsigned long long)p->first_lba,
             (unsigned long long)p->last_lba,
             (unsigned long long)(gpt_size(&d, p) >> 20));
  }
  fclose(fd.f);
}

/* ---------------- real boot images ---------------- */

static uint8_t *slurp(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  *len = (size_t)ftell(f);
  rewind(f);
  uint8_t *b = malloc(*len ? *len : 1);
  if (b && fread(b, 1, *len, f) != *len) { free(b); b = NULL; }
  fclose(f);
  return b;
}

static void test_images(const char *boot, const char *init_boot) {
  size_t bl, il;
  uint8_t *b = slurp(boot, &bl), *i = slurp(init_boot, &il);
  struct boot_img bi, ii;
  CHECK(b && i);
  if (!b || !i) return;
  CHECK(boot_img_parse(b, bl, bl, &bi) == ABL_OK);
  CHECK(boot_img_parse(i, il, il, &ii) == ABL_OK);
  CHECK(bi.version == 4 && bi.kernel.size > 0 && bi.ramdisk.size == 0);
  CHECK(ii.version == 4 && ii.kernel.size == 0 && ii.ramdisk.size > 0);
  /* The kernel is an x86 bzImage ("HdrS" at 0x202); the ramdisk is gzip. */
  CHECK(!memcmp(b + bi.kernel.off + 0x202, "HdrS", 4));
  CHECK(i[ii.ramdisk.off] == 0x1f && i[ii.ramdisk.off + 1] == 0x8b);
  printf("boot: v%u kernel %u bytes at %llu; cmdline %zu chars\n", bi.version,
         bi.kernel.size, (unsigned long long)bi.kernel.off, strlen(bi.cmdline));
  printf("init_boot: v%u ramdisk %u bytes at %llu\n", ii.version,
         ii.ramdisk.size, (unsigned long long)ii.ramdisk.off);

  /* Truncated partitions are rejected, not over-read. */
  CHECK(boot_img_parse(b, bl, bi.kernel.off + bi.kernel.size - 1, &bi) ==
        ABL_EFORMAT);
  free(b);
  free(i);
}

int main(int argc, char **argv) {
  abl_log = log_stderr;
  CHECK(abl_crc32(0, "123456789", 9) == 0xCBF43926u); /* CRC-32 check value */
  test_policy();
  test_bootconfig();
  if (argc >= 3) test_images(argv[1], argv[2]);
  if (argc >= 4) test_disk(argv[3]);
  printf("host_test: %s\n", fails ? "FAILED" : "all checks pass");
  return fails ? 1 : 0;
}
