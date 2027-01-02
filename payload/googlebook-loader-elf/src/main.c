/*
 * main.c - Googlebook PS4 Linux loader, ELF payload for the PS4 payload SDK.
 *
 * Runs as a normal ELF under an ELF loader (nexHEN's elfldr on port 9021, or
 * binldr on 9090, which forwards ELFs to elfldr). It is not a raw BIN and
 * has no legacy entry path.
 *
 * Flow:
 *   1. Detect firmware and southbridge, pick the offsets and kexec blob.
 *   2. Give this process root credentials and the real root directory, so
 *      it can open the SSD raw whatever the loader started it as.
 *   3. ps4-abl (the Android bootloader): find the Android SSD by its GPT,
 *      read misc (A/B slot, recovery / bootloader requests), verify with
 *      AVB, assemble kernel + initramfs + bootconfig. Bootloader mode
 *      (adb reboot bootloader) serves fastboot on TCP 5554 with a menu.
 *      There is no fallback: if ps4-abl cannot boot, the payload stops and
 *      the notification says why.
 *   4. Run kernel_main() in ring 0 through the HEN's kexec syscall (11).
 *   5. Start the reboot thread and call kexec_load (syscall 153).
 *
 * Every step reports through a system notification and the kernel log, so
 * a stop shows which step it was.
 */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#include <ps4/kernel.h>
#include <ps4/klog.h>

#include "abl_orbis.h"

/* Development payloads: make NETCONSOLE=port@ipv4/mac. Release: none. */
#ifndef NETCONSOLE_TARGET
#define NETCONSOLE_TARGET NULL
#endif
#include "aio_types.h"
#include "fw_detect.h"
#include "fw_offsets.h"
#include "sb_detect.h"

#define SYS_KEXEC       11
#define SYS_KEXEC_LOAD  153
#define SYS_EVF_OPEN    540
#define SYS_EVF_CLOSE   541
#define SYS_EVF_CANCEL  546

#define VRAM_MB_MIN 32
#define VRAM_MB_MAX 4096

/* ------------------------------------------------------------------ */
/* Embedded per-firmware kexec blobs (ring-0 kexec images)            */
/* ------------------------------------------------------------------ */

#define KEXEC_BLOB(fw)                                                     \
  asm(".section .rodata\n.balign 16\n"                                     \
      ".global kexec_" #fw "\nkexec_" #fw ":\n"                            \
      ".incbin \"kexec/" #fw "/kexec.bin\"\n"                              \
      ".global kexec_" #fw "_end\nkexec_" #fw "_end:\n.previous\n");       \
  extern char kexec_##fw[], kexec_##fw##_end[];

KEXEC_BLOB(505)  KEXEC_BLOB(600)  KEXEC_BLOB(620)  KEXEC_BLOB(650)
KEXEC_BLOB(672)  KEXEC_BLOB(700)  KEXEC_BLOB(750)
KEXEC_BLOB(800)  KEXEC_BLOB(850)  KEXEC_BLOB(900)  KEXEC_BLOB(903)
KEXEC_BLOB(960)  KEXEC_BLOB(1000) KEXEC_BLOB(1050) KEXEC_BLOB(1100)
KEXEC_BLOB(1102) KEXEC_BLOB(1150) KEXEC_BLOB(1200) KEXEC_BLOB(1250)
KEXEC_BLOB(1300) KEXEC_BLOB(1302) KEXEC_BLOB(1350) KEXEC_BLOB(1352)
KEXEC_BLOB(1400) KEXEC_BLOB(1402) KEXEC_BLOB(1404) KEXEC_BLOB(1405)

static void get_kexec_blob(u16 fw, char **s, char **e) {
#define B(v) case v: *s = kexec_##v; *e = kexec_##v##_end; return;
  switch (fw) {
    B(505)  B(600)  B(620)  B(650)  B(672)  B(700)  B(750)  B(800)  B(850)  B(900)  B(903)
    B(960)  B(1000) B(1050) B(1100) B(1102) B(1150) B(1200) B(1250)
    B(1300) B(1302) B(1350) B(1352) B(1400) B(1402) B(1404) B(1405)
  }
#undef B
  *s = *e = NULL;
}

/* ------------------------------------------------------------------ */
/* Reporting                                                          */
/* ------------------------------------------------------------------ */

typedef struct notify_request {
  char useless1[45];
  char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

static void report(const char *fmt, ...) {
  notify_request_t req;
  va_list ap;

  memset(&req, 0, sizeof req);
  memcpy(req.message, "Googlebook: ", 12);
  va_start(ap, fmt);
  vsnprintf(req.message + 12, sizeof req.message - 12, fmt, ap);
  va_end(ap);

  sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
  klog_printf("%s\n", req.message);
  printf("%s\n", req.message);
}

/* ------------------------------------------------------------------ */
/* Ring-0 stage (unchanged logic from the v4 loader)                  */
/* ------------------------------------------------------------------ */

static fw_offsets_t *g_fw;
static char *g_kexec_s, *g_kexec_e;

static unsigned long long rdmsr_lstar(void) {
  unsigned int lo, hi;
  asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0xc0000082));
  return ((unsigned long long)hi << 32) | lo;
}

/* Called in kernel context by the HEN's kexec syscall. */
static int kernel_main(void *td, void *uap) {
  (void)td;
  (void)uap;
  unsigned long long kbase = rdmsr_lstar() - g_fw->xfast_syscall;

  asm volatile("cli\nmov %%cr0, %%rax\nbtc $16, %%rax\nmov %%rax, %%cr0"
               ::: "rax");
  *(volatile char *)(kbase + g_fw->patch1) = 0x07;
  *(volatile char *)(kbase + g_fw->patch2) = 0x07;
  *(volatile char *)(kbase + g_fw->pstate) = 0x03; /* needed on Pro */
  asm volatile("mov %%cr0, %%rax\nbts $16, %%rax\nmov %%rax, %%cr0\nsti"
               ::: "rax");

  unsigned long long early_printf = kbase + g_fw->printf_off;
  unsigned long long kmem_alloc = kbase + g_fw->kmem_alloc;
  unsigned long long kernel_map = kbase + g_fw->kernel_map;

  char *dst = ((char *(*)(unsigned long long, unsigned long long))kmem_alloc)(
      *(unsigned long long *)kernel_map,
      (unsigned long long)(g_kexec_e - g_kexec_s));
  for (long i = 0; g_kexec_s + i != g_kexec_e; i++)
    dst[i] = g_kexec_s[i];

  ((void (*)(void *, void *))dst)((void *)early_printf, NULL);
  return 0;
}

/* ------------------------------------------------------------------ */
/* Privileges                                                         */
/* ------------------------------------------------------------------ */

static int escalate(void) {
  static const unsigned char caps[16] = {
      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
  pid_t pid = getpid();
  int bad = 0;

  bad |= kernel_set_ucred_uid(pid, 0) != 0;
  bad |= kernel_set_ucred_ruid(pid, 0) != 0;
  bad |= kernel_set_ucred_svuid(pid, 0) != 0;
  bad |= kernel_set_ucred_rgid(pid, 0) != 0;
  bad |= kernel_set_ucred_svgid(pid, 0) != 0;
  bad |= kernel_set_ucred_authid(pid, 0x4801000000000013UL) != 0;
  bad |= kernel_set_ucred_caps(pid, caps) != 0;
  bad |= kernel_set_proc_rootdir(pid, KERNEL_ADDRESS_ROOTVNODE) != 0;
  bad |= kernel_set_proc_jaildir(pid, KERNEL_ADDRESS_ROOTVNODE) != 0;
  return bad ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* Southbridge, reboot thread                                         */
/* ------------------------------------------------------------------ */

static int get_sb_id(void) {
  uint32_t id = 0;
  size_t len = sizeof id;
  if (sysctlbyname("hw.sce_subsys_subid", &id, &len, NULL, 0) == 0)
    return (int)id;
  return -1;
}

static unsigned int le32(const unsigned char *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

/* bzImage header, command line and VRAM limits the kexec stage needs. */
static const char *check_handoff(const struct abl_orbis_handoff *h) {
  const unsigned char *k = h->kernel;
  if (h->kernel_size < 0x264 || k[0x1fe] != 0x55 || k[0x1ff] != 0xaa ||
      memcmp(k + 0x202, "HdrS", 4) || (k[0x206] | (k[0x207] << 8)) < 0x20c ||
      !(k[0x236] & 1))
    return "bzImage header invalid";
  if (strlen(h->cmdline) >= le32(k + 0x238))
    return "command line too long for this kernel";
  if (h->vram_mb < VRAM_MB_MIN || h->vram_mb > VRAM_MB_MAX)
    return "VRAM setting out of range";
  return NULL;
}

static int pack_kexec_args(int vram_mb, u16 fw_ver, int sb_val) {
  u32 sb_family = (u32)((sb_val >> 16) & 0xF);
  return (int)(((sb_family & 0xF) << KEXEC_SB_SHIFT) |
               ((u32)fw_ver << KEXEC_FW_SHIFT) |
               ((u32)vram_mb & KEXEC_VRAM_MASK));
}

static void shut_down_orbis(void) {
  long evf = ps_syscall(SYS_EVF_OPEN, "SceSysCoreReboot");
  ps_syscall(SYS_EVF_CANCEL, evf, 0x4000, 0);
  ps_syscall(SYS_EVF_CLOSE, evf);
  kill(1, SIGUSR1);
}

/* ------------------------------------------------------------------ */
/* Entry                                                              */
/* ------------------------------------------------------------------ */

int main(void) {
  signal(SIGTERM, SIG_IGN);

  /* 1. firmware */
  u16 fw_ver = get_firmware();
  if (!fw_ver) {
    unsigned int v = kernel_get_fw_version(); /* 0xMMmm0000 BCD */
    fw_ver = (u16)(((v >> 28) & 0xF) * 1000 + ((v >> 24) & 0xF) * 100 +
                   ((v >> 20) & 0xF) * 10 + ((v >> 16) & 0xF));
  }
  u16 norm = normalize_fw_ver(fw_ver);
  for (int i = 0; fw_table[i].fw_ver; i++)
    if (fw_table[i].fw_ver == norm) {
      g_fw = &fw_table[i];
      break;
    }
  if (!g_fw) {
    report("firmware %u not supported (no offset entry)", fw_ver);
    return 1;
  }
  get_kexec_blob(norm, &g_kexec_s, &g_kexec_e);
  if (!g_kexec_s || g_kexec_s == g_kexec_e) {
    report("no kexec blob for firmware %u", norm);
    return 1;
  }
  int sb_val = get_sb_id();
  report("ELF loader started, firmware %u, southbridge 0x%x", fw_ver,
         (unsigned)sb_val);

  /* 2. privileges */
  if (escalate())
    report("warning: privilege setup incomplete; disk access may fail");

  /* 3. ring 0 */
  report("entering kernel stage");
  long r = ps_syscall(SYS_KEXEC, (long)kernel_main);
  if (r < 0) {
    report("kexec syscall 11 failed (%ld, errno %d)", r, errno);
    return 1;
  }

  /* 4. ps4-abl */
  char *f[3];
  unsigned long long sz[2];
  int vram_mb = 0;

  struct abl_orbis_env env = {report, norm, (unsigned)((sb_val >> 16) & 0xF),
                              NETCONSOLE_TARGET};
  struct abl_orbis_handoff h;
  switch (abl_orbis_run(&env, &h)) {
  case ABL_ORBIS_EXIT:
    return 1;
  case ABL_ORBIS_HANDOFF: {
    const char *problem = check_handoff(&h);
    if (problem) {
      report("ps4-abl image rejected: %s", problem);
      return 1;
    }
    f[0] = (char *)h.kernel;
    sz[0] = h.kernel_size;
    f[1] = (char *)h.initrd;
    sz[1] = h.initrd_size;
    f[2] = (char *)h.cmdline;
    vram_mb = (int)h.vram_mb;
    break;
  }
  case ABL_ORBIS_NO_DISK:
  default:
    return 1; /* ps4-abl reported why */
  }

  /* 5. load Linux. Shut the PS4 system down only once that has worked. */
  report("loading Linux");
  r = ps_syscall(SYS_KEXEC_LOAD, f[0], sz[0], f[1], sz[1], f[2],
                 pack_kexec_args(vram_mb, fw_ver, sb_val));
  if (r) {
    report("STOP: Linux not loaded (%ld, errno %d%s). Restart the PS4 and try "
           "again.", r, errno, errno == ENOMEM ? ", not enough free memory"
           : errno == ENOSPC ? ", no safe place in memory" : "");
    return 1;
  }
  report("handing off to Linux");
  sleep(1);
  shut_down_orbis();
  for (;;)
    pause();
}
