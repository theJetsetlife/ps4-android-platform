/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * Host fastboot server over a disk image, for testing with the real
 * fastboot client: fb_server DISK PORT [unlocked]. Serves connections until
 * a command ends the session with something other than a disconnect, then
 * prints "exit <name>" and quits.
 */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../src/fastboot.h"

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

static void log_stderr(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fputs("  abl: ", stderr);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
  va_end(ap);
}

struct fdisk { FILE *f; };
static int f_read(void *ctx, uint64_t off, void *buf, size_t len) {
  struct fdisk *d = ctx;
  return fseeko(d->f, (off_t)off, SEEK_SET) || fread(buf, 1, len, d->f) != len;
}
static int f_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  struct fdisk *d = ctx;
  return fseeko(d->f, (off_t)off, SEEK_SET) || fwrite(buf, 1, len, d->f) != len ||
         fflush(d->f);
}

static int s_read(void *ctx, void *buf, size_t len) {
  int fd = *(int *)ctx;
  uint8_t *p = buf;
  while (len) {
    ssize_t n = read(fd, p, len);
    if (n <= 0) return -1;
    p += n;
    len -= (size_t)n;
  }
  return 0;
}
static int s_write(void *ctx, const void *buf, size_t len) {
  int fd = *(int *)ctx;
  const uint8_t *p = buf;
  while (len) {
    ssize_t n = write(fd, p, len);
    if (n <= 0) return -1;
    p += n;
    len -= (size_t)n;
  }
  return 0;
}

static int confirm_yes(void *ctx, const char *q) {
  (void)ctx;
  fprintf(stderr, "  [console] %s -> confirmed\n", q);
  return 1;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  abl_log = log_stderr;
  struct fdisk fd = {fopen(argv[1], "r+b")};
  if (!fd.f) return 2;
  fseeko(fd.f, 0, SEEK_END);
  struct abl_disk disk = {&fd, (uint64_t)ftello(fd.f), 512, f_read, f_write};
  static struct abl_ctx c;
  struct abl_facts facts = {.model = "CUH-1115A", .southbridge = "aeolia", .fw_version = 900};
  if (abl_open(&c, &disk, abl_trusted_keys, abl_trusted_key_count, &facts)) return 3;
  if (argc > 3 && !strcmp(argv[3], "unlocked")) {
    c.state.flags |= ABL_FLAG_UNLOCKED;
    abl_commit_misc(&c, 0, 1, 1);
  }

  int ls = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[2]))};
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 1)) { perror("bind"); return 4; }
  printf("listening\n");
  fflush(stdout);

  struct fb_ui ui = {NULL, confirm_yes, NULL};
  static const char *const exits[] = {"disconnect", "continue", "bootloader",
                                      "recovery", "fastbootd", "poweroff"};
  for (;;) {
    int s = accept(ls, NULL, NULL);
    if (s < 0) return 5;
    struct fb_io io = {&s, s_read, s_write};
    enum fb_exit e = fb_serve(&c, &io, &ui);
    close(s);
    if (e != FB_EXIT_DISCONNECT && e != FB_EXIT_BOOTLOADER) {
      printf("exit %s\n", exits[e]);
      break;
    }
  }
  fclose(fd.f);
  return 0;
}
