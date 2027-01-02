/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * ps4-abl-bootloader: Linux-hosted OEM Bootloader UI + Fastboot (is-userspace=no)
 * + exclusive kexec transition engine for the PS4 Android Platform.
 *
 * Launched by init.recovery.ps4.rc when androidboot.ps4.bootloader_mode=1 is
 * passed by ps4-abl-kexec (from adb reboot bootloader, fastboot reboot-bootloader,
 * Recovery "Reboot to bootloader", or Android boot-failure fallback).
 *
 * Capabilities:
 *  - HDMI framebuffer UI (/dev/graphics/fb0, 32-bit XRGB8888, built-in 8x16 glyph engine)
 *    with console fallback and headless mode for host testing.
 *  - Physical input via Linux evdev (/dev/input/event*): USB keyboards and
 *    DualShock 4 / DualSense controllers.
 *  - Bootloader Fastboot server over TCP port 5554 (is-userspace=no) sharing
 *    the exact ps4-abl core (fastboot.c, boot.c, misc.c, libavb).
 *  - Interactive physical confirmation modal for flashing unlock / lock.
 *  - Every mode transition executes exclusively via kexec_file_load +
 *    LINUX_REBOOT_CMD_RESTART (or LINUX_REBOOT_CMD_POWER_OFF for power off).
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <linux/fb.h>
#include <linux/fs.h>
#include "../../src/boot.h"
#include "../../src/fastboot.h"
#include "../../src/menu.h"

/* Capture menu_key enumerators before <linux/input.h> defines KEY_UP/DOWN/SELECT. */
static const enum menu_key MK_UP = KEY_UP;
static const enum menu_key MK_DOWN = KEY_DOWN;
static const enum menu_key MK_SELECT = KEY_SELECT;
#include <linux/input.h>
#include <linux/reboot.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#ifndef KEXEC_FILE_UNLOAD
#define KEXEC_FILE_UNLOAD 0x00000001
#endif
#ifndef KEXEC_FILE_NO_INITRAMFS
#define KEXEC_FILE_NO_INITRAMFS 0x00000004
#endif

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

/* ------------------------------------------------------------------ */
/* Logging                                                             */
/* ------------------------------------------------------------------ */

static int kmsg_fd = -1;
static char last_status[160] = "Ready (waiting for input or fastboot tcp:5554)";

static void bl_log(const char *fmt, ...) {
  char line[1024];
  int n = snprintf(line, sizeof line, "<6>ps4-abl-bootloader: ");
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line + n, sizeof line - n, fmt, ap);
  va_end(ap);
  fprintf(stderr, "%s\n", line + 3);
  if (kmsg_fd >= 0) {
    size_t len = strlen(line);
    if (len < sizeof line - 1)
      line[len++] = '\n';
    if (write(kmsg_fd, line, len) < 0) {
      /* ignore */
    }
  }
}

/* ------------------------------------------------------------------ */
/* Partition I/O (virtual disk over /dev/block/by-name)                */
/* ------------------------------------------------------------------ */

static const char *const bl_parts[] = {
    "misc",       "boot_a",        "boot_b",        "init_boot_a",
    "init_boot_b","vendor_boot_a", "vendor_boot_b", "vbmeta_a",
    "vbmeta_b",   "recovery_a",    "recovery_b",    "super",
    "userdata",   "metadata",      "frp_persist",   "desktop_security_persist",
    "pvmfw_a",    "pvmfw_b",
};
#define N_BL_PARTS (sizeof bl_parts / sizeof bl_parts[0])
#define SS 512u
#define ALIGN_LBA 2048u
#define BOUNCE_SIZE (1u << 20)

struct pnode {
  int fd;
  int writable;
  uint64_t start, size;
};

static struct pnode pnodes[N_BL_PARTS];
static unsigned npnodes;
static struct gpt vgpt;
static uint8_t *bounce;

static int io_all(int fd, int wr, uint64_t off, uint8_t *buf, size_t len) {
  while (len) {
    ssize_t n = wr ? pwrite(fd, buf, len, (off_t)off)
                   : pread(fd, buf, len, (off_t)off);
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0)
      return -1;
    off += (uint64_t)n;
    buf += n;
    len -= (size_t)n;
  }
  return 0;
}

static int aligned_io(int fd, int wr, uint64_t off, uint8_t *buf, size_t len) {
  while (len) {
    uint64_t a = off / SS * SS;
    size_t head = (size_t)(off - a);
    size_t span = head + len;
    if (span > BOUNCE_SIZE)
      span = BOUNCE_SIZE;
    span = (span + SS - 1) / SS * SS;
    size_t n = span - head;
    if (n > len)
      n = len;
    int partial = head || (head + n) % SS;
    if ((!wr || partial) && io_all(fd, 0, a, bounce, span))
      return -1;
    if (wr) {
      memcpy(bounce + head, buf, n);
      if (io_all(fd, 1, a, bounce, span))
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

static struct pnode *node_at(uint64_t off, size_t len) {
  for (unsigned i = 0; i < npnodes; i++)
    if (off >= pnodes[i].start && off - pnodes[i].start + len <= pnodes[i].size)
      return &pnodes[i];
  return NULL;
}

static int vd_read(void *ctx, uint64_t off, void *buf, size_t len) {
  (void)ctx;
  struct pnode *n = node_at(off, len);
  return n ? aligned_io(n->fd, 0, off - n->start, buf, len) : -1;
}

static int vd_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  (void)ctx;
  struct pnode *n = node_at(off, len);
  if (!n || !n->writable)
    return -1;
  if (aligned_io(n->fd, 1, off - n->start, (uint8_t *)buf, len) || fdatasync(n->fd))
    return -1;
  return 0;
}

static int open_part_node(const char *dir, const char *name, int want_rw,
                          int *got_rw, uint64_t *size) {
  char path[300];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  int fd = -1;
  *got_rw = 0;
  if (want_rw) {
    fd = open(path, O_RDWR | O_CLOEXEC | O_DIRECT);
    if (fd < 0 && errno == EINVAL)
      fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd >= 0)
      *got_rw = 1;
  }
  if (fd < 0) {
    fd = open(path, O_RDONLY | O_CLOEXEC | O_DIRECT);
    if (fd < 0 && errno == EINVAL)
      fd = open(path, O_RDONLY | O_CLOEXEC);
  }
  if (fd < 0)
    return -1;
  struct stat st;
  if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode))
    *size = (uint64_t)st.st_size;
  else if (ioctl(fd, BLKGETSIZE64, size)) {
    close(fd);
    return -1;
  }
  return fd;
}

static struct abl_disk vdisk;

static int open_all_parts(struct abl_ctx *c, const char *dir,
                          const struct abl_facts *facts) {
  if (!bounce && posix_memalign((void **)&bounce, 4096, BOUNCE_SIZE))
    return 0;
  memset(&vgpt, 0, sizeof vgpt);
  npnodes = 0;
  uint64_t lba = ALIGN_LBA;
  for (unsigned i = 0; i < N_BL_PARTS; i++) {
    uint64_t size = 0;
    int got_rw = 0;
    /* frp_persist and desktop_security_persist stay read-only from bootloader fastboot. */
    int want_rw = strcmp(bl_parts[i], "frp_persist") != 0 &&
                  strcmp(bl_parts[i], "desktop_security_persist") != 0;
    int fd = open_part_node(dir, bl_parts[i], want_rw, &got_rw, &size);
    if (fd < 0)
      continue;
    if (size < SS || size % SS) {
      close(fd);
      continue;
    }
    pnodes[npnodes] = (struct pnode){fd, got_rw, lba * SS, size};
    struct gpt_part *p = &vgpt.part[vgpt.count++];
    snprintf(p->name, sizeof p->name, "%s", bl_parts[i]);
    p->first_lba = lba;
    p->last_lba = lba + size / SS - 1;
    p->index = ++npnodes;
    lba = (p->last_lba + 1 + ALIGN_LBA - 1) / ALIGN_LBA * ALIGN_LBA + ALIGN_LBA;
  }
  if (!gpt_find(&vgpt, "misc") || !gpt_find(&vgpt, "boot_a") || !gpt_find(&vgpt, "vbmeta_a"))
    return 0;
  vdisk = (struct abl_disk){NULL, lba * SS, SS, vd_read, vd_write};
  return abl_open_parts(c, &vdisk, &vgpt, abl_trusted_keys,
                        abl_trusted_key_count, facts) == ABL_OK;
}

/* ------------------------------------------------------------------ */
/* Minimal 8x8 bitmap font + HDMI framebuffer renderer                 */
/* ------------------------------------------------------------------ */

struct fb_screen {
  int fd;
  uint32_t *px;
  size_t map_len;
  uint32_t w, h, stride_px;
};

static struct fb_screen g_fb = {.fd = -1};

/* Compact 5x7 ASCII font (0x20..0x7E) rendered at 2x scale (12x18 cells). */
static const uint8_t font5x7[][5] = {
  {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
  {0x00,0x00,0x5f,0x00,0x00}, /* '!' */
  {0x00,0x07,0x00,0x07,0x00}, /* '"' */
  {0x14,0x7f,0x14,0x7f,0x14}, /* '#' */
  {0x24,0x2a,0x7f,0x2a,0x12}, /* '$' */
  {0x23,0x13,0x08,0x64,0x62}, /* '%' */
  {0x36,0x49,0x55,0x22,0x50}, /* '&' */
  {0x00,0x05,0x03,0x00,0x00}, /* '\'' */
  {0x00,0x1c,0x22,0x41,0x00}, /* '(' */
  {0x00,0x41,0x22,0x1c,0x00}, /* ')' */
  {0x14,0x08,0x3e,0x08,0x14}, /* '*' */
  {0x08,0x08,0x3e,0x08,0x08}, /* '+' */
  {0x00,0x50,0x30,0x00,0x00}, /* ',' */
  {0x08,0x08,0x08,0x08,0x08}, /* '-' */
  {0x00,0x60,0x60,0x00,0x00}, /* '.' */
  {0x20,0x10,0x08,0x04,0x02}, /* '/' */
  {0x3e,0x51,0x49,0x45,0x3e}, /* '0' */
  {0x00,0x42,0x7f,0x40,0x00}, /* '1' */
  {0x42,0x61,0x51,0x49,0x46}, /* '2' */
  {0x21,0x41,0x45,0x4b,0x31}, /* '3' */
  {0x18,0x14,0x12,0x7f,0x10}, /* '4' */
  {0x27,0x45,0x45,0x45,0x39}, /* '5' */
  {0x3c,0x4a,0x49,0x49,0x30}, /* '6' */
  {0x01,0x71,0x09,0x05,0x03}, /* '7' */
  {0x36,0x49,0x49,0x49,0x36}, /* '8' */
  {0x06,0x49,0x49,0x29,0x1e}, /* '9' */
  {0x00,0x36,0x36,0x00,0x00}, /* ':' */
  {0x00,0x56,0x36,0x00,0x00}, /* ';' */
  {0x08,0x14,0x22,0x41,0x00}, /* '<' */
  {0x14,0x14,0x14,0x14,0x14}, /* '=' */
  {0x00,0x41,0x22,0x14,0x08}, /* '>' */
  {0x02,0x01,0x51,0x09,0x06}, /* '?' */
  {0x32,0x49,0x79,0x41,0x3e}, /* '@' */
  {0x7e,0x11,0x11,0x11,0x7e}, /* 'A' */
  {0x7f,0x49,0x49,0x49,0x36}, /* 'B' */
  {0x3e,0x41,0x41,0x41,0x22}, /* 'C' */
  {0x7f,0x41,0x41,0x22,0x1c}, /* 'D' */
  {0x7f,0x49,0x49,0x49,0x41}, /* 'E' */
  {0x7f,0x09,0x09,0x09,0x01}, /* 'F' */
  {0x3e,0x41,0x49,0x49,0x7a}, /* 'G' */
  {0x7f,0x08,0x08,0x08,0x7f}, /* 'H' */
  {0x00,0x41,0x7f,0x41,0x00}, /* 'I' */
  {0x20,0x40,0x41,0x3f,0x01}, /* 'J' */
  {0x7f,0x08,0x14,0x22,0x41}, /* 'K' */
  {0x7f,0x40,0x40,0x40,0x40}, /* 'L' */
  {0x7f,0x02,0x0c,0x02,0x7f}, /* 'M' */
  {0x7f,0x04,0x08,0x10,0x7f}, /* 'N' */
  {0x3e,0x41,0x41,0x41,0x3e}, /* 'O' */
  {0x7f,0x09,0x09,0x09,0x06}, /* 'P' */
  {0x3e,0x41,0x51,0x21,0x5e}, /* 'Q' */
  {0x7f,0x09,0x19,0x29,0x46}, /* 'R' */
  {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
  {0x01,0x01,0x7f,0x01,0x01}, /* 'T' */
  {0x3f,0x40,0x40,0x40,0x3f}, /* 'U' */
  {0x1f,0x20,0x40,0x20,0x1f}, /* 'V' */
  {0x3f,0x40,0x38,0x40,0x3f}, /* 'W' */
  {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
  {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
  {0x61,0x51,0x49,0x45,0x43}, /* 'Z' */
  {0x00,0x7f,0x41,0x41,0x00}, /* '[' */
  {0x02,0x04,0x08,0x10,0x20}, /* '\\' */
  {0x00,0x41,0x41,0x7f,0x00}, /* ']' */
  {0x04,0x02,0x01,0x02,0x04}, /* '^' */
  {0x40,0x40,0x40,0x40,0x40}, /* '_' */
  {0x00,0x01,0x02,0x04,0x00}, /* '`' */
  {0x20,0x54,0x54,0x54,0x78}, /* 'a' */
  {0x7f,0x48,0x44,0x44,0x38}, /* 'b' */
  {0x38,0x44,0x44,0x44,0x20}, /* 'c' */
  {0x38,0x44,0x44,0x48,0x7f}, /* 'd' */
  {0x38,0x54,0x54,0x54,0x18}, /* 'e' */
  {0x08,0x7e,0x09,0x01,0x02}, /* 'f' */
  {0x0c,0x52,0x52,0x52,0x3e}, /* 'g' */
  {0x7f,0x08,0x04,0x04,0x78}, /* 'h' */
  {0x00,0x44,0x7d,0x40,0x00}, /* 'i' */
  {0x20,0x40,0x44,0x3d,0x00}, /* 'j' */
  {0x7f,0x10,0x28,0x44,0x00}, /* 'k' */
  {0x00,0x41,0x7f,0x40,0x00}, /* 'l' */
  {0x7c,0x04,0x18,0x04,0x78}, /* 'm' */
  {0x7c,0x08,0x04,0x04,0x78}, /* 'n' */
  {0x38,0x44,0x44,0x44,0x38}, /* 'o' */
  {0x7c,0x14,0x14,0x14,0x08}, /* 'p' */
  {0x08,0x14,0x14,0x18,0x7c}, /* 'q' */
  {0x7c,0x08,0x04,0x04,0x08}, /* 'r' */
  {0x48,0x54,0x54,0x54,0x20}, /* 's' */
  {0x04,0x3f,0x44,0x40,0x20}, /* 't' */
  {0x3c,0x40,0x40,0x20,0x7c}, /* 'u' */
  {0x1c,0x20,0x40,0x20,0x1c}, /* 'v' */
  {0x3c,0x40,0x30,0x40,0x3c}, /* 'w' */
  {0x44,0x28,0x10,0x28,0x44}, /* 'x' */
  {0x0c,0x50,0x50,0x50,0x3c}, /* 'y' */
  {0x44,0x64,0x54,0x4c,0x44}, /* 'z' */
  {0x00,0x08,0x36,0x41,0x00}, /* '{' */
  {0x00,0x00,0x7f,0x00,0x00}, /* '|' */
  {0x00,0x41,0x36,0x08,0x00}, /* '}' */
  {0x08,0x04,0x08,0x10,0x08}, /* '~' */
};

static void fb_open_screen(void) {
  /* Android's ueventd puts the framebuffer in /dev/graphics, not in /dev. */
  int fd = open("/dev/graphics/fb0", O_RDWR | O_CLOEXEC);
  if (fd < 0 && errno == ENOENT)
    fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    bl_log("no menu on the screen: cannot open the framebuffer: %s", strerror(errno));
    return;
  }
  struct fb_var_screeninfo v;
  struct fb_fix_screeninfo f;
  if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f) ||
      v.bits_per_pixel != 32 || !f.smem_len) {
    bl_log("no menu on the screen: unusable framebuffer: %s", strerror(errno));
    close(fd);
    return;
  }
  /* Recovery, stopped just before this, may still own the display. Take it back. */
  int r = -1;
  v.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
  for (int i = 0; i < 50 && (r = ioctl(fd, FBIOPUT_VSCREENINFO, &v)); i++)
    usleep(100000);
  if (r)
    bl_log("the menu may stay invisible: cannot set the display mode: %s", strerror(errno));
  ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK);
  void *m = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (m == MAP_FAILED) {
    bl_log("no menu on the screen: cannot map the framebuffer: %s", strerror(errno));
    close(fd);
    return;
  }
  g_fb.fd = fd;
  g_fb.px = m;
  g_fb.map_len = f.smem_len;
  g_fb.w = v.xres;
  g_fb.h = v.yres;
  g_fb.stride_px = f.line_length / 4;
  bl_log("menu on the screen: %ux%u", v.xres, v.yres);
}

static void fb_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t col) {
  if (!g_fb.px)
    return;
  for (uint32_t j = 0; j < h && y + j < g_fb.h; j++) {
    uint32_t *row = g_fb.px + (y + j) * g_fb.stride_px;
    for (uint32_t i = 0; i < w && x + i < g_fb.w; i++)
      row[x + i] = col;
  }
}

static void fb_draw_text(uint32_t x, uint32_t y, const char *s, uint32_t fg,
                         uint32_t bg, int scale) {
  if (!g_fb.px || !s)
    return;
  uint32_t cx = x;
  for (; *s; s++) {
    unsigned char ch = (unsigned char)*s;
    if (ch == '\n') {
      cx = x;
      y += (uint32_t)(9 * scale);
      continue;
    }
    if (ch < 0x20 || ch > 0x7e)
      ch = '?';
    const uint8_t *glyph = font5x7[ch - 0x20];
    fb_fill(cx, y, (uint32_t)(6 * scale), (uint32_t)(8 * scale), bg);
    for (int col = 0; col < 5; col++) {
      for (int row = 0; row < 7; row++) {
        if (glyph[col] & (1u << row))
          fb_fill(cx + (uint32_t)(col * scale), y + (uint32_t)(row * scale),
                  (uint32_t)scale, (uint32_t)scale, fg);
      }
    }
    cx += (uint32_t)(6 * scale);
    if (cx + (uint32_t)(6 * scale) >= g_fb.w)
      break;
  }
}

/* ------------------------------------------------------------------ */
/* Evdev physical input (USB keyboard + DualShock 4 / DualSense)       */
/* ------------------------------------------------------------------ */

#define MAX_EVDEV 16
static int ev_fds[MAX_EVDEV];
static char ev_names[MAX_EVDEV][32];
static int n_ev_fds;
static int input_on; /* set by the first scan; headless runs never scan */
static time_t input_scanned;

/* Follow /dev/input: a controller or keyboard may be connected at any time.
 * Unplugged devices are dropped, new ones are opened. */
static void input_scan(void) {
  input_on = 1;
  input_scanned = time(NULL);
  for (int i = 0; i < n_ev_fds;) {
    int version;
    if (ioctl(ev_fds[i], EVIOCGVERSION, &version) == 0) {
      i++;
      continue;
    }
    close(ev_fds[i]);
    n_ev_fds--;
    ev_fds[i] = ev_fds[n_ev_fds];
    memcpy(ev_names[i], ev_names[n_ev_fds], sizeof ev_names[i]);
  }
  DIR *d = opendir("/dev/input");
  if (!d)
    return;
  struct dirent *de;
  while ((de = readdir(d)) && n_ev_fds < MAX_EVDEV) {
    if (strncmp(de->d_name, "event", 5) || strlen(de->d_name) >= sizeof ev_names[0])
      continue;
    int known = 0;
    for (int i = 0; i < n_ev_fds; i++)
      known |= !strcmp(ev_names[i], de->d_name);
    if (known)
      continue;
    char path[300];
    snprintf(path, sizeof path, "/dev/input/%s", de->d_name);
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) {
      snprintf(ev_names[n_ev_fds], sizeof ev_names[0], "%s", de->d_name);
      ev_fds[n_ev_fds++] = fd;
    }
  }
  closedir(d);
}

enum bl_key { BL_KEY_NONE, BL_KEY_UP, BL_KEY_DOWN, BL_KEY_SELECT, BL_KEY_BACK };

static enum bl_key input_poll(void) {
  struct input_event ev;
  if (input_on && time(NULL) != input_scanned)
    input_scan();
  for (int i = 0; i < n_ev_fds; i++) {
    while (read(ev_fds[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
      if (ev.type == EV_KEY && ev.value == 1) {
        switch (ev.code) {
        case KEY_UP:
        case KEY_W:
        case KEY_VOLUMEUP:
        case BTN_DPAD_UP:
          return BL_KEY_UP;
        case KEY_DOWN:
        case KEY_S:
        case KEY_VOLUMEDOWN:
        case BTN_DPAD_DOWN:
          return BL_KEY_DOWN;
        case KEY_ENTER:
        case KEY_KPENTER:
        case KEY_SPACE:
        case KEY_POWER:
        case BTN_SOUTH:
          return BL_KEY_SELECT;
        case KEY_ESC:
        case KEY_BACKSPACE:
        case BTN_EAST:
          return BL_KEY_BACK;
        default:
          break;
        }
      } else if (ev.type == EV_ABS && ev.code == ABS_HAT0Y) {
        if (ev.value < 0)
          return BL_KEY_UP;
        if (ev.value > 0)
          return BL_KEY_DOWN;
      }
    }
  }
  return BL_KEY_NONE;
}

/* ------------------------------------------------------------------ */
/* UI rendering                                                        */
/* ------------------------------------------------------------------ */

static void local_ipv4(char *out, size_t cap) {
  snprintf(out, cap, "none");
  struct ifaddrs *ifa = NULL;
  if (getifaddrs(&ifa))
    return;
  for (struct ifaddrs *i = ifa; i; i = i->ifa_next) {
    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET)
      continue;
    struct in_addr a = ((struct sockaddr_in *)i->ifa_addr)->sin_addr;
    if ((ntohl(a.s_addr) >> 24) == 127)
      continue;
    inet_ntop(AF_INET, &a, out, (socklen_t)cap);
    break;
  }
  freeifaddrs(ifa);
}

enum ui_screen { UI_MAIN, UI_INFO, UI_DIAG };

static int cur_slot_of(const struct abl_ctx *c) {
  for (unsigned i = 0; i < c->ctrl.nb_slot; i++)
    if (!memcmp(c->ctrl.slot_suffix, ab_suffix((int)i), 3))
      return (int)i;
  return 0;
}

/* How this start was verified, from ps4-abl's bootconfig. */
static enum abl_vbstate started_as = VB_ORANGE;
static int android_refused;

static enum abl_vbstate shown_state(const struct abl_ctx *c) {
  if (android_refused)
    return VB_RED;
  if (c->state.flags & ABL_FLAG_UNLOCKED)
    return VB_ORANGE;
  if (started_as != VB_ORANGE)
    return started_as;
  /* Locked in this menu: locking verified the slot, so its key is known. */
  return c->key_channel == ABL_CHANNEL_NONE ? VB_YELLOW : VB_GREEN;
}

static void render_ui(struct abl_ctx *c, const struct menu *m,
                      enum ui_screen scr, const char *ip_str, int fb_connected,
                      const char *confirm_q, int confirm_yes) {
  if (!g_fb.px)
    return;
  const int unlocked = (c->state.flags & ABL_FLAG_UNLOCKED) != 0;
  int frp_allowed = 0;
  abl_frp_unlock_allowed(c, &frp_allowed);
  const int slot = cur_slot_of(c);

  const uint32_t bg = 0x0010141c;
  const uint32_t panel = 0x0019202c;
  static const uint32_t colors[] = {0x002ecc71, 0x00f1c40f, 0x00e67e22, 0x00e74c3c};
  static const char *const labels[] = {"GREEN (verified)", "YELLOW (public test key)",
                                       "ORANGE (unverified)", "RED (Android refused)"};
  const enum abl_vbstate vbs = shown_state(c);
  const uint32_t accent = colors[vbs];
  const uint32_t fg = 0x00edf2f7;
  const uint32_t dim = 0x0094a3b8;
  const uint32_t sel_bg = 0x002563eb;
  const uint32_t warn_bg = 0x007f1d1d;

  fb_fill(0, 0, g_fb.w, g_fb.h, bg);
  fb_fill(0, 0, g_fb.w, 64, accent);
  fb_draw_text(32, 20, "PS4 ANDROID BOOTLOADER (ps4-abl-2.0)  [KEXEC ONLY]",
               0x00000000, accent, 3);

  char line[256];
  uint32_t y = 88;
  fb_fill(28, y - 8, g_fb.w - 56, 250, panel);

  snprintf(line, sizeof line, "Product:       PlayStation 4 (ps4_android)   Model: %s (%s)",
           c->facts.model ? c->facts.model : "PS4",
           c->facts.southbridge ? c->facts.southbridge : "unknown");
  fb_draw_text(44, y, line, fg, panel, 2); y += 26;

  snprintf(line, sizeof line, "Bootloader:    %s   Channel: %s   Active Slot: %s (prio=%u tries=%u ok=%u)",
           ABL_VERSION_STRING, abl_channel_name(c->state.channel), ab_suffix(slot),
           c->ctrl.slot[slot].priority, c->ctrl.slot[slot].tries_remaining,
           c->ctrl.slot[slot].successful_boot);
  fb_draw_text(44, y, line, fg, panel, 2); y += 26;

  snprintf(line, sizeof line, "Slot Health:   _a[p=%u t=%u ok=%u]   _b[p=%u t=%u ok=%u]   Merge: %u",
           c->ctrl.slot[0].priority, c->ctrl.slot[0].tries_remaining,
           c->ctrl.slot[0].successful_boot,
           c->ctrl.slot[1].priority, c->ctrl.slot[1].tries_remaining,
           c->ctrl.slot[1].successful_boot, c->ctrl.merge_status);
  fb_draw_text(44, y, line, dim, panel, 2); y += 26;

  snprintf(line, sizeof line, "Device State:  %s   Verified Boot: %s   OEM Unlock Allowed: %s",
           unlocked ? "UNLOCKED" : "LOCKED",
           labels[vbs],
           frp_allowed ? "YES" : "NO");
  fb_draw_text(44, y, line, accent, panel, 2); y += 26;

  snprintf(line, sizeof line, "Security:      Software AVB (Linux kexec bootloader, no hardware RoT)");
  fb_draw_text(44, y, line, dim, panel, 2); y += 26;

  snprintf(line, sizeof line, "Network:       %s   Fastboot: %s (%s, is-userspace=no)",
           ip_str, m->fastboot_addr, fb_connected ? "CONNECTED" : "LISTENING");
  fb_draw_text(44, y, line, fg, panel, 2); y += 26;

  snprintf(line, sizeof line, "Status:        %s", last_status);
  fb_draw_text(44, y, line, dim, panel, 2);

  if (vbs != VB_GREEN) {
    fb_fill(28, 334, g_fb.w - 56, 28, accent);
    fb_draw_text(44, 340, abl_vbstate_warning(vbs), 0x00000000, accent, 2);
  }

  y = 368;
  if (confirm_q) {
    fb_fill(64, y, g_fb.w - 128, 220, warn_bg);
    fb_draw_text(88, y + 20, "SECURITY CONFIRMATION REQUIRED", 0x00ffffff, warn_bg, 3);
    fb_draw_text(88, y + 66, confirm_q, 0x00fecaca, warn_bg, 2);
    fb_draw_text(88, y + 104, "Up/Down to choose, Enter/Cross to confirm:", fg, warn_bg, 2);
    fb_draw_text(108, y + 144, confirm_yes ? "> YES - Confirm and wipe userdata" : "  YES - Confirm and wipe userdata",
                 fg, confirm_yes ? sel_bg : warn_bg, 2);
    fb_draw_text(108, y + 176, !confirm_yes ? "> NO  - Cancel operation" : "  NO  - Cancel operation",
                 fg, !confirm_yes ? sel_bg : warn_bg, 2);
    return;
  }

  if (scr == UI_INFO) {
    fb_draw_text(44, y, "DEVICE INFORMATION (Enter/Esc to return)", accent, bg, 2); y += 34;
    snprintf(line, sizeof line, "Partitions: %u   VRAM: %u MiB   Boot count: %u   Kexec count: %u",
             c->gpt.count, c->state.vram_mb, c->diag.boot_count, c->diag.kexec_count);
    fb_draw_text(44, y, line, fg, bg, 2); y += 28;
    snprintf(line, sizeof line, "Last reason: %s   Last error: %d (%s)",
             c->diag.last_reason[0] ? c->diag.last_reason : "none",
             c->diag.last_error, abl_strerror(c->diag.last_error));
    fb_draw_text(44, y, line, fg, bg, 2); y += 28;
    fb_draw_text(44, y, "USB: PS4 xHCI controllers are host-only; Fastboot uses Ethernet TCP:5554",
                 dim, bg, 2);
    return;
  }

  if (scr == UI_DIAG) {
    fb_draw_text(44, y, "BOOT & KEXEC DIAGNOSTICS (Enter/Esc to return)", accent, bg, 2); y += 34;
    const char *p = c->diag.log[0] ? c->diag.log : "(no persistent diagnostic entries yet)";
    for (int row = 0; row < 14 && p && *p; row++) {
      const char *nl = strchr(p, '\n');
      size_t n = nl ? (size_t)(nl - p) : strlen(p);
      if (n >= sizeof line) n = sizeof line - 1;
      memcpy(line, p, n);
      line[n] = 0;
      fb_draw_text(44, y, line, dim, bg, 2);
      y += 24;
      p = nl ? nl + 1 : NULL;
    }
    return;
  }

  fb_draw_text(44, y, "SELECT ACTION (Up/Down + Enter or DualShock D-Pad + Cross):", dim, bg, 2);
  y += 36;
  for (int i = 0; i < MENU_COUNT; i++) {
    int selected = (i == m->sel);
    uint32_t row_bg = selected ? sel_bg : bg;
    fb_fill(40, y - 4, 520, 32, row_bg);
    snprintf(line, sizeof line, "%s %s", selected ? ">" : " ", menu_item_name(i));
    fb_draw_text(52, y, line, fg, row_bg, 2);
    y += 38;
  }
}

/* ------------------------------------------------------------------ */
/* Helpers: kexec, bootconfig/cmdline inheritance, sockets             */
/* ------------------------------------------------------------------ */

static char *slurp(const char *path) {
  FILE *f = fopen(path, "re");
  if (!f)
    return NULL;
  size_t cap = 4096, n = 0;
  char *s = malloc(cap);
  while (s) {
    size_t got = fread(s + n, 1, cap - n - 1, f);
    n += got;
    if (!got)
      break;
    if (n + 1 == cap) {
      char *t = realloc(s, cap *= 2);
      if (!t) { free(s); s = NULL; break; }
      s = t;
    }
  }
  fclose(f);
  if (s) s[n] = 0;
  return s;
}

static char *bc_get(const char *bc, const char *key) {
  size_t kl = strlen(key);
  for (const char *p = bc; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
    if (strncmp(p, key, kl) || (p[kl] != ' ' && p[kl] != '='))
      continue;
    const char *q = strchr(p + kl, '"');
    const char *end = q ? strchr(q + 1, '"') : NULL;
    if (!end)
      return NULL;
    return strndup(q + 1, (size_t)(end - q - 1));
  }
  return NULL;
}

static char *cl_word(const char *cl, const char *name) {
  size_t nl = strlen(name);
  for (const char *p = cl; p && *p;) {
    while (*p == ' ' || *p == '\n')
      p++;
    const char *end = p + strcspn(p, " \n");
    if ((size_t)(end - p) > nl && !strncmp(p, name, nl) && p[nl] == '=')
      return strndup(p, (size_t)(end - p));
    p = end;
  }
  return NULL;
}

static int memfd_with(const char *name, const void *data, size_t len) {
  int fd = (int)syscall(SYS_memfd_create, name, 0u);
  if (fd < 0)
    return -1;
  if (io_all(fd, 1, 0, (uint8_t *)data, len)) {
    close(fd);
    return -1;
  }
  return fd;
}

static int kexec_and_jump(const struct abl_boot *b, int dry_run) {
  if (dry_run) {
    printf("kexec-handoff target=%d slot=%s vbstate=%s kernel=%zu initrd=%zu\ncmdline=%s\n",
           (int)b->target, ab_suffix(b->slot),
           abl_vbstate_name(b->vbstate),
           b->kernel_size, b->initrd_size, b->cmdline);
    fflush(stdout);
    return 0;
  }
  sync();
  syscall(SYS_kexec_file_load, -1, -1, 0UL, NULL, (unsigned long)KEXEC_FILE_UNLOAD);
  int kfd = memfd_with("ps4-abl-kernel", b->kernel, b->kernel_size);
  int ifd = b->initrd_size ? memfd_with("ps4-abl-initrd", b->initrd, b->initrd_size) : -1;
  if (kfd < 0 || (b->initrd_size && ifd < 0)) {
    bl_log("cannot create memfd for kexec: %s", strerror(errno));
    if (kfd >= 0) close(kfd);
    if (ifd >= 0) close(ifd);
    return -1;
  }
  unsigned long flags = b->initrd_size ? 0 : KEXEC_FILE_NO_INITRAMFS;
  long r = syscall(SYS_kexec_file_load, kfd, ifd, strlen(b->cmdline) + 1, b->cmdline, flags);
  int err = errno;
  close(kfd);
  if (ifd >= 0) close(ifd);
  if (r) {
    bl_log("kexec_file_load failed: %s", strerror(err));
    return -1;
  }
  sync();
  reboot(LINUX_REBOOT_CMD_RESTART);
  return -1;
}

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

struct ui_cb_ctx {
  struct abl_ctx *c;
  struct menu *m;
  const char *ip_str;
  int auto_confirm; /* for headless automated host tests ONLY */
};

static int bl_ui_confirm(void *vctx, const char *question) {
  struct ui_cb_ctx *u = vctx;
  if (u->auto_confirm)
    return u->auto_confirm > 0 ? 1 : 0;
  if (!n_ev_fds)
    return 0;
  /* Keys pressed before the question was visible must not answer it. */
  while (input_poll() != BL_KEY_NONE)
    ;
  int yes = 0; /* default to NO for safety */
  render_ui(u->c, u->m, UI_MAIN, u->ip_str, 1, question, yes);
  for (int ticks = 0; ticks < 600; ticks++) { /* 60s timeout */
    enum bl_key k = input_poll();
    if (k == BL_KEY_UP || k == BL_KEY_DOWN) {
      yes = !yes;
      render_ui(u->c, u->m, UI_MAIN, u->ip_str, 1, question, yes);
    } else if (k == BL_KEY_SELECT) {
      render_ui(u->c, u->m, UI_MAIN, u->ip_str, 1, NULL, 0);
      return yes;
    } else if (k == BL_KEY_BACK) {
      render_ui(u->c, u->m, UI_MAIN, u->ip_str, 1, NULL, 0);
      return 0;
    }
    usleep(100000);
  }
  render_ui(u->c, u->m, UI_MAIN, u->ip_str, 1, NULL, 0);
  return 0;
}

static void bl_ui_status(void *vctx, const char *text) {
  struct ui_cb_ctx *u = vctx;
  snprintf(last_status, sizeof last_status, "%s", text ? text : "");
  bl_log("%s", last_status);
  render_ui(u->c, u->m, UI_MAIN, u->ip_str, 1, NULL, 0);
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

static struct abl_ctx ctx;
static struct abl_boot boot_img_out;
static char *g_bc, *g_cl, *g_model, *g_sb, *g_fw, *g_nc, *g_ip_arg;

static void bl_cleanup(void) {
  free(g_bc);
  free(g_cl);
  free(g_model);
  free(g_sb);
  free(g_fw);
  free(g_nc);
  free(g_ip_arg);
  abl_boot_free(&boot_img_out);
  free(bounce);
  if (g_fb.px)
    munmap(g_fb.px, g_fb.map_len);
  if (g_fb.fd >= 0)
    close(g_fb.fd);
  for (int i = 0; i < n_ev_fds; i++)
    close(ev_fds[i]);
  for (unsigned i = 0; i < npnodes; i++)
    close(pnodes[i].fd);
}

static int trigger_init_powerctl(const char *val) {
  pid_t pid = fork();
  if (pid == 0) {
    execl("/system/bin/setprop", "setprop", "sys.powerctl", val, (char *)NULL);
    _exit(127);
  }
  if (pid < 0)
    return -1;
  /* Wait briefly for init to shut us down; fallback to reboot syscall if needed. */
  sleep(5);
  return 0;
}

int main(int argc, char **argv) {
  const char *dir = "/dev/block/by-name";
  int port = FB_PORT, headless = 0, dry_run = 0, auto_confirm = 0, via_init = 0;
  /* fastboot has no authentication: with secure ADB only adb forward reaches it. */
  int local_only = 0;

  atexit(bl_cleanup);

  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--by-name") && i + 1 < argc) dir = argv[++i];
    else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--headless")) headless = 1;
    else if (!strcmp(argv[i], "--dry-run")) dry_run = 1;
    else if (!strcmp(argv[i], "--via-init")) via_init = 1;
    else if (!strcmp(argv[i], "--adb-secure") && i + 1 < argc) local_only = strcmp(argv[++i], "0") != 0;
    else if (!strcmp(argv[i], "--test-confirm-yes")) auto_confirm = 1;
    else if (!strcmp(argv[i], "--test-confirm-no")) auto_confirm = -1;
  }

  if (!dry_run)
    kmsg_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
  abl_log = bl_log;

  g_bc = slurp("/proc/bootconfig");
  g_cl = slurp("/proc/cmdline");
  g_model = g_bc ? bc_get(g_bc, "androidboot.ps4.model") : NULL;
  g_sb = g_bc ? bc_get(g_bc, "androidboot.ps4.southbridge") : NULL;
  g_fw = g_bc ? bc_get(g_bc, "androidboot.ps4.fw") : NULL;
  g_nc = g_cl ? cl_word(g_cl, "netconsole") : NULL;
  char *vb = g_bc ? bc_get(g_bc, "androidboot.verifiedbootstate") : NULL;
  char *refused = g_bc ? bc_get(g_bc, "androidboot.ps4.android_refused") : NULL;
  started_as = !vb ? VB_ORANGE : !strcmp(vb, "green") ? VB_GREEN
               : !strcmp(vb, "yellow") ? VB_YELLOW : VB_ORANGE;
  android_refused = refused && !strcmp(refused, "1");
  free(vb);
  free(refused);
  g_ip_arg = g_cl ? cl_word(g_cl, "ip") : NULL;
  char debug[512] = "";
  if (g_nc)
    snprintf(debug, sizeof debug, "%s%s%s", g_nc, g_ip_arg ? " " : "", g_ip_arg ? g_ip_arg : "");

  struct abl_facts facts = {
      .model = g_model ? g_model : "PS4",
      .southbridge = g_sb ? g_sb : "unknown",
      .fw_version = g_fw ? (unsigned)strtoul(g_fw, NULL, 10) : 0,
      .recovery_cmdline = g_ip_arg,
      .debug_cmdline = g_nc ? debug : NULL,
      .boot_reason = "bootloader",
      .bootloader_mode = 0,
  };

  if (!open_all_parts(&ctx, dir, &facts)) {
    bl_log("STOP: cannot open Android partitions in %s", dir);
    return 1;
  }

  if (!headless) {
    fb_open_screen();
    input_scan();
  }

  char ip_str[48], addr[64];
  local_ipv4(ip_str, sizeof ip_str);
  if (local_only)
    snprintf(addr, sizeof addr, "adb forward tcp:%d tcp:%d", port, port);
  else
    snprintf(addr, sizeof addr, "%s:%d", ip_str, port);

  int ls = socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  struct sockaddr_in sa = {0};
  sa.sin_family = AF_INET;
  sa.sin_port = htons((uint16_t)port);
  sa.sin_addr.s_addr = htonl(local_only ? INADDR_LOOPBACK : INADDR_ANY);
  setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  if (ls < 0 || bind(ls, (struct sockaddr *)&sa, sizeof sa) || listen(ls, 2)) {
    bl_log("fastboot TCP listen on %d failed: %s", port, strerror(errno));
    if (ls >= 0) close(ls);
    ls = -1;
  } else {
    bl_log("listening on %s", addr);
    if (dry_run) {
      printf("listening %d\n", port);
      fflush(stdout);
    }
  }

  struct menu m;
  menu_init(&m, &ctx, addr);
  struct ui_cb_ctx uctx = {&ctx, &m, ip_str, auto_confirm};
  struct fb_ui ui_active = {&uctx, NULL, bl_ui_status};
  enum ui_screen scr = UI_MAIN;
  render_ui(&ctx, &m, scr, ip_str, 0, NULL, 0);

  for (;;) {
    int choice = -1;
    struct fb_result fbres = {0};
    enum fb_exit fex = FB_EXIT_DISCONNECT;

    if (!headless) {
      enum bl_key k = input_poll();
      if (k != BL_KEY_NONE) {
        if (scr != UI_MAIN) {
          if (k == BL_KEY_SELECT || k == BL_KEY_BACK)
            scr = UI_MAIN;
        } else {
          if (k == BL_KEY_UP) menu_key(&m, MK_UP);
          else if (k == BL_KEY_DOWN) menu_key(&m, MK_DOWN);
          else if (k == BL_KEY_SELECT) choice = menu_key(&m, MK_SELECT);
        }
        render_ui(&ctx, &m, scr, ip_str, 0, NULL, 0);
      }
    }

    if (ls >= 0) {
      fd_set rd;
      struct timeval tv = {0, 100000};
      FD_ZERO(&rd);
      FD_SET(ls, &rd);
      if (select(ls + 1, &rd, NULL, NULL, &tv) > 0) {
        int s = accept(ls, NULL, NULL);
        if (s >= 0) {
          struct fb_io io = {&s, sock_read, sock_write};
          snprintf(last_status, sizeof last_status, "Fastboot client connected");
          render_ui(&ctx, &m, UI_MAIN, ip_str, 1, NULL, 0);
          if (input_on)
            input_scan();
          ui_active.confirm = (n_ev_fds || auto_confirm) ? bl_ui_confirm : NULL;
          fex = fb_serve_ex(&ctx, &io, &ui_active, &fbres);
          close(s);
          snprintf(last_status, sizeof last_status, "Fastboot client disconnected");
          render_ui(&ctx, &m, UI_MAIN, ip_str, 0, NULL, 0);
          switch (fex) {
          case FB_EXIT_CONTINUE:   choice = MENU_START; break;
          case FB_EXIT_BOOTLOADER: choice = MENU_BOOTLOADER; break;
          case FB_EXIT_RECOVERY:   choice = MENU_RECOVERY; break;
          case FB_EXIT_FASTBOOTD:  choice = MENU_FASTBOOTD; break;
          case FB_EXIT_RESCUE:     choice = MENU_RESCUE; break;
          case FB_EXIT_POWEROFF:   choice = MENU_POWEROFF; break;
          case FB_EXIT_BOOT_MEM:   break;
          default: break;
          }
        }
      }
    } else {
      usleep(100000);
    }

    if (fex == FB_EXIT_BOOT_MEM && fbres.boot_img) {
      if (via_init && !dry_run) {
        FILE *tf = fopen("/tmp/ps4-fastboot-boot.img", "wb");
        if (tf && fwrite(fbres.boot_img, 1, fbres.boot_img_size, tf) == fbres.boot_img_size) {
          fclose(tf);
          free(fbres.boot_img);
          if (ls >= 0) close(ls);
          trigger_init_powerctl("reboot,fastboot_boot");
          return 0;
        }
        if (tf) fclose(tf);
      }
      int r = abl_load_memory_boot(&ctx, fbres.boot_img, fbres.boot_img_size,
                                   cur_slot_of(&ctx), &boot_img_out);
      free(fbres.boot_img);
      if (r == ABL_OK) {
        ctx.diag.kexec_count++;
        abl_diag_record(&ctx, "fastboot boot -> kexec", boot_img_out.slot, TARGET_NORMAL, ABL_OK);
        abl_commit_diag(&ctx);
        if (ls >= 0) close(ls);
        int jr = kexec_and_jump(&boot_img_out, dry_run);
        abl_boot_free(&boot_img_out);
        return jr ? 1 : 0;
      }
      snprintf(last_status, sizeof last_status, "fastboot boot failed: %s", abl_strerror(r));
      render_ui(&ctx, &m, UI_MAIN, ip_str, 0, NULL, 0);
      continue;
    }

    if (choice < 0)
      continue;

    if (choice == MENU_DEVICE_INFO) {
      scr = UI_INFO;
      render_ui(&ctx, &m, scr, ip_str, 0, NULL, 0);
      continue;
    }
    if (choice == MENU_DIAGNOSTICS) {
      scr = UI_DIAG;
      render_ui(&ctx, &m, scr, ip_str, 0, NULL, 0);
      continue;
    }
    if (choice == MENU_SWITCH_SLOT) {
      if (!(ctx.state.flags & ABL_FLAG_UNLOCKED)) {
        snprintf(last_status, sizeof last_status, "Slot switch refused: bootloader is LOCKED");
      } else if (ab_is_snapshot_active(&ctx.ctrl)) {
        snprintf(last_status, sizeof last_status, "Slot switch refused: snapshot merge active");
      } else {
        int next = (cur_slot_of(&ctx) + 1) % (int)ctx.ctrl.nb_slot;
        int r = abl_set_active(&ctx, next);
        snprintf(last_status, sizeof last_status, r ? "Slot switch failed" : "Active slot set to %s",
                 ab_suffix(next));
      }
      render_ui(&ctx, &m, UI_MAIN, ip_str, 0, NULL, 0);
      continue;
    }
    if (choice == MENU_POWEROFF) {
      bl_log("power off requested");
      if (ls >= 0) close(ls);
      if (dry_run) {
        printf("poweroff\n");
        return 0;
      }
      if (via_init) {
        trigger_init_powerctl("shutdown,userrequested");
        return 0;
      }
      sync();
      reboot(LINUX_REBOOT_CMD_POWER_OFF);
      return 0;
    }

    if (via_init && !dry_run) {
      /* Delegate kexec_file_load exclusively to ps4-abl-kexec (kexec_loader domain)
       * through Android init's shutdown trigger, preserving SELinux neverallow. */
      const char *pctl = "reboot";
      if (choice == MENU_START) {
        if (abl_wipe_owed(&ctx)) {
          /* ps4-abl-kexec turns the owed wipe into recovery --wipe_data. */
          pctl = "reboot,recovery";
        } else {
          abl_set_bcb_command(&ctx, "", NULL);
          pctl = "reboot,userrequested";
        }
      } else if (choice == MENU_BOOTLOADER) {
        abl_set_bcb_command(&ctx, "bootonce-bootloader", NULL);
        pctl = "reboot,bootloader";
      } else if (choice == MENU_RECOVERY) {
        abl_request_recovery(&ctx, "recovery\n");
        pctl = "reboot,recovery";
      } else if (choice == MENU_FASTBOOTD) {
        abl_request_recovery(&ctx, "recovery\n--fastboot\n");
        pctl = "reboot,fastboot";
      } else if (choice == MENU_RESCUE) {
        abl_set_bcb_command(&ctx, "boot-rescue", NULL);
        pctl = "reboot,rescue";
      }
      if (ls >= 0) close(ls);
      trigger_init_powerctl(pctl);
      return 0;
    }

    /* All remaining choices execute an exclusive kexec transition. */
    enum boot_target target = TARGET_NORMAL;
    int slot = cur_slot_of(&ctx);
    ctx.facts.bootloader_mode = 0;

    if (choice == MENU_START) {
      /* Honour pending wipe if lock state just changed! */
      if (abl_wipe_owed(&ctx)) {
        struct boot_choice ch;
        if (abl_decide(&ctx, &ch)) {
          snprintf(last_status, sizeof last_status, "misc is not writable; staying in bootloader");
          render_ui(&ctx, &m, UI_MAIN, ip_str, 0, NULL, 0);
          if (dry_run)
            return 1;
          continue;
        }
        target = ch.target;
        slot = ch.slot;
        ctx.facts.boot_reason = "wipe_data";
      } else {
        struct boot_choice ch;
        abl_set_bcb_command(&ctx, "", NULL);
        ab_choose(&ctx.ctrl, &ctx.bcb, &ch);
        if (ch.ctrl_changed)
          abl_commit_misc(&ctx, 0, 1, 0);
        target = ch.target;
        slot = ch.slot;
        ctx.facts.boot_reason = ch.reason ? ch.reason : "reboot";
      }
    } else if (choice == MENU_BOOTLOADER) {
      abl_set_bcb_command(&ctx, "", NULL);
      ctx.facts.bootloader_mode = 1;
      ctx.facts.boot_reason = "bootloader";
      target = TARGET_RECOVERY;
    } else if (choice == MENU_RECOVERY) {
      abl_request_recovery(&ctx, "recovery\n");
      ctx.facts.boot_reason = "recovery";
      target = TARGET_RECOVERY;
    } else if (choice == MENU_FASTBOOTD) {
      abl_request_recovery(&ctx, "recovery\n--fastboot\n");
      ctx.facts.boot_reason = "fastboot";
      target = TARGET_RECOVERY;
    } else if (choice == MENU_RESCUE) {
      abl_set_bcb_command(&ctx, "boot-rescue", NULL);
      ctx.facts.boot_reason = "rescue";
      target = TARGET_RECOVERY;
    }

    int r = abl_load(&ctx, target, slot, &boot_img_out);
    if (r != ABL_OK) {
      /* Failed kexec load: stay inside usable bootloader maintenance mode! */
      snprintf(last_status, sizeof last_status, "Load failed (%s); staying in bootloader",
               abl_strerror(r));
      abl_diag_record(&ctx, last_status, slot, target, r);
      abl_commit_diag(&ctx);
      render_ui(&ctx, &m, UI_MAIN, ip_str, 0, NULL, 0);
      if (dry_run) {
        printf("load-failed %s\n", abl_strerror(r));
        return 1;
      }
      continue;
    }

    ctx.diag.kexec_count++;
    abl_diag_record(&ctx, ctx.facts.bootloader_mode ? "bootloader -> bootloader (kexec)"
                                                    : (target == TARGET_NORMAL
                                                           ? "bootloader -> android (kexec)"
                                                           : "bootloader -> recovery (kexec)"),
                    boot_img_out.slot,
                    ctx.facts.bootloader_mode ? TARGET_BOOTLOADER : target, ABL_OK);
    abl_commit_diag(&ctx);

    if (ls >= 0) close(ls);
    int jr = kexec_and_jump(&boot_img_out, dry_run);
    abl_boot_free(&boot_img_out);
    return jr ? 1 : 0;
  }
}
