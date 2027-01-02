/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Release channels on a locked console: which key starts, when a console is
 * pinned to a channel, and that a switch and the data wipe come together.
 *
 * usage: channel_test DISK boot.img init_boot.img recovery.img DIR_WITH_VBMETA_IMAGES
 */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/boot.h"

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

static int fails, fail_writes;
#define CHECK(c)                                                   \
  do {                                                             \
    if (!(c)) {                                                    \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
      fails++;                                                     \
    }                                                              \
  } while (0)

static int f_read(void *ctx, uint64_t off, void *buf, size_t len) {
  return fseeko(ctx, (off_t)off, SEEK_SET) || fread(buf, 1, len, ctx) != len;
}
static int f_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  return fail_writes || fseeko(ctx, (off_t)off, SEEK_SET) ||
         fwrite(buf, 1, len, ctx) != len || fflush(ctx);
}
static void log_quiet(const char *fmt, ...) { (void)fmt; }

static struct abl_ctx ctx;
static struct abl_disk disk;
static struct abl_facts facts = {.model = "CUH-7015B", .southbridge = "belize", .fw_version = 900};
static const char *dir;

static void reopen(void) {
  CHECK(abl_open(&ctx, &disk, abl_trusted_keys, abl_trusted_key_count, &facts) == ABL_OK);
}
static void put(const char *part, const char *path) {
  FILE *f = fopen(path, "rb");
  CHECK(f);
  if (!f) return;
  fseek(f, 0, SEEK_END);
  size_t n = (size_t)ftell(f);
  rewind(f);
  uint8_t *b = malloc(n);
  CHECK(b && fread(b, 1, n, f) == n && abl_part_write(&ctx, part, 0, b, n) == ABL_OK);
  free(b);
  fclose(f);
}
static void sign(const char *part, const char *key) {
  char path[300];
  snprintf(path, sizeof path, "%s/%s.img", dir, key);
  put(part, path);
}
/* 1 green (yellow with the test key), 0 refused (ps4-abl then tries the other slot), -1 anything else */
static int starts(int slot) {
  struct abl_boot b;
  int r = abl_load(&ctx, TARGET_NORMAL, slot, &b);
  if (r == ABL_EVERIFY) return 0;
  if (r != ABL_OK) return -1;
  /* The public test key belongs to no channel: YELLOW, never GREEN. */
  enum abl_vbstate want = ctx.key_channel ? VB_GREEN : VB_YELLOW;
  r = b.slot != slot ? 0 : b.vbstate == want ? 1 : -1;
  abl_boot_free(&b);
  return r;
}
static void state(uint32_t channel, uint32_t next, int successful, int b_first) {
  abl_state_default(&ctx.state);
  ctx.state.channel = channel;
  ctx.state.next_channel = next;
  ctx.state.rollback[1] = 7;
  ab_ctrl_init(&ctx.ctrl, 2, 0);
  ctx.ctrl.slot[0].successful_boot = successful;
  if (b_first) {
    ctx.ctrl.slot[0].priority = 14;
    ctx.ctrl.slot[1].priority = 15;
  }
  misc_clear_command(ctx.misc);
  CHECK(abl_commit_misc(&ctx, 1, 1, 1) == ABL_OK);
  reopen();
}
static int wipes(void) {
  struct boot_choice ch;
  reopen();
  return abl_decide(&ctx, &ch) == ABL_OK && ch.target == TARGET_RECOVERY &&
         strstr(ctx.bcb.recovery, "--wipe_data") != NULL;
}

int main(int argc, char **argv) {
  if (argc != 6) return 2;
  static const char *const keys[] = {"aosp-testkey", "ps4-stable", "ps4-beta", "ps4-dev", "unknown"};
  struct boot_choice ch;
  FILE *f = fopen(argv[1], "r+b");
  if (!f) return 2;
  disk = (struct abl_disk){f, 128ull << 30, 512, f_read, f_write};
  abl_log = log_quiet;
  dir = argv[5];
  reopen();
  /* Recovery does the wipe, so a switch also needs a good recovery image. */
  put("boot_a", argv[2]); put("init_boot_a", argv[3]); put("recovery_a", argv[4]);
  put("boot_b", argv[2]); put("init_boot_b", argv[3]); put("recovery_b", argv[4]);

  /* key i belongs to channel i; 4 is unknown to ps4-abl */
  for (uint32_t pinned = 0; pinned < ABL_CHANNELS; pinned++)
    for (uint32_t k = 0; k < 5; k++) {
      state(pinned, 0, 0, 0);
      sign("vbmeta_a", keys[k]);
      CHECK(starts(0) == (k < 4 && (!pinned || pinned == k)));
      reopen();
      CHECK(ctx.state.channel == pinned); /* an unproven start pins nothing */
    }
  printf("1 a pinned console takes its own key only; a new one takes all four, never an unknown key\n");

  for (uint32_t k = 0; k < ABL_CHANNELS; k++) {
    state(0, 0, 1, 0);
    sign("vbmeta_a", keys[k]);
    CHECK(starts(0) == 1);
    reopen();
    CHECK(ctx.state.channel == k);
  }
  printf("2 a proven start pins the channel; the test key pins nothing\n");

  sign("vbmeta_a", "ps4-stable");
  sign("vbmeta_b", "ps4-beta");
  state(ABL_CHANNEL_STABLE, 0, 1, 1);
  CHECK(starts(1) == 0 && starts(0) == 1);
  printf("3 a beta update without a switch request does not start; stable still does\n");

  state(ABL_CHANNEL_STABLE, ABL_CHANNEL_BETA, 1, 1);
  CHECK(wipes());
  reopen();
  CHECK(ctx.state.channel == ABL_CHANNEL_BETA && !ctx.state.next_channel && !ctx.state.rollback[1]);
  CHECK(abl_wipe_owed(&ctx) && wipes());
  CHECK(starts(1) == 1 && starts(0) == 0);
  printf("4 stable to beta: wipe first and until done, beta starts, stable no longer does\n");

  state(ABL_CHANNEL_STABLE, ABL_CHANNEL_DEV, 1, 1);
  CHECK(!wipes());
  reopen();
  CHECK(ctx.state.channel == ABL_CHANNEL_STABLE && !ctx.state.next_channel && !abl_wipe_owed(&ctx));
  CHECK(ctx.state.rollback[1] == 7);
  uint8_t x;
  CHECK(abl_part_read(&ctx, "boot_b", 8192, &x, 1) == ABL_OK);
  x ^= 0xff;
  CHECK(abl_part_write(&ctx, "boot_b", 8192, &x, 1) == ABL_OK);
  state(ABL_CHANNEL_STABLE, ABL_CHANNEL_BETA, 1, 1);
  CHECK(!wipes());
  reopen();
  CHECK(ctx.state.channel == ABL_CHANNEL_STABLE && !abl_wipe_owed(&ctx));
  x ^= 0xff;
  CHECK(abl_part_write(&ctx, "boot_b", 8192, &x, 1) == ABL_OK);
  printf("5 wrong channel or damaged image: nothing switched, nothing erased\n");

  state(ABL_CHANNEL_STABLE, ABL_CHANNEL_BETA, 1, 1);
  fail_writes = 1;
  CHECK(abl_decide(&ctx, &ch) == ABL_EIO && ctx.state.channel == ABL_CHANNEL_STABLE);
  fail_writes = 0;
  reopen();
  CHECK(ctx.state.channel == ABL_CHANNEL_STABLE && ctx.state.next_channel == ABL_CHANNEL_BETA);
  CHECK(wipes());
  printf("6 a failed write stops the start; the next one switches and wipes\n");

  /* Both Android slots damaged, slot _a's recovery damaged too. */
  uint8_t ib[2], rec;
  CHECK(abl_part_read(&ctx, "init_boot_a", 8192, &ib[0], 1) == ABL_OK);
  CHECK(abl_part_read(&ctx, "init_boot_b", 8192, &ib[1], 1) == ABL_OK);
  CHECK(abl_part_read(&ctx, "recovery_a", 8192, &rec, 1) == ABL_OK);
  ib[0] ^= 0xff, ib[1] ^= 0xff, rec ^= 0xff;
  CHECK(abl_part_write(&ctx, "init_boot_a", 8192, &ib[0], 1) == ABL_OK);
  CHECK(abl_part_write(&ctx, "init_boot_b", 8192, &ib[1], 1) == ABL_OK);
  CHECK(abl_part_write(&ctx, "recovery_a", 8192, &rec, 1) == ABL_OK);
  sign("vbmeta_a", "ps4-stable");
  sign("vbmeta_b", "ps4-stable");
  state(ABL_CHANNEL_STABLE, 0, 1, 0);
  for (int start = 0; start < 2; start++) { /* the second start must say it too */
    struct abl_boot b;
    reopen();
    CHECK(abl_decide(&ctx, &ch) == ABL_OK);
    CHECK(ch.target == (start ? TARGET_RECOVERY : TARGET_NORMAL));
    CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK);
    CHECK(b.target == TARGET_RECOVERY && b.slot == 1 && ctx.refused == 3);
    CHECK(b.initrd && memmem(b.initrd, b.initrd_size, "androidboot.ps4.android_refused = \"1\"", 37));
    CHECK(b.initrd && memmem(b.initrd, b.initrd_size, "androidboot.ps4.bootloader_mode = \"1\"", 37));
    abl_boot_free(&b);
  }
  /* A start that was asked for is not RED. */
  state(ABL_CHANNEL_STABLE, 0, 1, 0);
  CHECK(abl_request_recovery(&ctx, "recovery\n") == ABL_OK);
  reopen();
  CHECK(abl_decide(&ctx, &ch) == ABL_OK && ch.target == TARGET_RECOVERY && !ctx.refused);
  printf("7 no Android slot verifies: bootloader menu with the RED warning, on every start\n");

  fclose(f);
  printf("channel_test: %s\n", fails ? "FAILED" : "all checks pass");
  return fails != 0;
}
