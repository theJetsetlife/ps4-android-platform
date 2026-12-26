// SPDX-License-Identifier: BSD-2-Clause
// Conformance: our offset-based codecs against the AOSP headers themselves.
// Built only on the host, with -I to the AOSP tree (the headers are read, not
// copied into this repo).
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <bootimg/bootimg.h>
#include <private/boot_control_definition.h>

extern "C" {
#include "../src/bootimg.h"
#include "../src/misc.h"
}

static int fails;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
      fails++;                                                      \
    }                                                               \
  } while (0)

// Reference CRC copied in behaviour from libboot_control (table-driven 0xEDB88320).
static uint32_t ref_crc(const uint8_t *b, size_t n) {
  uint32_t r = ~0u;
  for (size_t i = 0; i < n; i++) {
    r ^= b[i];
    for (int k = 0; k < 8; k++) r = (r >> 1) ^ (0xEDB88320u & (0u - (r & 1)));
  }
  return ~r;
}

int main() {
  // --- misc layout ---
  CHECK(sizeof(bootloader_message) == MISC_BCB_SIZE);
  CHECK(offsetof(bootloader_message_ab, slot_suffix) == MISC_CTRL_OFFSET);
  CHECK(sizeof(bootloader_control) == MISC_CTRL_SIZE);
  CHECK(offsetof(bootloader_control, magic) == 4);
  CHECK(offsetof(bootloader_control, version) == 8);
  CHECK(offsetof(bootloader_control, slot_info) == 12);
  CHECK(offsetof(bootloader_control, crc32_le) == 28);
  CHECK(sizeof(slot_metadata) == 2);
  CHECK(BOOT_CTRL_MAGIC == ABL_BOOT_CTRL_MAGIC && BOOT_CTRL_VERSION == ABL_BOOT_CTRL_VERSION);

  // --- bitfields: every value of every field, both directions ---
  std::srand(1);
  for (int iter = 0; iter < 20000; iter++) {
    bootloader_control ref;
    std::memset(&ref, 0, sizeof ref);
    std::memcpy(ref.slot_suffix, iter & 1 ? "_b" : "_a", 3);
    ref.magic = BOOT_CTRL_MAGIC;
    ref.version = BOOT_CTRL_VERSION;
    ref.nb_slot = 1 + std::rand() % 4;
    ref.recovery_tries_remaining = std::rand() % 8;
    ref.merge_status = std::rand() % 8;
    for (auto &s : ref.slot_info) {
      s.priority = std::rand() % 16;
      s.tries_remaining = std::rand() % 8;
      s.successful_boot = std::rand() % 2;
      s.verity_corrupted = std::rand() % 2;
    }
    ref.crc32_le = ref_crc(reinterpret_cast<uint8_t *>(&ref), 28);

    ab_ctrl c;
    CHECK(ab_ctrl_decode(reinterpret_cast<uint8_t *>(&ref), &c) == ABL_OK);
    CHECK(c.nb_slot == ref.nb_slot);
    CHECK(c.recovery_tries_remaining == ref.recovery_tries_remaining);
    CHECK(c.merge_status == ref.merge_status);
    for (int i = 0; i < 4; i++) {
      CHECK(c.slot[i].priority == ref.slot_info[i].priority);
      CHECK(c.slot[i].tries_remaining == ref.slot_info[i].tries_remaining);
      CHECK(c.slot[i].successful_boot == ref.slot_info[i].successful_boot);
      CHECK(c.slot[i].verity_corrupted == ref.slot_info[i].verity_corrupted);
    }
    uint8_t out[MISC_CTRL_SIZE];
    ab_ctrl_encode(&c, out);
    CHECK(std::memcmp(out, &ref, MISC_CTRL_SIZE) == 0);
    if (fails) break;
  }

  // Fresh state equals what libboot_control's InitDefaultBootloaderControl writes.
  {
    ab_ctrl c;
    ab_ctrl_init(&c, 2, 0);
    uint8_t out[MISC_CTRL_SIZE];
    ab_ctrl_encode(&c, out);
    bootloader_control ref;
    std::memset(&ref, 0, sizeof ref);
    std::memcpy(ref.slot_suffix, "_a", 3);
    ref.magic = BOOT_CTRL_MAGIC;
    ref.version = BOOT_CTRL_VERSION;
    ref.nb_slot = 2;
    ref.slot_info[0].priority = 7;
    ref.slot_info[0].tries_remaining = 7;
    ref.slot_info[0].successful_boot = 1;
    ref.slot_info[1].priority = 7;
    ref.slot_info[1].tries_remaining = 7;
    ref.crc32_le = ref_crc(reinterpret_cast<uint8_t *>(&ref), 28);
    CHECK(std::memcmp(out, &ref, MISC_CTRL_SIZE) == 0);
  }

  // --- boot image layouts ---
  CHECK(sizeof(boot_img_hdr_v3) == BOOT_HDR_V3_SIZE);
  CHECK(sizeof(boot_img_hdr_v4) == BOOT_HDR_V4_SIZE);
  CHECK(offsetof(boot_img_hdr_v3, kernel_size) == 8);
  CHECK(offsetof(boot_img_hdr_v3, ramdisk_size) == 12);
  CHECK(offsetof(boot_img_hdr_v3, os_version) == 16);
  CHECK(offsetof(boot_img_hdr_v3, header_size) == 20);
  CHECK(offsetof(boot_img_hdr_v3, header_version) == 40);
  CHECK(offsetof(boot_img_hdr_v3, cmdline) == 44);
  CHECK(sizeof(((boot_img_hdr_v3 *)0)->cmdline) == BOOT_CMDLINE_SIZE);
  CHECK(offsetof(boot_img_hdr_v4, signature_size) == 1580);

  CHECK(sizeof(vendor_boot_img_hdr_v3) == VBOOT_HDR_V3_SIZE);
  CHECK(sizeof(vendor_boot_img_hdr_v4) == VBOOT_HDR_V4_SIZE);
  CHECK(offsetof(vendor_boot_img_hdr_v3, header_version) == 8);
  CHECK(offsetof(vendor_boot_img_hdr_v3, page_size) == 12);
  CHECK(offsetof(vendor_boot_img_hdr_v3, vendor_ramdisk_size) == 24);
  CHECK(offsetof(vendor_boot_img_hdr_v3, cmdline) == 28);
  CHECK(offsetof(vendor_boot_img_hdr_v3, header_size) == 2096);
  CHECK(offsetof(vendor_boot_img_hdr_v3, dtb_size) == 2100);
  CHECK(offsetof(vendor_boot_img_hdr_v3, dtb_addr) == 2104);
  CHECK(offsetof(vendor_boot_img_hdr_v4, vendor_ramdisk_table_size) == 2112);
  CHECK(offsetof(vendor_boot_img_hdr_v4, vendor_ramdisk_table_entry_num) == 2116);
  CHECK(offsetof(vendor_boot_img_hdr_v4, vendor_ramdisk_table_entry_size) == 2120);
  CHECK(offsetof(vendor_boot_img_hdr_v4, bootconfig_size) == 2124);
  CHECK(sizeof(vendor_ramdisk_table_entry_v4) == VBOOT_TABLE_ENTRY_MIN);
  CHECK(offsetof(vendor_ramdisk_table_entry_v4, ramdisk_type) == 8);
  CHECK(offsetof(vendor_ramdisk_table_entry_v4, ramdisk_name) == 12);

  std::printf("conformance: %s\n", fails ? "FAILED" : "all checks pass");
  return fails ? 1 : 0;
}
