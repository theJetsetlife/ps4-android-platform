/* SPDX-License-Identifier: BSD-2-Clause */
/*
 * ps4-abl on Linux: the bootloader for a reboot.
 *
 * A PS4 hardware reset only ever returns to the PS4 system software, so an
 * Android reboot never leaves Linux. Android's init writes its request to
 * misc (boot-recovery, bootonce-bootloader, --fastboot), then runs its
 * "shutdown" trigger, which starts this program. init keeps no property
 * with the sys.powerctl command, so the one hint is sys.shutdown.requested:
 * the framework's ShutdownThread sets it to "0<reason>" for a power-off and
 * "1<reason>" for a reboot; "adb reboot" and the reboot command leave it
 * unset. Only a request that names a power-off loads nothing. For any other
 * request this program makes the same decision the payload makes (misc ->
 * slot -> AVB), loads
 * the chosen kernel with kexec_file_load, and exits. The kernel then executes
 * that kernel at the final restart instead of resetting the console.
 *
 * A power-off sent straight to sys.powerctl ("reboot -p") cannot be told
 * apart and loads a kernel too; the kernel's power-off path never executes
 * it. On any failure nothing is loaded and the reason goes to the kernel
 * log. If init still requests a restart, the Product38 restart hook reports
 * that no kernel was loaded and halts; it does not reset into the PS4 system.
 *
 *   ps4-abl-kexec <sys.shutdown.requested>    load for this reboot (empty: reboot)
 *   ps4-abl-kexec --mark-successful          Android booted: mark the slot good
 *   ps4-abl-kexec --check                    load as a reboot would, but leave misc as it is
 *   ps4-abl-kexec --fallback                 keep the other slot or the menu ready (dm-verity)
 *   ps4-abl-kexec --request-channel NAME     switch to stable, beta or dev at the next
 *                                            start; that erases the user data
 *   ps4-abl-kexec --unload                   drop a loaded kernel
 *   ps4-abl-kexec --dry-run ...              decide and verify only: no write, no load
 *   ps4-abl-kexec --by-name DIR --no-load .. as a reboot, misc written, no load (tests)
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "../../src/boot.h"

#ifndef KEXEC_FILE_UNLOAD
#define KEXEC_FILE_UNLOAD 0x00000001
#endif
#ifndef KEXEC_FILE_NO_INITRAMFS
#define KEXEC_FILE_NO_INITRAMFS 0x00000004
#endif

extern const struct abl_key abl_trusted_keys[];
extern const unsigned abl_trusted_key_count;

static int kmsg = -1;

static void say(int level, const char *fmt, va_list ap) {
  char line[1024];
  int n = snprintf(line, sizeof line, "<%d>ps4-abl: ", level);
  vsnprintf(line + n, sizeof line - n, fmt, ap);
  fprintf(stderr, "%s\n", line + 3);
  if (kmsg >= 0) {
    size_t len = strlen(line);
    if (len < sizeof line - 1)
      line[len++] = '\n';
    if (write(kmsg, line, len) < 0) {
      /* stderr already has it */
    }
  }
}

static void log_info(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  say(6, fmt, ap);
  va_end(ap);
}

/* Goes out at KERN_ERR so it reaches every console, netconsole included. */
static void warn(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  say(3, fmt, ap);
  va_end(ap);
}

/* Failures stay in the kernel log and on netconsole. */
static void stop(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  say(3, fmt, ap);
  va_end(ap);
}

/* ------------------------------------------------------------------ */
/* Disk                                                                */
/* ------------------------------------------------------------------ */

/*
 * Android's SELinux policy keeps every process but init, recovery and the
 * kernel off the whole disk (generic block_device). ps4-abl therefore opens
 * only the partitions it reads, each through its own labeled node in
 * /dev/block/by-name, and lays them out one after another in a virtual disk:
 * the core only uses partition-relative offsets. Only misc is opened for
 * writing.
 */
static const char *const wanted[] = {
    "misc",          "boot_a",        "boot_b",     "init_boot_a", "init_boot_b",
    "vendor_boot_a", "vendor_boot_b", "vbmeta_a",   "vbmeta_b",    "recovery_a",
    "recovery_b",
};
#define NWANTED (sizeof wanted / sizeof wanted[0])
#define SS 512u
#define ALIGN_LBA 2048u /* 1 MiB between partitions in the virtual disk */

struct node {
  int fd;
  uint64_t start, size; /* bytes in the virtual disk */
};

static struct node nodes[NWANTED];
static unsigned nnodes;
static struct gpt vgpt;

static int io_all(int fd, int wr, uint64_t off, uint8_t *buf, size_t len) {
  while (len) {
    ssize_t n = wr ? pwrite(fd, buf, len, (off_t)off) : pread(fd, buf, len, (off_t)off);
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

/*
 * misc is written by init through this same node, but a page cache can still
 * hold sectors another opener left behind. I/O is O_DIRECT in whole sectors
 * through an aligned bounce buffer; partial sectors are read, patched and
 * written back.
 */
#define BOUNCE_SIZE (1u << 20)
static uint8_t *bounce;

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

static struct node *node_at(uint64_t off, size_t len) {
  for (unsigned i = 0; i < nnodes; i++)
    if (off >= nodes[i].start && off - nodes[i].start + len <= nodes[i].size)
      return &nodes[i];
  return NULL;
}

static int vd_read(void *ctx, uint64_t off, void *buf, size_t len) {
  (void)ctx;
  struct node *n = node_at(off, len);
  return n ? aligned_io(n->fd, 0, off - n->start, buf, len) : -1;
}

/* --check, --fallback and --dry-run decide on the copy in memory only. */
static int read_only;

static int vd_write(void *ctx, uint64_t off, const void *buf, size_t len) {
  (void)ctx;
  if (read_only)
    return 0;
  struct node *n = node_at(off, len);
  /* misc only, a few hundred bytes per boot: make each write durable. */
  if (!n || aligned_io(n->fd, 1, off - n->start, (uint8_t *)buf, len) || fdatasync(n->fd))
    return -1;
  return 0;
}

static struct abl_disk disk;

static int open_node(const char *dir, const char *name, int wr, uint64_t *size) {
  char path[300];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  int mode = (wr ? O_RDWR : O_RDONLY) | O_CLOEXEC;
  int fd = open(path, mode | O_DIRECT);
  if (fd < 0 && errno == EINVAL)
    fd = open(path, mode); /* test images on file systems without O_DIRECT */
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

/* The partitions ps4-abl reads, from DIR (normally /dev/block/by-name). */
static int open_parts(struct abl_ctx *c, const char *dir, const struct abl_facts *facts) {
  if (!bounce && posix_memalign((void **)&bounce, 4096, BOUNCE_SIZE)) {
    bounce = NULL;
    stop("STOP: out of memory");
    return 0;
  }
  uint64_t lba = ALIGN_LBA;
  for (unsigned i = 0; i < NWANTED; i++) {
    uint64_t size = 0;
    int fd = open_node(dir, wanted[i], i == 0 && !read_only, &size);
    if (fd < 0) {
      if (errno != ENOENT || i == 0 || !strcmp(wanted[i], "boot_a") ||
          !strcmp(wanted[i], "vbmeta_a"))
        stop("%s/%s: %s", dir, wanted[i], strerror(errno));
      continue;
    }
    if (size < SS || size % SS) {
      stop("%s/%s: size %llu is not whole sectors", dir, wanted[i], (unsigned long long)size);
      close(fd);
      continue;
    }
    nodes[nnodes] = (struct node){fd, lba * SS, size};
    struct gpt_part *p = &vgpt.part[vgpt.count++];
    snprintf(p->name, sizeof p->name, "%s", wanted[i]);
    p->first_lba = lba;
    p->last_lba = lba + size / SS - 1;
    p->index = ++nnodes;
    lba = (p->last_lba + 1 + ALIGN_LBA - 1) / ALIGN_LBA * ALIGN_LBA + ALIGN_LBA;
  }
  if (!gpt_find(&vgpt, "misc") || !gpt_find(&vgpt, "boot_a") || !gpt_find(&vgpt, "vbmeta_a"))
    return 0;
  disk = (struct abl_disk){NULL, lba * SS, SS, vd_read, vd_write};
  int r = abl_open_parts(c, &disk, &vgpt, abl_trusted_keys, abl_trusted_key_count, facts);
  if (r) {
    stop("STOP: cannot read misc (%s)", abl_strerror(r));
    return 0;
  }
  log_info("%s: %u partitions opened", dir, nnodes);
  return 1;
}

/* ------------------------------------------------------------------ */
/* What the payload told the running kernel                            */
/* ------------------------------------------------------------------ */

static char *slurp(const char *path) {
  FILE *f = fopen(path, "re");
  if (!f)
    return NULL;
  size_t cap = 8192, n = 0;
  char *s = malloc(cap);
  while (s) {
    size_t got = fread(s + n, 1, cap - n - 1, f);
    n += got;
    if (got == 0)
      break;
    if (n + 1 == cap) {
      char *t = realloc(s, cap *= 2);
      if (!t) {
        free(s);
        s = NULL;
        break;
      }
      s = t;
    }
  }
  fclose(f);
  if (s)
    s[n] = 0;
  return s;
}

/* The value of one /proc/bootconfig key (key = "value"), or NULL. */
static char *bootconfig_get(const char *bc, const char *key) {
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

/* The first "name=..." word of the kernel command line, or NULL. */
static char *cmdline_word(const char *cl, const char *name) {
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

/*
 * The ip= word with a short wait for the network link. Loaders before
 * ps4.r5.2 pass ip= alone, and the kernel then waits 120 s for a link before
 * it starts the display when no cable is connected.
 */
static char *ip_with_timeout(const char *cl) {
  char *ip = cmdline_word(cl, "ip"), *s = NULL;
  if (ip && asprintf(&s, "%s carrier_timeout=5", ip) < 0)
    s = NULL;
  if (!s)
    return ip;
  free(ip);
  return s;
}

/* ------------------------------------------------------------------ */
/* EAP HDD key RAM-only preservation across kexec                      */
/* ------------------------------------------------------------------ */

#define EAP_KEY_SIZE 32
#define EAP_KEY_SYSFS "/sys/firmware/ps4/eap_hdd_key"
#define EAP_KEY_RAM   "/mnt/ps4-eap/eap_hdd_key.bin"

static void wipe_bytes(void *p, size_t n) {
  volatile uint8_t *v = (volatile uint8_t *)p;
  while (n--)
    *v++ = 0;
}

static int read_exact_key(const char *path, uint8_t key[EAP_KEY_SIZE]) {
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  size_t got = 0;
  while (got < EAP_KEY_SIZE) {
    ssize_t n = read(fd, key + got, EAP_KEY_SIZE - got);
    if (n <= 0) {
      close(fd);
      wipe_bytes(key, EAP_KEY_SIZE);
      return -1;
    }
    got += (size_t)n;
  }
  close(fd);
  return 0;
}

/*
 * Move the 32-byte PS4 EAP HDD key from samu_eap's 300 s read-once sysfs node
 * into a RAM-only 0400 root file in /dev so it remains available for OTA
 * internal-payload operations and kexec handoff. Never logged or persisted.
 */
static int capture_eap_key(void) {
  uint8_t key[EAP_KEY_SIZE];
  if (access(EAP_KEY_RAM, R_OK) == 0)
    return 0;
  if (read_exact_key(EAP_KEY_SYSFS, key) != 0)
    return 0; /* Not present (e.g., QEMU or key already consumed). */
  int fd = open(EAP_KEY_RAM, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0400);
  if (fd < 0) {
    wipe_bytes(key, sizeof key);
    return 1;
  }
  int err = io_all(fd, 1, 0, key, sizeof key);
  close(fd);
  wipe_bytes(key, sizeof key);
  if (err) {
    unlink(EAP_KEY_RAM);
    return 1;
  }
  log_info("eap: captured console HDD key in RAM");
  return 0;
}

static int cpio_write_entry(int fd, uint64_t *off, unsigned ino, unsigned mode,
                            const char *name, const void *data, size_t dlen) {
  static const uint8_t zeros[4] = {0, 0, 0, 0};
  size_t nlen = strlen(name) + 1;
  char hdr[111];
  snprintf(hdr, sizeof hdr,
           "070701%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X",
           ino, mode, 0u, 0u, (mode & 0040000u) ? 2u : 1u, 0u,
           (unsigned)dlen, 0u, 0u, 0u, 0u, (unsigned)nlen, 0u);
  if (io_all(fd, 1, *off, (uint8_t *)hdr, 110))
    return -1;
  *off += 110;
  if (io_all(fd, 1, *off, (uint8_t *)name, nlen))
    return -1;
  *off += nlen;
  size_t pad = (4 - (*off & 3)) & 3;
  if (pad && io_all(fd, 1, *off, (uint8_t *)zeros, pad))
    return -1;
  *off += pad;
  if (dlen) {
    if (io_all(fd, 1, *off, (uint8_t *)data, dlen))
      return -1;
    *off += dlen;
    pad = (4 - (*off & 3)) & 3;
    if (pad && io_all(fd, 1, *off, (uint8_t *)zeros, pad))
      return -1;
    *off += pad;
  }
  return 0;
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

/*
 * Stage the initrd in a memfd. When the console's 32-byte EAP HDD key is
 * available, insert a CPIO overlay containing /key/eap_hdd_key.bin BEFORE
 * Android's #BOOTCONFIG trailer so the kernel still finds #BOOTCONFIG at the
 * very end of the initrd.
 */
static int memfd_initrd_with_eap(const uint8_t *initrd, size_t initrd_size) {
  uint8_t key[EAP_KEY_SIZE];
  if (read_exact_key(EAP_KEY_RAM, key) != 0 &&
      read_exact_key(EAP_KEY_SYSFS, key) != 0)
    return memfd_with("ps4-abl-initrd", initrd, initrd_size);

  static const char bc_magic[] = "#BOOTCONFIG\n";
  size_t rd_end = initrd_size, bc_total = 0;
  if (initrd_size >= 20 &&
      memcmp(initrd + initrd_size - 12u, bc_magic, 12u) == 0) {
    uint32_t bc_padded = abl_le32(initrd + initrd_size - 20);
    size_t cand = (size_t)bc_padded + 20;
    if (bc_padded > 0 && bc_padded <= 32768u && (bc_padded & 3u) == 0 &&
        cand <= initrd_size && ((initrd_size - cand) & 3u) == 0) {
      rd_end = initrd_size - cand;
      bc_total = cand;
    }
  }

  int fd = (int)syscall(SYS_memfd_create, "ps4-abl-initrd", 0u);
  if (fd < 0) {
    wipe_bytes(key, sizeof key);
    return -1;
  }

  static const uint8_t zeros[4] = {0, 0, 0, 0};
  uint64_t off = 0;
  int ok = (io_all(fd, 1, off, (uint8_t *)initrd, rd_end) == 0);
  off += rd_end;
  size_t pad = (4 - (off & 3)) & 3;
  if (ok && pad)
    ok = (io_all(fd, 1, off, (uint8_t *)zeros, pad) == 0);
  off += pad;
  if (ok)
    ok = (cpio_write_entry(fd, &off, 1001, 0040700, "key", NULL, 0) == 0 &&
          cpio_write_entry(fd, &off, 1002, 0100400, "key/eap_hdd_key.bin",
                           key, sizeof key) == 0 &&
          cpio_write_entry(fd, &off, 0, 0, "TRAILER!!!", NULL, 0) == 0);
  if (ok && bc_total) {
    ok = (io_all(fd, 1, off, (uint8_t *)(initrd + rd_end), bc_total) == 0);
    off += bc_total;
  }
  wipe_bytes(key, sizeof key);

  if (!ok) {
    close(fd);
    return memfd_with("ps4-abl-initrd", initrd, initrd_size);
  }
  log_info("eap: carried console HDD key into next initrd (before bootconfig=%zu)",
           bc_total);
  return fd;
}

/* ------------------------------------------------------------------ */
/* kexec                                                               */
/* ------------------------------------------------------------------ */

static int kexec_load_boot(const struct abl_boot *b) {
  sync();
  int kfd = memfd_with("ps4-abl-kernel", b->kernel, b->kernel_size);
  int ifd = b->initrd_size ? memfd_initrd_with_eap(b->initrd, b->initrd_size) : -1;
  if (kfd < 0 || (b->initrd_size && ifd < 0)) {
    stop("STOP: cannot stage the kernel in memory: %s", strerror(errno));
    return -1;
  }
  unsigned long flags = b->initrd_size ? 0 : KEXEC_FILE_NO_INITRAMFS;
  long r = syscall(SYS_kexec_file_load, kfd, ifd, strlen(b->cmdline) + 1, b->cmdline, flags);
  int err = errno;
  close(kfd);
  if (ifd >= 0)
    close(ifd);
  if (r) {
    stop("STOP: kexec_file_load refused the kernel: %s", strerror(err));
    return -1;
  }
  return 0;
}

static void kexec_unload(void) {
  syscall(SYS_kexec_file_load, -1, -1, 0UL, NULL, (unsigned long)KEXEC_FILE_UNLOAD);
}

/* The diagnostic log names a kexec only once its kernel is loaded. */
static int load_and_record(struct abl_ctx *c, const struct abl_boot *b, const char *event,
                           enum boot_target t, int no_load) {
  int failed = !no_load && kexec_load_boot(b);
  if (!failed)
    c->diag.kexec_count++;
  abl_diag_record(c, failed ? "kexec_file_load failed" : event, b->slot, t,
                  failed ? ABL_EIO : ABL_OK);
  abl_commit_diag(c);
  return failed;
}

/* ------------------------------------------------------------------ */
/* Boot successful                                                     */
/* ------------------------------------------------------------------ */

/*
 * Mark the running slot as booted successfully in misc, as AOSP's boot
 * control HAL does (markBootSuccessful): successful_boot = 1 and one try
 * kept, so ps4-abl stops spending this slot's tries. Run once Android has
 * finished booting (sys.boot_completed=1, ps4-abl-kexec.rc).
 */
/* Only records the wish. At the next start ps4-abl checks that the new slot is
 * signed by that channel's key, and only then switches and erases the data. */
static int request_channel(const char *dir, const char *name) {
  const uint32_t channel = abl_channel_from_name(name);
  char path[300];
  uint8_t raw[MISC_STATE_SIZE];
  struct abl_state st;
  int ret = 1;
  if (!channel) {
    stop("STOP: request-channel: '%s' is not stable, beta or dev", name);
    return 2;
  }
  snprintf(path, sizeof path, "%s/misc", dir);
  int fd = open(path, O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    stop("STOP: request-channel: %s: %s", path, strerror(errno));
    return 1;
  }
  if (pread(fd, raw, sizeof raw, MISC_STATE_OFFSET) != (ssize_t)sizeof raw) {
    stop("STOP: request-channel: cannot read misc: %s", strerror(errno));
  } else {
    abl_state_decode(raw, &st); /* no record yet: the locked default */
    st.next_channel = channel;
    abl_state_encode(&st, raw);
    if (pwrite(fd, raw, sizeof raw, MISC_STATE_OFFSET) != (ssize_t)sizeof raw || fdatasync(fd)) {
      stop("STOP: request-channel: cannot write misc: %s", strerror(errno));
    } else {
      log_info("channel %s requested; the next start erases the user data", name);
      ret = 0;
    }
  }
  close(fd);
  return ret;
}

static int mark_successful(const char *dir, const char *slot_arg) {
  char path[300], *bcfg = NULL, *suffix = NULL;
  const char *sfx = slot_arg;
  if (!sfx) {
    bcfg = slurp("/proc/bootconfig");
    suffix = bcfg ? bootconfig_get(bcfg, "androidboot.slot_suffix") : NULL;
    sfx = suffix;
  }
  int slot = !sfx ? -1 : !strcmp(sfx, "_a") ? 0 : !strcmp(sfx, "_b") ? 1 : -1;
  int ret = 1;
  if (slot < 0) {
    stop("STOP: mark-successful: no slot (androidboot.slot_suffix '%s')", sfx ? sfx : "");
    goto out;
  }
  snprintf(path, sizeof path, "%s/misc", dir);
  int fd = open(path, O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    stop("STOP: mark-successful: %s: %s", path, strerror(errno));
    goto out;
  }
  uint8_t raw[MISC_CTRL_SIZE];
  struct ab_ctrl c;
  if (pread(fd, raw, sizeof raw, MISC_CTRL_OFFSET) != (ssize_t)sizeof raw) {
    stop("STOP: mark-successful: cannot read misc: %s", strerror(errno));
  } else if (ab_ctrl_decode(raw, &c) || (unsigned)slot >= c.nb_slot) {
    stop("STOP: mark-successful: misc has no valid A/B state for slot %s", ab_suffix(slot));
  } else if (c.slot[slot].successful_boot) {
    log_info("slot %s already marked successful", ab_suffix(slot));
    ret = 0;
  } else {
    c.slot[slot].successful_boot = 1;
    c.slot[slot].tries_remaining = 1;
    ab_ctrl_encode(&c, raw);
    if (pwrite(fd, raw, sizeof raw, MISC_CTRL_OFFSET) != (ssize_t)sizeof raw || fdatasync(fd)) {
      stop("STOP: mark-successful: cannot write misc: %s", strerror(errno));
    } else {
      log_info("slot %s marked successful", ab_suffix(slot));
      ret = 0;
    }
  }
  close(fd);
out:
  free(bcfg);
  free(suffix);
  return ret;
}

/* ------------------------------------------------------------------ */

static struct abl_ctx ctx;
static struct abl_boot boot;
static char *bc, *cl, *model, *sb, *fw, *nc, *ip, *suffix;

/*
 * A restart the kernel starts itself (dm-verity found a corrupt block) never
 * reaches the shutdown trigger, so its kernel must be loaded beforehand. While
 * the running slot has not booted successfully, that is the other slot, if it
 * has: such a restart returns to the previous system. Otherwise it is the
 * bootloader menu with the RED warning; userdata may already be newer than the
 * other slot. misc is not written, so the tries still count.
 */
static int load_fallback(struct abl_ctx *c, struct abl_boot *b, const char *suffix) {
  int cur = !suffix ? -1 : !strcmp(suffix, "_a") ? 0 : !strcmp(suffix, "_b") ? 1 : -1;
  if (cur < 0 || c->ctrl.nb_slot != 2) {
    stop("fallback: no A/B slot (androidboot.slot_suffix '%s')", suffix ? suffix : "");
    return 1;
  }
  int other = 1 - cur;
  if (!c->ctrl.slot[cur].successful_boot && c->ctrl.slot[other].priority &&
      c->ctrl.slot[other].successful_boot) {
    c->facts.boot_reason = "reboot,slot_fallback";
    int r = abl_load(c, TARGET_NORMAL, other, b);
    if (r == ABL_OK && b->target == TARGET_NORMAL && b->slot == other)
      return 0;
    stop("fallback: slot %s does not load (%s); keeping the bootloader menu instead",
         ab_suffix(other), abl_strerror(r ? r : ABL_EVERIFY));
    abl_boot_free(b);
  }
  c->facts.bootloader_mode = 1;
  c->facts.boot_reason = "bootloader,verity";
  c->refused |= 1u << cur;
  int r = abl_load(c, TARGET_RECOVERY, cur, b);
  if (r)
    stop("fallback: the bootloader menu does not load (%s); nothing loaded", abl_strerror(r));
  return r != 0;
}

static void release(void) {
  free(bc), free(cl), free(model), free(sb), free(fw), free(nc), free(ip), free(suffix);
  abl_boot_free(&boot);
  free(bounce);
}

int main(int argc, char **argv) {
  const char *request = NULL, *dir = "/dev/block/by-name", *slot_arg = NULL, *channel = NULL;
  int no_load = 0, mark = 0, check = 0, fallback = 0, capture_eap = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--by-name") && i + 1 < argc)
      dir = argv[++i];
    else if (!strcmp(argv[i], "--dry-run"))
      no_load = read_only = 1;
    else if (!strcmp(argv[i], "--no-load"))
      no_load = 1;
    else if (!strcmp(argv[i], "--check"))
      check = read_only = 1;
    else if (!strcmp(argv[i], "--fallback"))
      fallback = read_only = 1;
    else if (!strcmp(argv[i], "--unload")) {
      kexec_unload();
      return 0;
    }
    else if (!strcmp(argv[i], "--mark-successful"))
      mark = 1;
    else if (!strcmp(argv[i], "--capture-eap-key"))
      capture_eap = 1;
    else if (!strcmp(argv[i], "--request-channel") && i + 1 < argc)
      channel = argv[++i];
    else if (!strcmp(argv[i], "--slot") && i + 1 < argc)
      slot_arg = argv[++i];
    else
      request = argv[i];
  }
  if (!no_load)
    kmsg = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
  abl_log = log_info;
  if (capture_eap)
    return capture_eap_key();
  if (mark)
    return mark_successful(dir, slot_arg);
  if (channel)
    return request_channel(dir, channel);

  if (!request && (check || fallback || read_only))
    request = "1";
  if (!request) {
    stop("usage: ps4-abl-kexec <sys.shutdown.requested value, may be empty>");
    return 2;
  }
  if (request[0] == '0') {
    log_info("shutdown requested '%s': power off, nothing to load", request);
    return 0;
  }
  if (!strcmp(request, "1orbis")) {
    log_info("reboot to Orbis OS requested ('%s'): unloading kexec image for hardware reset",
             request);
    if (!no_load)
      kexec_unload();
    return 0;
  }
  if (request[0] && request[0] != '1') {
    /* Not even the kernel --fallback keeps ready may answer this. */
    if (!no_load)
      kexec_unload();
    stop("STOP: unknown shutdown request '%s'; nothing loaded", request);
    return 1;
  }
  if (!check && !fallback)
    log_info("reboot (shutdown request '%s')", request);
  /* A kernel left over from an earlier attempt must never run instead. */
  if (!no_load)
    kexec_unload();

  /* Carry the payload's facts and its development netconsole to the next
   * kernel exactly as the payload passed them to this one. */
  atexit(release);
  bc = slurp("/proc/bootconfig"), cl = slurp("/proc/cmdline");
  model = bc ? bootconfig_get(bc, "androidboot.ps4.model") : NULL;
  sb = bc ? bootconfig_get(bc, "androidboot.ps4.southbridge") : NULL;
  fw = bc ? bootconfig_get(bc, "androidboot.ps4.fw") : NULL;
  nc = cl ? cmdline_word(cl, "netconsole") : NULL;
  ip = cl ? ip_with_timeout(cl) : NULL;
  char debug[512] = "";
  if (nc)
    snprintf(debug, sizeof debug, "%s%s%s", nc, ip ? " " : "", ip ? ip : "");
  char reason_buf[64] = "";
  if (request[0] == '1' && request[1]) {
    snprintf(reason_buf, sizeof reason_buf, "reboot,%s", request + 1);
  }
  struct abl_facts facts = {
      .model = model,
      .southbridge = sb,
      .fw_version = fw ? (unsigned)strtoul(fw, NULL, 10) : 0,
      .recovery_cmdline = ip,
      .debug_cmdline = nc ? debug : NULL,
      .boot_reason = reason_buf[0] ? reason_buf : NULL,
      .bootloader_mode = 0,
  };

  if (!open_parts(&ctx, dir, &facts)) {
    stop("STOP: the Android partitions (misc, boot_a, vbmeta_a) are not readable; nothing loaded");
    return 1;
  }

  if (fallback) {
    suffix = slot_arg ? strdup(slot_arg) : bc ? bootconfig_get(bc, "androidboot.slot_suffix") : NULL;
    int fr = load_fallback(&ctx, &boot, suffix);
    if (fr || !boot.kernel)
      return fr;
    if (!no_load && kexec_load_boot(&boot))
      return 1;
    if (boot.target == TARGET_RECOVERY)
      log_info("fallback: the bootloader menu stays loaded in case system data is damaged");
    else
      log_info("fallback: slot %s stays loaded until this slot has booted", ab_suffix(boot.slot));
    return 0;
  }

  /* Support in-memory boot image staged by ps4-abl-bootloader (`fastboot boot`). */
  const char *boot_mem_path = NULL;
  if (!no_load && !read_only && access("/tmp/ps4-fastboot-boot.img", R_OK) == 0)
    boot_mem_path = "/tmp/ps4-fastboot-boot.img";

  if (boot_mem_path) {
    FILE *bf = fopen(boot_mem_path, "rb");
    if (bf) {
      fseek(bf, 0, SEEK_END);
      long blen = ftell(bf);
      fseek(bf, 0, SEEK_SET);
      uint8_t *bbuf = (blen > 0 && blen <= (256l << 20)) ? malloc((size_t)blen) : NULL;
      if (bbuf && fread(bbuf, 1, (size_t)blen, bf) == (size_t)blen) {
        fclose(bf);
        unlink(boot_mem_path);
        int cur = 0;
        for (unsigned i = 0; i < ctx.ctrl.nb_slot; i++)
          if (!memcmp(ctx.ctrl.slot_suffix, ab_suffix((int)i), 3))
            cur = (int)i;
        int mr = abl_load_memory_boot(&ctx, bbuf, (size_t)blen, cur, &boot);
        free(bbuf);
        if (mr == ABL_OK) {
          if (load_and_record(&ctx, &boot, "kexec -> fastboot boot", TARGET_NORMAL, no_load))
            return 1;
          log_info("fastboot boot image loaded (orange, kernel %zu, initrd %zu)",
                   boot.kernel_size, boot.initrd_size);
          return 0;
        }
        stop("fastboot boot image rejected (%s); falling back to normal decision",
             abl_strerror(mr));
      } else {
        free(bbuf);
        fclose(bf);
      }
    }
  }

  struct boot_choice ch;
  int r = abl_decide(&ctx, &ch);
  if (r) {
    stop("STOP: boot decision failed (%s); nothing loaded", abl_strerror(r));
    return 1;
  }
  enum boot_target t = ch.target;
  if (!ctx.facts.boot_reason && ch.reason)
    ctx.facts.boot_reason = ch.reason;

  /*
   * Bootloader mode under Linux: kexec into the verified recovery kernel +
   * ramdisk with androidboot.ps4.bootloader_mode=1. init.recovery.ps4.rc then
   * launches ps4-abl-bootloader (genuine OEM bootloader UI + TCP fastboot
   * is-userspace=no), keeping kexec as the exclusive kernel-loading path.
   */
  if (t == TARGET_BOOTLOADER) {
    log_info("bootloader requested: loading Linux-hosted OEM bootloader mode (ps4-abl-bootloader)");
    ctx.facts.bootloader_mode = 1;
    ctx.facts.boot_reason = "bootloader";
    t = TARGET_RECOVERY;
  }

  for (;;) {
    const char *mode_label = ctx.facts.bootloader_mode
                                 ? "bootloader"
                                 : (t == TARGET_NORMAL ? "Android" : "recovery");
    log_info("loading %s, slot %s%s", mode_label, ab_suffix(ch.slot),
             !ctx.facts.bootloader_mode && t == TARGET_RECOVERY &&
                     (!strcmp(ctx.bcb.command, "boot-fastboot") ||
                      strstr(ctx.bcb.recovery, "--fastboot"))
                 ? " (fastbootd)"
                 : (!ctx.facts.bootloader_mode && t == TARGET_RECOVERY &&
                            (!strcmp(ctx.bcb.command, "boot-rescue") ||
                             strstr(ctx.bcb.recovery, "--rescue"))
                        ? " (rescue)"
                        : ""));
    r = abl_load(&ctx, t, ch.slot, &boot);
    if (r == ABL_OK)
      break;
    if (r == ABL_ENOMEM || r == ABL_EIO || t == TARGET_RECOVERY) {
      abl_diag_record(&ctx, "load failed", ch.slot, t, r);
      abl_commit_diag(&ctx);
      stop("STOP: %s not loaded: %s; nothing loaded", mode_label, abl_strerror(r));
      return 1;
    }
    /* Android cannot boot: fall back to Linux-hosted OEM bootloader mode so
     * diagnostics and TCP Fastboot remain usable without a cold boot. */
    stop("Android cannot boot (%s); entering bootloader maintenance mode", abl_strerror(r));
    abl_diag_record(&ctx, "android load failed -> bootloader", ch.slot, t, r);
    ctx.facts.bootloader_mode = 1;
    ctx.facts.boot_reason = "bootloader,load_failed";
    t = TARGET_RECOVERY;
  }

  /* With no bootable slot left, abl_load returns recovery instead. */
  t = boot.target;
  if (load_and_record(&ctx, &boot,
                      ctx.facts.bootloader_mode
                          ? "kexec -> bootloader"
                          : (t == TARGET_NORMAL ? "kexec -> android" : "kexec -> recovery"),
                      ctx.facts.bootloader_mode ? TARGET_BOOTLOADER : t, no_load))
    return 1;

  if (boot.vbstate != VB_GREEN)
    warn("%s", abl_vbstate_warning(boot.vbstate));
  if (no_load) {
    printf("target %s slot %s vbstate %s kernel %zu initrd %zu reason %s\ncmdline %s\n",
           ctx.facts.bootloader_mode ? "bootloader"
                                     : (t == TARGET_NORMAL ? "android" : "recovery"),
           ab_suffix(boot.slot),
           abl_vbstate_name(boot.vbstate), boot.kernel_size,
           boot.initrd_size, ctx.facts.boot_reason ? ctx.facts.boot_reason : "reboot",
           boot.cmdline);
    return 0;
  }
  log_info("%s slot %s loaded (%s, kernel %zu, initrd %zu); %s",
           ctx.facts.bootloader_mode ? "bootloader"
                                     : (t == TARGET_NORMAL ? "Android" : "recovery"),
           ab_suffix(boot.slot),
           abl_vbstate_name(boot.vbstate), boot.kernel_size, boot.initrd_size,
           check ? "check only, misc unchanged" : "the restart runs it");
  return 0;
}
