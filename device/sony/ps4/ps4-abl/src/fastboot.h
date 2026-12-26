/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Bootloader fastboot (system/core/fastboot/README.md), TCP protocol v1:
 * "FB01" handshake, then packets framed by an 8-byte big-endian length.
 *
 * Supported: getvar (incl. all), download, flash (raw and sparse), erase,
 * set_active, reboot / reboot-bootloader / reboot-recovery / reboot-fastboot,
 * continue, powerdown, flashing lock / unlock / get_unlock_ability,
 * oem vram <MiB>, oem cmdline <text> (unlocked only).
 * Locked: flash, erase, set_active and oem changes are refused.
 */
#ifndef ABL_FASTBOOT_H
#define ABL_FASTBOOT_H

#include "boot.h"

#define FB_MAX_DOWNLOAD (256u << 20)
#define FB_PORT 5554

/* Byte stream; read must fill buf completely (0) or fail (-1). */
struct fb_io {
  void *ctx;
  int (*read)(void *ctx, void *buf, size_t len);
  int (*write)(void *ctx, const void *buf, size_t len);
};

/* Console-side hooks (physical presence, status display). */
struct fb_ui {
  void *ctx;
  /* Ask the person at the console; 1 = confirmed. NULL = no input device:
   * flashing lock/unlock is then refused. */
  int (*confirm)(void *ctx, const char *question);
  void (*status)(void *ctx, const char *text);
};

enum fb_exit {
  FB_EXIT_DISCONNECT, /* client went away: stay in bootloader mode */
  FB_EXIT_CONTINUE,   /* reboot / continue: boot Android */
  FB_EXIT_BOOTLOADER, /* reboot-bootloader */
  FB_EXIT_RECOVERY,   /* reboot-recovery */
  FB_EXIT_FASTBOOTD,  /* reboot-fastboot: recovery with fastbootd */
  FB_EXIT_RESCUE,     /* reboot-rescue: recovery in rescue mode */
  FB_EXIT_POWEROFF,
  FB_EXIT_BOOT_MEM,   /* fastboot boot: caller boots out->boot_img via kexec */
};

/* Optional extra output for fb_serve_ex (ownership of boot_img transfers to caller). */
struct fb_result {
  uint8_t *boot_img;
  size_t boot_img_size;
};

/* Serve one client connection until it disconnects or asks to leave. */
enum fb_exit fb_serve(struct abl_ctx *c, const struct fb_io *io,
                      const struct fb_ui *ui);
enum fb_exit fb_serve_ex(struct abl_ctx *c, const struct fb_io *io,
                         const struct fb_ui *ui, struct fb_result *out);

#endif
