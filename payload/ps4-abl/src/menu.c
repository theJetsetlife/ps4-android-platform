/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdio.h>
#include <string.h>

#include "menu.h"

static const char *const names[MENU_COUNT] = {
    "Start Android", "Restart bootloader", "Recovery mode",
    "FastbootD (userspace)", "Rescue mode", "Select active slot",
    "Device information", "Boot diagnostics", "Power off"};

const char *menu_item_name(int item) {
  return item >= 0 && item < MENU_COUNT ? names[item] : "?";
}

void menu_init(struct menu *m, struct abl_ctx *c, const char *fastboot_addr) {
  memset(m, 0, sizeof *m);
  m->c = c;
  snprintf(m->fastboot_addr, sizeof m->fastboot_addr, "%s",
           fastboot_addr ? fastboot_addr : "");
}

static int available(const struct menu *m, int item) {
  if (item == MENU_SWITCH_SLOT)
    return (m->c->state.flags & ABL_FLAG_UNLOCKED) && m->c->ctrl.nb_slot > 1;
  return 1;
}

int menu_key(struct menu *m, enum menu_key k) {
  int step = k == KEY_UP ? -1 : k == KEY_DOWN ? 1 : 0;
  if (step) {
    do
      m->sel = (m->sel + step + MENU_COUNT) % MENU_COUNT;
    while (!available(m, m->sel));
    return -1;
  }
  return k == KEY_SELECT ? m->sel : -1;
}

void menu_render(const struct menu *m, char *out, size_t cap) {
  const struct abl_ctx *c = m->c;
  int slot = 0;
  for (unsigned i = 0; i < c->ctrl.nb_slot; i++)
    if (!memcmp(c->ctrl.slot_suffix, ab_suffix((int)i), 3))
      slot = (int)i;
  snprintf(out, cap,
           "ANDROID BOOTLOADER (ps4-abl)\n"
           "Slot %c  %s  %s\n"
           "%s%s%s"
           "> %s\n"
           "Up/Down choose, X select",
           'a' + slot, c->state.flags & ABL_FLAG_UNLOCKED ? "UNLOCKED" : "LOCKED",
           c->facts.model ? c->facts.model : "PS4",
           m->fastboot_addr[0] ? "fastboot tcp:" : "", m->fastboot_addr,
           m->fastboot_addr[0] ? "\n" : "", names[m->sel]);
}
