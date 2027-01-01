# ps4-abl host build and tests. The payload build links the same sources into
# googlebook-loader-elf with orbis-clang (see payload.mk).
# Override AOSP and BUILD_ROOT for a checkout outside the Android environment.
AOSP ?= $(if $(ANDROID_BUILD_TOP),$(ANDROID_BUILD_TOP),$(HOME)/aosp)
BUILD_ROOT ?= $(AOSP)/out-ps4-r5
OUT ?= $(BUILD_ROOT)/target/product/ps4
LAYOUT ?= ../../tools/ps4-layout.sfdisk
include keys/trusted.mk
KEYS ?= $(addprefix keys/,$(ABL_TRUSTED))

SAN := -fsanitize=address,undefined
CFLAGS := -std=c11 -O2 -g -Wall -Wextra -Werror -Isrc $(SAN)
LIB := src/util.c src/gpt.c src/misc.c src/bootimg.c src/bootconfig.c
ABL := $(LIB) src/boot.c src/avb_sysdeps.c src/fastboot.c src/menu.c build/keys.c

AVB_DIR := third_party/avb/libavb
AVB_SRC := $(addprefix $(AVB_DIR)/,avb_chain_partition_descriptor.c avb_cmdline.c \
  avb_crc32.c avb_crypto.c avb_descriptor.c avb_footer.c avb_hash_descriptor.c \
  avb_hashtree_descriptor.c avb_kernel_cmdline_descriptor.c avb_mldsa.c \
  avb_property_descriptor.c avb_rsa.c avb_slot_verify.c avb_util.c \
  avb_vbmeta_image.c avb_version.c crypto/mldsa_impl.c crypto/sha256_impl.c \
  crypto/sha512_impl.c)
# external/avb Android.bp avb_defaults, minus host-only bits.
AVB_CFLAGS := -std=gnu11 -O2 -g -DAVB_COMPILATION -Wall -Wextra -Werror \
  -Wno-unused-parameter -Wno-format -I$(AVB_DIR)/crypto $(SAN)
# avb_rsa.c shifts a promoted uint8_t by 24 (upstream, harmless in practice);
# libavb stays unmodified, so UBSan's shift check is off for libavb only.
AVB_CFLAGS += -fno-sanitize=shift
# GCC-only false positive (upstream builds libavb with clang).
ifneq ($(findstring clang,$(shell $(CC) --version)),clang)
AVB_CFLAGS += -Wno-maybe-uninitialized
endif
AVB_OBJ := $(patsubst $(AVB_DIR)/%.c,build/avb/%.o,$(AVB_SRC))

build/avb/%.o: $(AVB_DIR)/%.c build/avb.verified
	@mkdir -p $(dir $@)
	$(CC) $(AVB_CFLAGS) -c $< -o $@

# Refuse to build if anything under third_party/avb was edited.
build/avb.verified: third_party/avb/SHA256SUMS $(AVB_SRC)
	@mkdir -p build
	cd third_party/avb && sha256sum --quiet -c SHA256SUMS
	@touch $@

build/keys.c: tools/embed_keys.py keys/trusted.mk $(KEYS)
	@mkdir -p build
	python3 tools/embed_keys.py $@ $(KEYS)

build/host_test: tests/host_test.c $(LIB) src/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/host_test.c $(LIB)

build/e2e_test: tests/e2e_test.c $(ABL) $(AVB_OBJ) src/*.h
	$(CC) $(CFLAGS) -o $@ tests/e2e_test.c $(ABL) $(AVB_OBJ)

# With throwaway keys: the key table comes from tests/channel_test.sh.
build/chan/channel_test: tests/channel_test.c build/chan/keys.c $(ABL) $(AVB_OBJ) src/*.h
	$(CC) $(CFLAGS) -o $@ tests/channel_test.c $(filter-out build/keys.c,$(ABL)) build/chan/keys.c $(AVB_OBJ)

build/fb_server: tests/fb_server.c $(ABL) $(AVB_OBJ) src/*.h
	$(CC) $(CFLAGS) -o $@ tests/fb_server.c $(ABL) $(AVB_OBJ)

# ps4-abl on Linux (the reboot path and Linux-hosted OEM bootloader mode);
# the device build is the Soong module in device/sony/ps4/ps4-abl.
build/ps4-abl-kexec: platform/linux/abl_linux.c $(ABL) $(AVB_OBJ) src/*.h
	$(CC) $(CFLAGS) -o $@ platform/linux/abl_linux.c $(ABL) $(AVB_OBJ)

build/ps4-abl-bootloader: platform/linux/abl_bootloader.c $(ABL) $(AVB_OBJ) src/*.h
	$(CC) $(CFLAGS) -o $@ platform/linux/abl_bootloader.c $(ABL) $(AVB_OBJ)

build/conformance: tests/conformance.cc $(LIB) src/*.h
	@mkdir -p build/lib
	for f in $(LIB); do $(CC) $(CFLAGS) -c $$f -o build/lib/$$(basename $$f .c).o || exit 1; done
	$(CXX) -std=c++17 -O1 -g -Wall -Werror -Wno-invalid-offsetof $(SAN) \
	  -I$(AOSP)/system/tools/mkbootimg/include \
	  -I$(AOSP)/bootable/recovery/bootloader_message/include \
	  -I$(AOSP)/hardware/interfaces/boot/1.1/default/boot_control/include \
	  -o $@ tests/conformance.cc $(patsubst src/%.c,build/lib/%.o,$(LIB))

test: build/host_test build/conformance build/e2e_test build/fb_server build/ps4-abl-kexec build/ps4-abl-bootloader
	./build/conformance
	./build/host_test $(OUT)/boot.img $(OUT)/init_boot.img $(DISK)
	tools/make_test_recovery.sh $(BUILD_ROOT)/host/linux-x86/bin $(OUT) \
	  $(AOSP)/external/avb/test/data/testkey_rsa4096.pem build/rec >/dev/null
	./build/e2e_test $(LAYOUT) $(OUT)/boot.img $(OUT)/init_boot.img $(OUT)/vbmeta.img \
	  build/rec/recovery.img build/rec/vbmeta.img
	tests/fastboot_client_test.sh $(LAYOUT) $(OUT)
	tests/linux_kexec_test.sh $(LAYOUT) $(OUT)
	tests/channel_test.sh $(LAYOUT) $(OUT) $(BUILD_ROOT)/host/linux-x86/bin/avbtool \
	  $(AOSP)/external/avb/test/data/testkey_rsa4096.pem

clean:
	rm -rf build

.PHONY: test clean
