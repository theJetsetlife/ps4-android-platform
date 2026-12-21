// Only for a disposable VM. Use a fresh binderfs instance, never Android's live
// bus.
#include <errno.h>
#include <fcntl.h>
#include <linux/android/binder.h>
#include <linux/android/binderfs.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

_Static_assert(BINDER_CURRENT_PROTOCOL_VERSION == 8 &&
                   sizeof(struct binder_transaction_data) == 64,
               "requires 64-bit Binder");
#define CHECK(x)  \
  do {            \
    if (!(x)) {   \
      perror(#x); \
      exit(1);    \
    }             \
  } while (0)
static int bus;
static void send_command(uint32_t op, uint64_t value) {
  struct binder_transaction_data tx = {.code = 1,
                                       .data_size = sizeof(value),
                                       .data.ptr.buffer = (uintptr_t)&value};
  unsigned char buf[4 + sizeof(tx)];
  memcpy(buf, &op, 4);
  memcpy(buf + 4, &tx, sizeof(tx));
  struct binder_write_read io = {
      .write_buffer = (uintptr_t)buf,
      .write_size = op == BC_ENTER_LOOPER ? 4 : sizeof(buf)};
  CHECK(ioctl(bus, BINDER_WRITE_READ, &io) == 0 &&
        io.write_consumed == io.write_size);
}

static uint64_t receive(uint32_t expected) {
  for (;;) {
    unsigned char buf[512];
    struct binder_write_read io = {.read_buffer = (uintptr_t)buf,
                                   .read_size = sizeof(buf)};
    CHECK(ioctl(bus, BINDER_WRITE_READ, &io) == 0);
    for (size_t i = 0; i < io.read_consumed;) {
      uint32_t op;
      CHECK(i + 4 <= io.read_consumed);
      memcpy(&op, buf + i, 4);
      i += 4;
      if (op == BR_NOOP || op == BR_TRANSACTION_COMPLETE ||
          op == BR_SPAWN_LOOPER)
        continue;
      struct binder_transaction_data tx;
      CHECK(op == expected && i + sizeof(tx) <= io.read_consumed);
      memcpy(&tx, buf + i, sizeof(tx));
      uint64_t value;
      CHECK(tx.data_size == sizeof(value) && !tx.offsets_size);
      memcpy(&value, (void*)(uintptr_t)tx.data.ptr.buffer, sizeof(value));
      return value;
    }
  }
}

static void connect_bus(void) {
  bus = open("/probe/bus", O_RDWR | O_CLOEXEC);
  CHECK(bus >= 0);
  struct binder_version v = {0};
  CHECK(!ioctl(bus, BINDER_VERSION, &v) && v.protocol_version == 8);
  CHECK(mmap(NULL, 1 << 20, PROT_READ, MAP_PRIVATE, bus, 0) != MAP_FAILED);
}

#define REQUEST UINT64_C(0x80123456789abcde)
#ifdef __aarch64__
#include <android/binder_ibinder.h>

static void* create(void* data) { return data; }
static void destroy(void* data) { (void)data; }
static binder_status_t transact(AIBinder* binder, transaction_code_t code,
                               const AParcel* in, AParcel* out) {
  return STATUS_UNKNOWN_TRANSACTION;
}

// Exercise the native NDK proxy before the independent kernel transport test.
static void ping_local(void) {
  AIBinder_Class* cls = AIBinder_Class_define("org.ps4.probe.IPing", create,
                                             destroy, transact);
  CHECK(cls != NULL);
  AIBinder* binder = AIBinder_new(cls, NULL);
  CHECK(binder != NULL && !AIBinder_isRemote(binder));
  CHECK(AIBinder_ping(binder) == STATUS_OK);
  AIBinder_decStrong(binder);
  puts("PASS ARM64 local NDK ping");
}

int main(void) {
  ping_local();
  connect_bus();
  send_command(BC_TRANSACTION, REQUEST);
  CHECK(receive(BR_REPLY) == REQUEST + 7);
  puts("PASS ARM64 Binder v8 request and reply");
  return 0;
}
#else
static void setup_bus(void) {
  CHECK(!mkdir("/probe", 0755));
  CHECK(!mount("binder", "/probe", "binder", 0, NULL));
  int fd = open("/probe/binder-control", O_RDWR);
  struct binderfs_device dev = {.name = "bus"};
  CHECK(fd >= 0 && !ioctl(fd, BINDER_CTL_ADD, &dev));
  close(fd);
  connect_bus();
  int dummy = 0;
  CHECK(!ioctl(bus, BINDER_SET_CONTEXT_MGR, &dummy));
  send_command(BC_ENTER_LOOPER, 0);
}
static void serve(void) {
  uint64_t request = receive(BR_TRANSACTION);
  CHECK(request == REQUEST);
  puts("PASS x86_64 received ARM64 request");
  send_command(BC_REPLY, request + 7);
}
#endif
