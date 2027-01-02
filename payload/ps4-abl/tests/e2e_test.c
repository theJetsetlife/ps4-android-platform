/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * End to end on a sparse disk image with the real PS4 partition layout and
 * the real build images: slot choice, AVB (green, tampered, unlocked/orange),
 * fallback, bootloader request, and the assembled initrd/cmdline.
 *
 * usage: e2e_test LAYOUT.sfdisk boot.img init_boot.img vbmeta.img
 *                 [recovery.img vbmeta-with-recovery.img]
 */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/boot.h"
#include "../src/fastboot.h"
#include "../src/bootimg.h"

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

static int fails;
#define CHECK(c)                                                   \
  do {                                                             \
    if (!(c)) {                                                    \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
      fails++;                                                     \
    }                                                              \
  } while (0)

static int verbose;
static void log_stderr(const char *fmt, ...) {
  if (!verbose) return;
  va_list ap;
  va_start(ap, fmt);
  fputs("    abl: ", stderr);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
  va_end(ap);
}

/* ---- file-backed disk ---- */
struct fdisk { FILE *f; };
static int fail_big_reads; /* case 10: large (image) reads fail */
static int f_read(void *ctx, uint64_t off, void *buf, size_t len) {
  struct fdisk *d = ctx;
  if (fail_big_reads && len > (1u << 20))
    return 1;
  return fseeko(d->f, (off_t)off, SEEK_SET) || fread(buf, 1, len, d->f) != len;
}
static int f_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  struct fdisk *d = ctx;
  return fseeko(d->f, (off_t)off, SEEK_SET) || fwrite(buf, 1, len, d->f) != len ||
         fflush(d->f);
}

static uint8_t *slurp(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  *len = (size_t)ftell(f);
  rewind(f);
  uint8_t *b = malloc(*len);
  if (b && fread(b, 1, *len, f) != *len) { free(b); b = NULL; }
  fclose(f);
  return b;
}

static struct abl_disk disk;
static struct fdisk fd;
static struct abl_ctx ctx;
static struct abl_facts facts = {
    .model = "CUH-1115A",
    .southbridge = "aeolia",
    .fw_version = 900,
    .recovery_cmdline = "ip=192.0.2.13::0.0.0.0:255.255.255.0::eth0:off",
};

static int open_ctx(void) {
  return abl_open(&ctx, &disk, abl_trusted_keys, abl_trusted_key_count, &facts);
}

static void flip(const char *part, uint64_t off) {
  uint8_t b;
  CHECK(abl_part_read(&ctx, part, off, &b, 1) == ABL_OK);
  b ^= 0xff;
  CHECK(abl_part_write(&ctx, part, off, &b, 1) == ABL_OK);
}

static const char *bc_value(const struct abl_boot *b, const char *key) {
  static char out[256];
  /* bootconfig text sits before the 20-byte trailer */
  size_t n = b->initrd_size;
  uint32_t size = abl_le32(b->initrd + n - 20);
  const char *t = (const char *)b->initrd + n - 20 - size;
  char pat[128];
  snprintf(pat, sizeof pat, "%s = \"", key);
  const char *p = strstr(t, pat);
  if (!p) return NULL;
  p += strlen(pat);
  size_t i = 0;
  while (p[i] && p[i] != '"' && i < sizeof out - 1) { out[i] = p[i]; i++; }
  out[i] = 0;
  return out;
}

/* A scripted fastboot client: queued commands in, replies dropped. */
static uint8_t fb_in[MISC_READ_SIZE + 4096];
static size_t fb_len, fb_pos;
static int fb_read(void *x, void *b, size_t n) {
  (void)x;
  if (n > fb_len - fb_pos)
    return -1;
  memcpy(b, fb_in + fb_pos, n);
  fb_pos += n;
  return 0;
}
static int fb_write(void *x, const void *b, size_t n) {
  (void)x; (void)b; (void)n;
  return 0;
}
static void fb_packet(const void *p, size_t n) {
  for (int i = 0; i < 8; i++)
    fb_in[fb_len++] = (uint8_t)((uint64_t)n >> (56 - 8 * i));
  memcpy(fb_in + fb_len, p, n);
  fb_len += n;
}
static void fb_run(const char *const *cmds, const uint8_t *data, size_t n) {
  struct fb_io io = {NULL, fb_read, fb_write};
  struct fb_ui ui = {0};
  fb_pos = 0;
  fb_len = 4;
  memcpy(fb_in, "FB01", 4);
  for (; *cmds; cmds++) {
    fb_packet(*cmds, strlen(*cmds));
    if (!strncmp(*cmds, "download:", 9))
      fb_packet(data, n);
  }
  fb_serve(&ctx, &io, &ui);
}

/* A just unlocked device whose data is not erased yet. */
static void unlocked_wipe_owed(void) {
  CHECK(open_ctx() == ABL_OK);
  ctx.state.flags = 0;
  misc_clear_command(ctx.misc);
  misc_read_bcb(ctx.misc, &ctx.bcb);
  ab_ctrl_init(&ctx.ctrl, 2, 0);
  ctx.state.flags = ABL_FLAG_UNLOCKED | ABL_FLAG_WIPE_PENDING;
  CHECK(abl_commit_misc(&ctx, 1, 1, 1) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_wipe_owed(&ctx));
}
static int wipes_next(void) {
  struct boot_choice ch;
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  return ch.target == TARGET_RECOVERY && strstr(ctx.bcb.recovery, "--wipe_data") &&
         (ctx.state.flags & ABL_FLAG_UNLOCKED);
}

int main(int argc, char **argv) {
  if (argc < 5) {
    fprintf(stderr, "usage: %s layout boot init_boot vbmeta\n", argv[0]);
    return 2;
  }
  verbose = getenv("ABL_VERBOSE") != NULL;
  abl_log = log_stderr;

  /* Disk: sparse 128 GiB file partitioned with the real layout. */
  char img[] = "build/e2e-disk.img";
  char cmd[1024];
  unlink(img);
  snprintf(cmd, sizeof cmd,
           "truncate -s 128G %s && sed 's/USERDATA_SECTORS/134217728/' %s | "
           "sfdisk -q %s >/dev/null",
           img, argv[1], img);
  if (system(cmd)) { fprintf(stderr, "sfdisk failed\n"); return 2; }
  fd.f = fopen(img, "r+b");
  disk = (struct abl_disk){&fd, 128ull << 30, 512, f_read, f_write};

  size_t bl, il, vl;
  uint8_t *boot = slurp(argv[2], &bl), *ib = slurp(argv[3], &il), *vb = slurp(argv[4], &vl);
  CHECK(boot && ib && vb);
  CHECK(open_ctx() == ABL_OK);
  CHECK(abl_part_write(&ctx, "boot_a", 0, boot, bl) == ABL_OK);
  CHECK(abl_part_write(&ctx, "init_boot_a", 0, ib, il) == ABL_OK);
  CHECK(abl_part_write(&ctx, "vbmeta_a", 0, vb, vl) == ABL_OK);

  struct boot_img bi, ii;
  CHECK(boot_img_parse(boot, bl, bl, &bi) == ABL_OK);
  CHECK(boot_img_parse(ib, il, il, &ii) == ABL_OK);

  /* 1. Fresh misc: slot _a chosen, a try spent and recorded, AVB green. */
  struct boot_choice ch;
  struct abl_boot b;
  CHECK(open_ctx() == ABL_OK);
  CHECK(abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(ch.target == TARGET_NORMAL && ch.slot == 0);
  CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK);
  /* GREEN with a release channel's key, YELLOW with the public test key. */
  const enum abl_vbstate verified = ctx.key_channel ? VB_GREEN : VB_YELLOW;
  CHECK(b.vbstate == verified);
  CHECK(b.kernel_size == bi.kernel.size && !memcmp(b.kernel, boot + bi.kernel.off, bi.kernel.size));
  CHECK(!memcmp(b.initrd, ib + ii.ramdisk.off, ii.ramdisk.size));
  CHECK(!memcmp(b.initrd + b.initrd_size - 12, "#BOOTCONFIG\n", 12));
  CHECK(strstr(b.cmdline, "androidboot.") == NULL);
  CHECK(strstr(b.cmdline, " bootconfig") != NULL);
  CHECK(strstr(b.cmdline, "console=tty0") != NULL);
  const char *v;
  CHECK((v = bc_value(&b, "androidboot.slot_suffix")) && !strcmp(v, "_a"));
  CHECK((v = bc_value(&b, "androidboot.verifiedbootstate")) && !strcmp(v, abl_vbstate_name(verified)));
  CHECK((v = bc_value(&b, "androidboot.vbmeta.device_state")) && !strcmp(v, "locked"));
  CHECK((v = bc_value(&b, "androidboot.hardware")) && !strcmp(v, "android-desktop"));
  CHECK((v = bc_value(&b, "androidboot.ps4.southbridge")) && !strcmp(v, "aeolia"));
  CHECK(bc_value(&b, "androidboot.vbmeta.digest") != NULL);
  CHECK((v = bc_value(&b, "androidboot.hypervisor.vm.supported")) &&
        (!strcmp(v, "0") || !strcmp(v, "1")));
  if (getenv("ABL_DUMP")) {
    FILE *o = fopen(getenv("ABL_DUMP"), "w");
    uint32_t bsz = abl_le32(b.initrd + b.initrd_size - 20);
    fprintf(o, "%s\n", b.cmdline);
    fwrite(b.initrd + b.initrd_size - 20 - bsz, 1, strlen((const char *)b.initrd + b.initrd_size - 20 - bsz), o);
    fclose(o);
  }
  printf("1 verified boot: kernel %zu, initrd %zu, cmdline \"%.60s...\"\n",
         b.kernel_size, b.initrd_size, b.cmdline);
  abl_boot_free(&b);

  /* 1b. Dynamic SVM detection override: Fat/Aeolia (0) vs Slim/Baikal (1). */
  ctx.facts.svm_override = -1;
  CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK);
  CHECK((v = bc_value(&b, "androidboot.hypervisor.vm.supported")) && !strcmp(v, "0"));
  abl_boot_free(&b);
  ctx.facts.svm_override = 1;
  CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK);
  CHECK((v = bc_value(&b, "androidboot.hypervisor.vm.supported")) && !strcmp(v, "1"));
  abl_boot_free(&b);
  ctx.facts.svm_override = 0;

  /* misc on disk: try recorded (7 -> 6), suffix _a. */
  CHECK(open_ctx() == ABL_OK);
  CHECK(ctx.ctrl.slot[0].tries_remaining == 6 && !ctx.ctrl.slot[0].successful_boot);

  /* 2. Android marked the boot successful (as the boot HAL does). */
  ctx.ctrl.slot[0].successful_boot = 1;
  ctx.ctrl.slot[0].tries_remaining = 1;
  CHECK(abl_commit_misc(&ctx, 0, 1, 0) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK && !ch.ctrl_changed);

  /* 3. adb reboot bootloader: init writes "bootonce-bootloader". */
  memcpy(ctx.misc, "bootonce-bootloader", 20);
  CHECK(abl_commit_misc(&ctx, 1, 0, 0) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(ch.target == TARGET_BOOTLOADER);
  CHECK(open_ctx() == ABL_OK && ctx.bcb.command[0] == 0); /* applied once */
  printf("3 bootonce-bootloader -> bootloader mode, cleared after use\n");

  /* 4. Tampered kernel, locked: slot _a refused, nothing else bootable. */
  flip("boot_a", bi.kernel.off + 4096);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(abl_load(&ctx, TARGET_NORMAL, ch.slot, &b) != ABL_OK);
  CHECK(open_ctx() == ABL_OK && ctx.ctrl.slot[0].priority == 0);
  CHECK(ctx.refused == 0 && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(ch.target == TARGET_RECOVERY && (ctx.refused & 1) && ctx.facts.bootloader_mode);
  printf("4 tampered boot_a, locked: refused, slot marked unbootable\n");

  /* 5. Same image, unlocked: boots ORANGE. */
  ab_ctrl_init(&ctx.ctrl, 2, 0);
  ctx.state.flags |= ABL_FLAG_UNLOCKED;
  CHECK(abl_commit_misc(&ctx, 0, 1, 1) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(abl_load(&ctx, TARGET_NORMAL, ch.slot, &b) == ABL_OK);
  CHECK(b.vbstate == VB_ORANGE);
  CHECK((v = bc_value(&b, "androidboot.verifiedbootstate")) && !strcmp(v, "orange"));
  CHECK((v = bc_value(&b, "androidboot.vbmeta.device_state")) && !strcmp(v, "unlocked"));
  printf("5 tampered boot_a, unlocked: boots orange\n");
  abl_boot_free(&b);

  /* 6. Unlocked extra cmdline (dev netconsole) reaches the kernel; its
   *    androidboot.* go to bootconfig. Locked ignores it. */
  flip("boot_a", bi.kernel.off + 4096); /* restore */
  snprintf(ctx.state.extra_cmdline, ABL_EXTRA_CMDLINE,
           "netconsole=6666@192.0.2.13/eth0,6666@192.0.2.71/ androidboot.dev=1");
  CHECK(abl_commit_misc(&ctx, 0, 0, 1) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(abl_load(&ctx, TARGET_NORMAL, ch.slot, &b) == ABL_OK);
  CHECK(strstr(b.cmdline, "netconsole=6666@") != NULL);
  CHECK((v = bc_value(&b, "androidboot.dev")) && !strcmp(v, "1"));
  abl_boot_free(&b);
  ctx.state.flags &= ~ABL_FLAG_UNLOCKED;
  CHECK(abl_commit_misc(&ctx, 0, 0, 1) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(abl_load(&ctx, TARGET_NORMAL, ch.slot, &b) == ABL_OK);
  CHECK(b.vbstate == verified && strstr(b.cmdline, "netconsole") == NULL);
  abl_boot_free(&b);
  /* A development payload's netconsole reaches the kernel even when locked,
   * in normal and recovery boots, and keeps the boot green. */
  ctx.facts.debug_cmdline = "netconsole=6665@192.0.2.13/eth0,6666@192.0.2.71/00:11:22:33:44:55";
  CHECK(abl_load(&ctx, TARGET_NORMAL, ch.slot, &b) == ABL_OK);
  CHECK(b.vbstate == verified && strstr(b.cmdline, "netconsole=6665@192.0.2.13/eth0,") != NULL);
  abl_boot_free(&b);
  ctx.facts.debug_cmdline = NULL;
  printf("6 extra cmdline: used when unlocked, ignored when locked; payload netconsole always\n");

  /* 7. Slot _b with the same images: tries on _b exhaust -> back to _a. */
  CHECK(abl_part_write(&ctx, "boot_b", 0, boot, bl) == ABL_OK);
  CHECK(abl_part_write(&ctx, "init_boot_b", 0, ib, il) == ABL_OK);
  CHECK(abl_part_write(&ctx, "vbmeta_b", 0, vb, vl) == ABL_OK);
  ab_ctrl_init(&ctx.ctrl, 2, 0);
  ctx.ctrl.slot[1].priority = 15; /* update_engine: set _b active */
  CHECK(abl_commit_misc(&ctx, 0, 1, 0) == ABL_OK);
  int on_b = 0;
  for (int i = 0; i < 9; i++) {
    CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
    if (ch.slot == 1) on_b++;
  }
  CHECK(on_b == 7 && ch.slot == 0);
  printf("7 new slot _b: 7 tries, then falls back to _a\n");

  /* 8. Lock-state change: wipe requested through recovery. */
  ctx.state.flags |= ABL_FLAG_WIPE_PENDING;
  CHECK(abl_commit_misc(&ctx, 0, 0, 1) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  CHECK(ch.target == TARGET_RECOVERY);
  CHECK(open_ctx() == ABL_OK && !strcmp(ctx.bcb.command, "boot-recovery") &&
        strstr(ctx.bcb.recovery, "--wipe_data") && !(ctx.state.flags & ABL_FLAG_WIPE_PENDING));
  printf("8 lock change: boot-recovery --wipe_data recorded before boot\n");
  /* Recovery finishes the wipe and clears the BCB. */
  misc_clear_command(ctx.misc);
  CHECK(abl_part_write(&ctx, "misc", 0, ctx.misc, MISC_BCB_SIZE) == ABL_OK);

  /* 9. adb reboot recovery / fastboot with a kernel-less recovery.img. */
  if (argc >= 7) {
    size_t rl, v2l;
    uint8_t *rec = slurp(argv[5], &rl), *vb2 = slurp(argv[6], &v2l);
    struct boot_img ri;
    CHECK(rec && vb2 && boot_img_parse(rec, rl, rl, &ri) == ABL_OK && ri.kernel.size == 0);
    /* No recovery described yet: recovery cannot boot. */
    CHECK(open_ctx() == ABL_OK);
    CHECK(abl_load(&ctx, TARGET_RECOVERY, 0, &b) != ABL_OK);
    CHECK(abl_part_write(&ctx, "recovery_a", 0, rec, rl) == ABL_OK);
    uint8_t *pad = calloc(1, 8u << 20);
    memcpy(pad, vb2, v2l);
    CHECK(abl_part_write(&ctx, "vbmeta_a", 0, pad, 8u << 20) == ABL_OK);
    free(pad);
    ab_ctrl_init(&ctx.ctrl, 2, 0);
    /* A product signed with a channel key has pinned it in test 6. */
    ctx.state.channel = ABL_CHANNEL_NONE;
    CHECK(abl_commit_misc(&ctx, 0, 1, 1) == ABL_OK);
    /* What init writes for adb reboot fastboot. */
    CHECK(abl_request_recovery(&ctx, "recovery\n--fastboot\n") == ABL_OK);
    CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
    CHECK(ch.target == TARGET_RECOVERY && ch.slot == 0);
    CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK);
    CHECK(b.vbstate == VB_YELLOW); /* signed with the test key above */
    CHECK(b.kernel_size == bi.kernel.size && !memcmp(b.kernel, boot + bi.kernel.off, bi.kernel.size));
    CHECK(!memcmp(b.initrd, rec + ri.ramdisk.off, ri.ramdisk.size));
    CHECK(strstr(b.cmdline, "ip=192.0.2.13::") != NULL);
    CHECK(strstr(b.cmdline, "console=tty0") != NULL);
    CHECK(bc_value(&b, "androidboot.force_normal_boot") == NULL);
    CHECK((v = bc_value(&b, "androidboot.slot_suffix")) && !strcmp(v, "_a"));
    CHECK((v = bc_value(&b, "androidboot.hardware")) && !strcmp(v, "android-desktop"));
    abl_boot_free(&b);
    /* The BCB stays for recovery to read (it clears it itself). */
    CHECK(open_ctx() == ABL_OK && !strcmp(ctx.bcb.command, "boot-recovery") &&
          strstr(ctx.bcb.recovery, "--fastboot"));
    /* Recovery done: normal boot still green, and without ip=. */
    memset(ctx.misc, 0, MISC_BCB_SIZE);
    CHECK(abl_commit_misc(&ctx, 1, 0, 0) == ABL_OK);
    CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK && ch.target == TARGET_NORMAL);
    CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK && b.vbstate == VB_YELLOW);
    CHECK(strstr(b.cmdline, "ip=") == NULL);
    abl_boot_free(&b);
    /* Tampered recovery, locked: refused. */
    flip("recovery_a", ri.ramdisk.off + 10);
    CHECK(abl_load(&ctx, TARGET_RECOVERY, 0, &b) != ABL_OK);
    printf("9 adb reboot fastboot: recovery (boot kernel + recovery ramdisk, ip=), green; tamper refused\n");
    free(rec); free(vb2);
  }

  /* 10. A disk error while loading is not a bad slot: the load stops with
   *     the error and the A/B state is left exactly as it was. Start from
   *     an empty bootloader message: earlier cases leave boot-recovery. */
  misc_clear_command(ctx.misc);
  misc_read_bcb(ctx.misc, &ctx.bcb);
  ab_ctrl_init(&ctx.ctrl, 2, 0);
  CHECK(abl_commit_misc(&ctx, 1, 1, 0) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && abl_decide(&ctx, &ch) == ABL_OK);
  fail_big_reads = 1;
  CHECK(abl_load(&ctx, TARGET_NORMAL, ch.slot, &b) == ABL_EIO);
  fail_big_reads = 0;
  CHECK(open_ctx() == ABL_OK);
  CHECK(ctx.ctrl.slot[0].priority > 0 && ctx.ctrl.slot[1].priority > 0);
  CHECK(abl_decide(&ctx, &ch) == ABL_OK && ch.target == TARGET_NORMAL);
  printf("10 disk error while loading: stops with EIO, both slots still bootable\n");

  /* 11. Nothing starts Android with the old data after a lock change. */
  unlocked_wipe_owed();
  CHECK(abl_load(&ctx, TARGET_NORMAL, 0, &b) == ABL_OK && b.target == TARGET_RECOVERY);
  abl_boot_free(&b);
  CHECK(wipes_next());
  unlocked_wipe_owed();
  CHECK(abl_load_memory_boot(&ctx, boot, bl, 0, &b) == ABL_EVERIFY);
  CHECK(wipes_next());
  {
    static uint8_t raw[MISC_READ_SIZE];
    char dl[32];
    snprintf(dl, sizeof dl, "download:%08x", (unsigned)sizeof raw);
    unlocked_wipe_owed();
    struct abl_state st = ctx.state;
    st.flags = ABL_FLAG_UNLOCKED;
    memcpy(raw, ctx.misc, sizeof raw);
    abl_state_encode(&st, raw + MISC_STATE_OFFSET);
    fb_run((const char *const[]){dl, "flash:misc", NULL}, raw, sizeof raw);
    CHECK(wipes_next());
    unlocked_wipe_owed();
    ctx.state.rollback[1] = 7;
    CHECK(abl_commit_misc(&ctx, 0, 0, 1) == ABL_OK);
    fb_run((const char *const[]){"erase:misc", NULL}, NULL, 0);
    CHECK(wipes_next() && ctx.state.rollback[1] == 7);
  }
  /* Handed to recovery, not finished, and then another request. */
  unlocked_wipe_owed();
  CHECK(wipes_next() && !(ctx.state.flags & ABL_FLAG_WIPE_PENDING));
  CHECK(open_ctx() == ABL_OK && abl_set_bcb_command(&ctx, "", NULL) == ABL_OK);
  CHECK(wipes_next());
  CHECK(open_ctx() == ABL_OK && abl_request_recovery(&ctx, "recovery\n") == ABL_OK);
  CHECK(wipes_next());
  /* Recovery clears the BCB after the wipe: Android starts again. */
  misc_clear_command(ctx.misc);
  CHECK(abl_part_write(&ctx, "misc", 0, ctx.misc, MISC_BCB_SIZE) == ABL_OK);
  CHECK(open_ctx() == ABL_OK && !abl_wipe_owed(&ctx));
  CHECK(abl_decide(&ctx, &ch) == ABL_OK && ch.target == TARGET_NORMAL);
  CHECK(abl_load(&ctx, ch.target, ch.slot, &b) == ABL_OK && b.target == TARGET_NORMAL);
  abl_boot_free(&b);
  printf("11 lock change: no start, boot image, misc write or new request skips the wipe\n");

  fclose(fd.f);
  unlink(img);
  free(boot); free(ib); free(vb);
  printf("e2e_test: %s\n", fails ? "FAILED" : "all checks pass");
  return fails ? 1 : 0;
}
