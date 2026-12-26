/* SPDX-License-Identifier: BSD-2-Clause */
/* libavb system dependencies for ps4-abl (payload and host). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/avb/libavb/libavb.h"
#include "abl.h"

int avb_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
int avb_strcmp(const char *a, const char *b) { return strcmp(a, b); }
int avb_strncmp(const char *a, const char *b, size_t n) { return strncmp(a, b, n); }
void *avb_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
void *avb_memset(void *d, const int c, size_t n) { return memset(d, c, n); }
size_t avb_strlen(const char *s) { return strlen(s); }
void *avb_malloc_(size_t size) {
  void *p = malloc(size);
  if (!p)
    abl_log("avb: allocation of %zu bytes failed", size);
  return p;
}
void avb_free(void *ptr) { free(ptr); }
void avb_abort(void) { abort(); }

uint32_t avb_div_by_10(uint64_t *dividend) {
  uint32_t rem = (uint32_t)(*dividend % 10);
  *dividend /= 10;
  return rem;
}

static char line[512];
static size_t line_len;

static void flush_line(void) {
  if (line_len) {
    line[line_len] = 0;
    abl_log("avb: %s", line);
    line_len = 0;
  }
}

/* libavb prints in pieces; collect them and log whole lines. */
void avb_print(const char *message) {
  for (; *message; message++) {
    if (*message == '\n')
      flush_line();
    else if (line_len < sizeof line - 1)
      line[line_len++] = *message;
  }
}

void avb_printv(const char *message, ...) {
  va_list ap;
  va_start(ap, message);
  for (const char *m = message; m; m = va_arg(ap, const char *))
    avb_print(m);
  va_end(ap);
}

void avb_printf(const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  avb_print(buf);
}
