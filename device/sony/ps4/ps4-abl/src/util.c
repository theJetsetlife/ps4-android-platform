/* SPDX-License-Identifier: BSD-2-Clause */
#include "abl.h"

static void log_none(const char *fmt, ...) { (void)fmt; }
void (*abl_log)(const char *fmt, ...) = log_none;

const char *abl_strerror(int err) {
  switch (err) {
  case ABL_OK: return "ok";
  case ABL_EIO: return "disk I/O error";
  case ABL_EFORMAT: return "bad format";
  case ABL_ENOENT: return "not found";
  case ABL_ENOSPC: return "buffer too small";
  case ABL_EVERIFY: return "verification failed";
  case ABL_ENOSLOT: return "no bootable slot";
  case ABL_ENOMEM: return "out of memory";
  }
  return "unknown error";
}

uint32_t abl_crc32(uint32_t crc, const void *buf, size_t len) {
  static uint32_t table[256];
  const uint8_t *p = buf;

  if (!table[1])
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++)
        c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
      table[i] = c;
    }
  crc = ~crc;
  while (len--)
    crc = (crc >> 8) ^ table[(crc ^ *p++) & 0xff];
  return ~crc;
}
