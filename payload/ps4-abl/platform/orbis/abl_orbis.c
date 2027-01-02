/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Orbis platform layer for ps4-abl:
 *   - disk: the Android SSD as a raw FreeBSD disk (/dev/daN, never da0,
 *     the internal drive), found by its GPT. Writes go through the
 *     partition node (/dev/daNpI) because GEOM refuses write opens of a
 *     whole disk while one of its partitions (EFI-SYSTEM) is mounted.
 *   - bootloader mode: fastboot over TCP 5554 plus a menu shown as
 *     notifications, driven by the DualShock when Orbis gives us pad input.
 */
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/types.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <ps4/klog.h>

#include "../../src/boot.h"
#include "../../src/fastboot.h"
#include "../../src/menu.h"
#include "abl_orbis.h"

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

static const struct abl_orbis_env *env;

static void log_klog(const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  /* Detail goes to klog only; notifications carry the user-facing lines. */
  klog_printf("ps4-abl: %s\n", buf);
}

/* ------------------------------------------------------------------ */
/* Disk                                                                */
/* ------------------------------------------------------------------ */

#define MAX_PARTS_OPEN 40

struct orbis_disk {
  char dev[32];       /* "/dev/da1" */
  int fd;             /* whole disk, read (and write if GEOM allows) */
  unsigned ss;
  const struct gpt *gpt;
  int part_fd[MAX_PARTS_OPEN + 1]; /* by GPT entry number, -2 = not tried */
};

static struct orbis_disk od;
static uint8_t *bounce;
#define BOUNCE_SIZE (1u << 20)

static int aligned_io(int fd, int wr, uint64_t off, uint8_t *buf, size_t len,
                      unsigned ss) {
  /* Whole sectors through a bounce buffer; partial sectors are read,
   * patched and written back. */
  while (len) {
    uint64_t a = off / ss * ss;
    size_t head = (size_t)(off - a);
    size_t span = head + len;
    if (span > BOUNCE_SIZE)
      span = BOUNCE_SIZE;
    span = (span + ss - 1) / ss * ss;
    size_t n = span - head;
    if (n > len)
      n = len;
    int partial = head || (head + n) % ss;
    if ((!wr || partial) && pread(fd, bounce, span, (off_t)a) != (ssize_t)span)
      return -1;
    if (wr) {
      memcpy(bounce + head, buf, n);
      if (pwrite(fd, bounce, span, (off_t)a) != (ssize_t)span)
        return -1;
    } else {
      memcpy(buf, bounce + head, n);
    }
    off += n;
    buf += n;
    len -= n;
  }
  return 0;
}

static int od_read(void *ctx, uint64_t off, void *buf, size_t len) {
  struct orbis_disk *d = ctx;
  return aligned_io(d->fd, 0, off, buf, len, d->ss);
}

static int od_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  struct orbis_disk *d = ctx;
  /* Prefer the partition node that holds the range. */
  if (d->gpt)
    for (unsigned i = 0; i < d->gpt->count; i++) {
      const struct gpt_part *p = &d->gpt->part[i];
      uint64_t po = p->first_lba * d->ss, ps = (p->last_lba - p->first_lba + 1) * d->ss;
      if (off < po || off - po + len > ps || p->index > MAX_PARTS_OPEN)
        continue;
      if (d->part_fd[p->index] == -2) {
        char path[48];
        snprintf(path, sizeof path, "%sp%u", d->dev, p->index);
        d->part_fd[p->index] = open(path, O_RDWR);
        if (d->part_fd[p->index] < 0)
          log_klog("open %s for write: errno %d", path, errno);
      }
      if (d->part_fd[p->index] >= 0)
        return aligned_io(d->part_fd[p->index], 1, off - po, (uint8_t *)buf, len, d->ss);
      break;
    }
  return aligned_io(d->fd, 1, off, (uint8_t *)buf, len, d->ss);
}

static struct abl_disk disk;

/* What the disk scan saw, for the failure report. */
static char scan[1024];

static void scan_note(const char *fmt, ...) {
  size_t n = strlen(scan);
  va_list ap;
  if (n >= sizeof scan - 2)
    return;
  if (n)
    scan[n++] = '\n', scan[n] = 0;
  va_start(ap, fmt);
  vsnprintf(scan + n, sizeof scan - n, fmt, ap);
  va_end(ap);
}

/* The Android SSD: a GPT with misc, boot_a and vbmeta_a. */
static int find_disk(struct abl_ctx *c, const struct abl_facts *facts) {
  scan[0] = 0;
  if (!bounce && !(bounce = malloc(BOUNCE_SIZE))) {
    scan_note("out of memory");
    return 0;
  }
  for (int n = 1; n < 16; n++) {
    char dev[32];
    snprintf(dev, sizeof dev, "/dev/da%d", n);
    int fd = open(dev, O_RDONLY);
    if (fd < 0) {
      if (errno != ENOENT)
        scan_note("da%d: open errno %d", n, errno);
      continue;
    }
    unsigned ss = 0;
    off_t size = 0;
    if (ioctl(fd, DIOCGSECTORSIZE, &ss) || ioctl(fd, DIOCGMEDIASIZE, &size) ||
        ss < 512 || size <= 0) {
      scan_note("da%d: size query failed (errno %d)", n, errno);
      close(fd);
      continue;
    }
    memset(&od, 0, sizeof od);
    snprintf(od.dev, sizeof od.dev, "%s", dev);
    od.fd = fd;
    od.ss = ss;
    for (int i = 0; i <= MAX_PARTS_OPEN; i++)
      od.part_fd[i] = -2;
    disk = (struct abl_disk){&od, (uint64_t)size, ss, od_read, od_write};
    int r = abl_open(c, &disk, abl_trusted_keys, abl_trusted_key_count, facts);
    if (r == ABL_OK && gpt_find(&c->gpt, "boot_a") && gpt_find(&c->gpt, "vbmeta_a")) {
      od.gpt = &c->gpt;
      log_klog("%s: Android disk, %llu MiB, %u-byte sectors, %u partitions%s",
               dev, (unsigned long long)(size >> 20), ss, c->gpt.count,
               c->gpt.used_backup ? " (backup GPT)" : "");
      return 1;
    }
    log_klog("%s: not an Android disk (%s)", dev, abl_strerror(r));
    scan_note("da%d: %llu MiB, %s", n, (unsigned long long)(size >> 20),
              r ? abl_strerror(r) : "GPT has no boot_a/vbmeta_a");
    close(fd);
  }
  return 0;
}

/* ------------------------------------------------------------------ */
/* DualShock (optional)                                                */
/* ------------------------------------------------------------------ */

#define PAD_UP 0x10u
#define PAD_DOWN 0x40u
#define PAD_CROSS 0x4000u
#define PAD_CIRCLE 0x2000u

static int pad = -1;
static int (*pad_read)(int, void *);
static uint32_t pad_last;

/*
 * Controller input is not used. Loading libScePad/libSceUserService with
 * dlopen from the payload never returns on 9.00 (Fat, 2026-12-25: bootloader
 * mode stopped before fastboot listened), so bootloader mode is driven by
 * fastboot alone; the menu still shows, with the fastboot address.
 */
static void pad_open(void) {
  pad = -1;
  pad_read = NULL;
  log_klog("pad: controller input not used; fastboot only");
}

/* New presses since the last call. */
static uint32_t pad_pressed(void) {
  uint8_t st[256];
  if (pad < 0 || !pad_read)
    return 0;
  memset(st, 0, sizeof st);
  if (pad_read(pad, st))
    return 0;
  uint32_t b;
  memcpy(&b, st, 4);
  uint32_t down = b & ~pad_last;
  pad_last = b;
  return down;
}

static void sleep_ms(long ms) {
  struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
  nanosleep(&ts, NULL);
}

static int ui_confirm(void *ctx, const char *q) {
  (void)ctx;
  env->report("%s\nX = yes, O = no (30 s)", q);
  pad_pressed();
  for (int i = 0; i < 300; i++) {
    uint32_t p = pad_pressed();
    if (p & PAD_CROSS)
      return 1;
    if (p & PAD_CIRCLE)
      return 0;
    sleep_ms(100);
  }
  return 0;
}

static void ui_status(void *ctx, const char *text) {
  (void)ctx;
  env->report("%s", text);
}

/* ------------------------------------------------------------------ */
/* Network                                                             */
/* ------------------------------------------------------------------ */

static int sock_read(void *ctx, void *buf, size_t len) {
  int fd = *(int *)ctx;
  uint8_t *p = buf;
  while (len) {
    ssize_t n = recv(fd, p, len, 0);
    if (n <= 0)
      return -1;
    p += n;
    len -= (size_t)n;
  }
  return 0;
}

static int sock_write(void *ctx, const void *buf, size_t len) {
  int fd = *(int *)ctx;
  const uint8_t *p = buf;
  while (len) {
    ssize_t n = send(fd, p, len, 0);
    if (n <= 0)
      return -1;
    p += n;
    len -= (size_t)n;
  }
  return 0;
}

/* Our IPv4 address: the source the stack would use for a remote peer.
 * connect() on UDP sends nothing. */
static void local_ip(char *out, size_t cap) {
  struct sockaddr_in a = {0}, me = {0};
  socklen_t l = sizeof me;
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  snprintf(out, cap, "?");
  if (s < 0)
    return;
  a.sin_family = AF_INET;
  a.sin_port = htons(9);
  a.sin_addr.s_addr = htonl(0x08080808);
  if (!connect(s, (struct sockaddr *)&a, sizeof a) &&
      !getsockname(s, (struct sockaddr *)&me, &l))
    inet_ntop(AF_INET, &me.sin_addr, out, (socklen_t)cap);
  close(s);
}

static const char *recovery_ip_arg(void);

/*
 * netconsole for a development payload: from Orbis's current address on eth0
 * to the receiver compiled into the payload. Android's eth0 is the same NIC.
 */
static const char *netconsole_arg(const char *target) {
  static char arg[256];
  char ip[64];
  if (!target || !target[0])
    return NULL;
  local_ip(ip, sizeof ip);
  if (!strcmp(ip, "?")) {
    log_klog("netconsole: no IPv4 address; not enabled");
    return NULL;
  }
  /* Also bring eth0 up statically for every boot, so adb on 5555 answers
   * even when Android's own network setup (system_server) never runs. */
  const char *ipa = recovery_ip_arg();
  snprintf(arg, sizeof arg, "netconsole=6665@%s/eth0,%s%s%s", ip, target,
           ipa ? " " : "", ipa ? ipa : "");
  log_klog("%s", arg);
  return arg;
}

/*
 * Kernel ip= for recovery: Orbis's current IPv4 address and netmask, so
 * recovery's adbd (5555) and fastbootd (5554) are reachable where Orbis was.
 * Static, autoconf off (no DHCP wait); the LAN needs no gateway. Without a
 * cable the kernel would wait 120 s for a link before it starts the display.
 * The PS4's link comes up in about 4 s, so wait at most 5 s.
 */
static const char *recovery_ip_arg(void) {
  static char arg[128];
  struct ifaddrs *ifa, *i;
  if (getifaddrs(&ifa))
    return NULL;
  arg[0] = 0;
  for (i = ifa; i; i = i->ifa_next) {
    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !i->ifa_netmask)
      continue;
    struct in_addr a = ((struct sockaddr_in *)i->ifa_addr)->sin_addr;
    struct in_addr m = ((struct sockaddr_in *)i->ifa_netmask)->sin_addr;
    if ((ntohl(a.s_addr) >> 24) == 127)
      continue;
    char as[16], ms[16];
    inet_ntop(AF_INET, &a, as, sizeof as);
    inet_ntop(AF_INET, &m, ms, sizeof ms);
    snprintf(arg, sizeof arg, "ip=%s::0.0.0.0:%s::eth0:off carrier_timeout=5", as, ms);
    log_klog("recovery network: %s (Orbis %s)", arg, i->ifa_name);
    break;
  }
  freeifaddrs(ifa);
  return arg[0] ? arg : NULL;
}

/* ------------------------------------------------------------------ */
/* Bootloader mode                                                     */
/* ------------------------------------------------------------------ */

enum bl_action { BL_NORMAL, BL_RECOVERY, BL_FASTBOOTD, BL_EXIT };

static enum bl_action bootloader_mode(struct abl_ctx *c) {
  static const struct fb_ui ui_pad = {NULL, ui_confirm, ui_status};
  static const struct fb_ui ui_nopad = {NULL, NULL, ui_status};
  char ip[32], addr[48], text[512];
  struct menu m;

  pad_open();
  local_ip(ip, sizeof ip);
  snprintf(addr, sizeof addr, "%s:%d", ip, FB_PORT);

  int ls = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET;
  a.sin_port = htons(FB_PORT);
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  if (ls < 0 || bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 1)) {
    env->report("fastboot: cannot listen on %d (errno %d)", FB_PORT, errno);
    if (ls >= 0)
      close(ls);
    ls = -1;
    addr[0] = 0;
  }
  if (ls < 0 && pad < 0) {
    env->report("bootloader: no fastboot and no controller; starting Android");
    return BL_NORMAL;
  }

  menu_init(&m, c, addr);
  int shown = 0;
  time_t last = 0;
  for (;;) {
    if (!shown || time(NULL) - last >= 30) {
      menu_render(&m, text, sizeof text);
      if (pad < 0)
        snprintf(text + strlen(text), sizeof text - strlen(text),
                 "\nNo controller input: use fastboot (fastboot -s tcp:%s ...)", addr);
      env->report("%s", text);
      shown = 1;
      last = time(NULL);
    }

    uint32_t p = pad_pressed();
    int choice = -1;
    if (p & PAD_UP) { menu_key(&m, KEY_UP); shown = 0; }
    if (p & PAD_DOWN) { menu_key(&m, KEY_DOWN); shown = 0; }
    if (p & PAD_CROSS) choice = menu_key(&m, KEY_SELECT);

    if (ls >= 0) {
      fd_set rd;
      struct timeval tv = {0, 100000};
      FD_ZERO(&rd);
      FD_SET(ls, &rd);
      if (select(ls + 1, &rd, NULL, NULL, &tv) > 0) {
        int s = accept(ls, NULL, NULL);
        if (s >= 0) {
          struct fb_io io = {&s, sock_read, sock_write};
          env->report("fastboot: client connected");
          enum fb_exit e = fb_serve(c, &io, pad >= 0 ? &ui_pad : &ui_nopad);
          close(s);
          shown = 0;
          switch (e) {
          case FB_EXIT_CONTINUE: choice = MENU_START; break;
          case FB_EXIT_RECOVERY: choice = MENU_RECOVERY; break;
          case FB_EXIT_FASTBOOTD: choice = MENU_FASTBOOTD; break;
          case FB_EXIT_POWEROFF: choice = MENU_POWEROFF; break;
          default: break; /* disconnect / reboot-bootloader: stay */
          }
        }
      }
    } else {
      sleep_ms(100);
    }

    switch (choice) {
    case MENU_START: if (ls >= 0) close(ls); return BL_NORMAL;
    case MENU_RECOVERY: if (ls >= 0) close(ls); return BL_RECOVERY;
    case MENU_FASTBOOTD: if (ls >= 0) close(ls); return BL_FASTBOOTD;
    case MENU_POWEROFF: if (ls >= 0) close(ls); return BL_EXIT;
    case MENU_BOOTLOADER: shown = 0; break;
    case MENU_SWITCH_SLOT: {
      int cur = 0;
      for (unsigned i = 0; i < c->ctrl.nb_slot; i++)
        if (!memcmp(c->ctrl.slot_suffix, ab_suffix((int)i), 3))
          cur = (int)i;
      int r = abl_set_active(c, (cur + 1) % (int)c->ctrl.nb_slot);
      env->report(r ? "slot switch failed" : "active slot is now %c", 'a' + (cur + 1) % (int)c->ctrl.nb_slot);
      shown = 0;
      break;
    }
    default: break;
    }
  }
}

/* ------------------------------------------------------------------ */
/* Entry                                                               */
/* ------------------------------------------------------------------ */

static struct abl_ctx ctx;
static struct abl_boot boot;

static const char *sb_name(unsigned f) {
  switch (f) {
  case 1: return "aeolia";
  case 2: return "belize";
  case 3: return "baikal";
  case 4: return "belize2";
  default: return NULL;
  }
}

enum abl_orbis_result abl_orbis_run(const struct abl_orbis_env *e,
                                    struct abl_orbis_handoff *out) {
  struct abl_facts facts = {
      .model = NULL,
      .southbridge = sb_name(e->sb_family),
      .fw_version = e->fw_version,
      .recovery_cmdline = recovery_ip_arg(),
      .debug_cmdline = netconsole_arg(e->netconsole_target),
      .boot_reason = "cold",
      .bootloader_mode = 0,
  };
  struct boot_choice ch;

  env = e;
  abl_log = log_klog;
  if (!find_disk(&ctx, &facts)) {
    e->report("STOP: no Android disk found.\n%s", scan[0] ? scan : "no /dev/da1..15 present (SSD not attached?)");
    return ABL_ORBIS_NO_DISK;
  }

  /* misc must be writable (A/B tries, reboot requests). Prove it now by
   * writing its first sector back unchanged, and read it back. */
  {
    uint8_t probe[512], again[512];
    int pr = abl_part_read(&ctx, "misc", 0, probe, sizeof probe);
    errno = 0;
    int pw = pr ? pr : abl_part_write(&ctx, "misc", 0, probe, sizeof probe);
    int perr = errno;
    int pv = pw ? pw : abl_part_read(&ctx, "misc", 0, again, sizeof again);
    const struct gpt_part *mp = gpt_find(&ctx.gpt, "misc");
    if (pv || memcmp(probe, again, sizeof probe)) {
      e->report("STOP: misc (%sp%u) is not writable: %s, errno %d.\n"
                "Partition-node and whole-disk writes both failed.",
                od.dev, mp ? mp->index : 0, abl_strerror(pv ? pv : ABL_EIO), perr);
      return ABL_ORBIS_EXIT;
    }
    log_klog("misc write probe ok via %s", mp && mp->index <= MAX_PARTS_OPEN &&
             od.part_fd[mp->index] >= 0 ? "partition node" : "whole disk");
  }

  int r = abl_decide(&ctx, &ch);
  if (r) {
    e->report("STOP: boot decision failed (%s)", abl_strerror(r));
    return ABL_ORBIS_EXIT;
  }
  enum boot_target t = ch.target;

  for (;;) {
    if (t == TARGET_BOOTLOADER) {
      e->report("bootloader mode (slot %s, %s)", ab_suffix(ch.slot),
                ctx.state.flags & ABL_FLAG_UNLOCKED ? "unlocked" : "locked");
      switch (bootloader_mode(&ctx)) {
      case BL_NORMAL:
        /* As at the start: also honours a lock change made in this menu. */
        if ((r = abl_decide(&ctx, &ch))) {
          e->report("STOP: boot decision failed (%s)", abl_strerror(r));
          return ABL_ORBIS_EXIT;
        }
        t = ch.target;
        break;
      case BL_RECOVERY:
        abl_request_recovery(&ctx, "recovery\n");
        t = TARGET_RECOVERY;
        break;
      case BL_FASTBOOTD:
        abl_request_recovery(&ctx, "recovery\n--fastboot\n");
        t = TARGET_RECOVERY;
        break;
      case BL_EXIT:
        e->report("back to the PS4 system");
        return ABL_ORBIS_EXIT;
      }
      continue;
    }

    if (t == TARGET_RECOVERY)
      e->report("starting recovery, slot %s%s%s", ab_suffix(ch.slot),
                strstr(ctx.bcb.recovery, "--fastboot") ? " (fastbootd, tcp port 5554)" : "",
                ctx.facts.recovery_cmdline ? "" : "; no network address for adb/fastboot");
    else
      e->report("starting Android, slot %s", ab_suffix(ch.slot));
    r = abl_load(&ctx, t, ch.slot, &boot);
    if (r == ABL_OK)
      break;
    if (r == ABL_ENOMEM || r == ABL_EIO) {
      e->report("STOP: %s not loaded: %s. A/B state unchanged.%s",
                t == TARGET_NORMAL ? "Android" : "recovery", abl_strerror(r),
                r == ABL_ENOMEM ? "\nThe process running this payload is too small; "
                                  "launch it as its own process (nexHEN elfldr, port 9021)." : "");
      return ABL_ORBIS_EXIT;
    }
    if (ctx.refused)
      e->report("%s", abl_vbstate_warning(VB_RED));
    e->report("%s: cannot boot (%s); entering bootloader mode",
              t == TARGET_NORMAL ? "Android" : "recovery", abl_strerror(r));
    t = TARGET_BOOTLOADER;
  }

  if (ctx.refused && ctx.facts.bootloader_mode)
    e->report("%s", abl_vbstate_warning(VB_RED));
  else if (boot.vbstate != VB_GREEN)
    e->report("%s", abl_vbstate_warning(boot.vbstate));
  out->kernel = boot.kernel;
  out->kernel_size = boot.kernel_size;
  out->initrd = boot.initrd;
  out->initrd_size = boot.initrd_size;
  out->cmdline = boot.cmdline;
  out->vram_mb = boot.vram_mb;
  return ABL_ORBIS_HANDOFF;
}
