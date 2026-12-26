/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Bootloader menu: a cursor over a fixed list, driven by up/down/select from
 * whatever input the platform has (DualShock on the PS4). The text is
 * rendered for a notification-sized display. fastboot runs alongside it.
 */
#ifndef ABL_MENU_H
#define ABL_MENU_H

#include "boot.h"

enum menu_item {
  MENU_START,       /* boot Android (active slot) */
  MENU_BOOTLOADER,  /* restart bootloader */
  MENU_RECOVERY,    /* recovery mode */
  MENU_FASTBOOTD,   /* recovery with fastbootd */
  MENU_RESCUE,      /* rescue mode */
  MENU_SWITCH_SLOT, /* make the other slot active (unlocked only) */
  MENU_DEVICE_INFO, /* display device & security information */
  MENU_DIAGNOSTICS, /* display persistent boot/kexec diagnostics */
  MENU_POWEROFF,    /* power off */
  MENU_COUNT
};

enum menu_key { KEY_NONE, KEY_UP, KEY_DOWN, KEY_SELECT };

struct menu {
  struct abl_ctx *c;
  int sel;
  char fastboot_addr[64]; /* "192.0.2.13:5554", or "" */
};

void menu_init(struct menu *m, struct abl_ctx *c, const char *fastboot_addr);
/* Apply a key. Returns the chosen item on KEY_SELECT, else -1. */
int menu_key(struct menu *m, enum menu_key k);
/* Header + the selected entry, newline separated. */
void menu_render(const struct menu *m, char *out, size_t cap);
const char *menu_item_name(int item);

#endif
