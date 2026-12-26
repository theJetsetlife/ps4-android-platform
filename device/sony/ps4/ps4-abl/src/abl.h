/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * ps4-abl: PS4 Android bootloader, shared definitions.
 *
 * The library is freestanding apart from <stdint.h>, <stddef.h> and
 * <string.h>, so the same sources build for the Orbis payload and for the
 * host tests. All on-disk structures are decoded through explicit byte offsets
 * (little-endian), never by casting disk bytes to packed C structs.
 */
#ifndef ABL_H
#define ABL_H

#include <stddef.h>
#include <stdint.h>

enum abl_err {
  ABL_OK = 0,
  ABL_EIO = -1,      /* the disk read or write failed */
  ABL_EFORMAT = -2,  /* bad magic, version, CRC or a field out of range */
  ABL_ENOENT = -3,   /* partition or image section not present */
  ABL_ENOSPC = -4,   /* output buffer too small */
  ABL_EVERIFY = -5,  /* AVB verification failed */
  ABL_ENOSLOT = -6,  /* no bootable slot */
  ABL_ENOMEM = -7,   /* out of memory */
};

const char *abl_strerror(int err);

/* Little-endian field access. */
static inline uint16_t abl_le16(const uint8_t *p) {
  return (uint16_t)(p[0] | (p[1] << 8));
}
static inline uint32_t abl_le32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}
static inline uint64_t abl_le64(const uint8_t *p) {
  return (uint64_t)abl_le32(p) | ((uint64_t)abl_le32(p + 4) << 32);
}
static inline void abl_put_le32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

/* Overflow-checked a + b <= limit. */
static inline int abl_fits(uint64_t a, uint64_t b, uint64_t limit) {
  return a <= limit && b <= limit - a;
}

static inline uint64_t abl_align_up(uint64_t v, uint64_t a) {
  return (v + a - 1) / a * a;
}

/* Length of s, at most max (strnlen without POSIX). */
static inline size_t abl_strnlen(const char *s, size_t max) {
  size_t n = 0;
  while (n < max && s[n])
    n++;
  return n;
}

/* CRC-32 (IEEE 802.3, reflected 0xEDB88320), as GPT and libboot_control use. */
uint32_t abl_crc32(uint32_t crc, const void *buf, size_t len);

/* SHA-256 (FIPS 180-4) for FRP persistent data block digest verification. */
struct abl_sha256_ctx {
  uint32_t state[8];
  uint64_t bitcount;
  uint8_t buf[64];
  size_t buflen;
};
void abl_sha256_init(struct abl_sha256_ctx *ctx);
void abl_sha256_update(struct abl_sha256_ctx *ctx, const void *data, size_t len);
void abl_sha256_final(struct abl_sha256_ctx *ctx, uint8_t digest[32]);

/*
 * Block device. Offsets and lengths are in bytes; the implementation turns
 * them into sector I/O. write may be NULL for a read-only device.
 */
struct abl_disk {
  void *ctx;
  uint64_t size;          /* bytes */
  uint32_t sector_size;   /* bytes, normally 512 */
  int (*read)(void *ctx, uint64_t off, void *buf, size_t len);
  int (*write)(void *ctx, uint64_t off, const void *buf, size_t len);
};

/* Logging hook; the payload routes it to klog/notify, tests to stderr. */
extern void (*abl_log)(const char *fmt, ...);

#endif
