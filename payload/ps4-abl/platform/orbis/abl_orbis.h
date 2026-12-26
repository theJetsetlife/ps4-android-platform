/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * ps4-abl on Orbis: runs inside the loader payload (root credentials, real
 * root directory) while Orbis still owns the hardware.
 */
#ifndef ABL_ORBIS_H
#define ABL_ORBIS_H

#include <stddef.h>
#include <stdint.h>

struct abl_orbis_env {
  void (*report)(const char *fmt, ...); /* notification + klog */
  unsigned fw_version;                  /* e.g. 900 */
  unsigned sb_family;                   /* SB_AEOLIA..SB_BELIZE2, 0 unknown */
  /* Development payloads only: netconsole receiver "port@ipv4/mac". The
   * console's own address is filled in at boot. NULL: no netconsole. */
  const char *netconsole_target;
};

struct abl_orbis_handoff {
  const void *kernel;
  size_t kernel_size;
  const void *initrd;
  size_t initrd_size;
  const char *cmdline;
  unsigned vram_mb;
};

enum abl_orbis_result {
  ABL_ORBIS_HANDOFF = 1,  /* *out is ready for kexec_load */
  ABL_ORBIS_NO_DISK = 0,  /* no ps4-abl disk: the caller may use its legacy path */
  ABL_ORBIS_EXIT = -1,    /* stay in Orbis (user choice, or nothing bootable) */
};

enum abl_orbis_result abl_orbis_run(const struct abl_orbis_env *env,
                                    struct abl_orbis_handoff *out);

#endif
