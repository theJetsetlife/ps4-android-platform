# Googlebook PS4 Linux loader as an ELF payload (ps-payload-dev PS4 SDK).
#
#   make PS4_PAYLOAD_SDK=/path/to/ps4-sdk
#
# Output: build/googlebook-loader.elf, sent to an ELF loader
# (nexHEN elfldr port 9021, or binldr port 9090 which forwards ELFs).

PS4_PAYLOAD_SDK ?= $(HOME)/opt/ps-payload-sdk/ps4
include $(PS4_PAYLOAD_SDK)/toolchain/orbis.mk

# ps4-abl (the Android bootloader) and libavb, built from their own tree.
ABL     ?= ../ps4-abl
include $(ABL)/keys/trusted.mk
ABL_KEYS ?= $(addprefix $(ABL)/keys/,$(ABL_TRUSTED))
AVB_DIR := $(ABL)/third_party/avb/libavb

ELF     := build/googlebook-loader.elf
SRCS    := src/main.c src/fw_detect.c
ABL_SRC := $(addprefix $(ABL)/src/,util.c gpt.c misc.c bootimg.c bootconfig.c \
             boot.c avb_sysdeps.c fastboot.c menu.c) \
           $(ABL)/platform/orbis/abl_orbis.c build/abl_keys.c
AVB_SRC := $(addprefix $(AVB_DIR)/,avb_chain_partition_descriptor.c avb_cmdline.c \
  avb_crc32.c avb_crypto.c avb_descriptor.c avb_footer.c avb_hash_descriptor.c \
  avb_hashtree_descriptor.c avb_kernel_cmdline_descriptor.c avb_mldsa.c \
  avb_property_descriptor.c avb_rsa.c avb_slot_verify.c avb_util.c \
  avb_vbmeta_image.c avb_version.c crypto/mldsa_impl.c crypto/sha256_impl.c \
  crypto/sha512_impl.c)
AVB_OBJ := $(patsubst $(AVB_DIR)/%.c,build/avb/%.o,$(AVB_SRC))
ABL_OBJ := $(patsubst %.c,build/abl/%.o,$(notdir $(ABL_SRC)))
BLOBS   := $(wildcard kexec/*/kexec.bin)
CFLAGS  := -O2 -Wall -Werror -Wno-unused-function -Isrc -I$(ABL)/platform/orbis \
           -Wa,-I$(CURDIR)
# Release default. NETCONSOLE= opts out. A private build can specify a unicast receiver.
NETCONSOLE ?= 6666@239.255.66.66/01:00:5e:7f:42:42
ifneq ($(NETCONSOLE),)
CFLAGS += -DNETCONSOLE_TARGET='"$(NETCONSOLE)"'
endif
ABL_CFLAGS := -O2 -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I$(ABL)/src
AVB_CFLAGS := -O2 -std=gnu11 -DAVB_COMPILATION -Wall -Werror \
              -Wno-unused-parameter -Wno-format -I$(AVB_DIR)/crypto

all: $(ELF)

# Re-link when changing the receiver, even with a populated build directory.
.PHONY: force-loader
$(ELF): force-loader $(SRCS) $(wildcard src/*.h) $(BLOBS) $(ABL_OBJ) $(AVB_OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(ABL_OBJ) $(AVB_OBJ) -ldl
	sha256sum $@ > $@.sha256

# libavb must be the unmodified, pinned copy.
build/avb.verified: $(ABL)/third_party/avb/SHA256SUMS $(AVB_SRC)
	@mkdir -p build
	cd $(ABL)/third_party/avb && sha256sum --quiet -c SHA256SUMS
	@touch $@

build/avb/%.o: $(AVB_DIR)/%.c build/avb.verified
	@mkdir -p $(dir $@)
	$(CC) $(AVB_CFLAGS) -c $< -o $@

build/abl_keys.c: $(ABL)/tools/embed_keys.py $(ABL)/keys/trusted.mk $(ABL_KEYS)
	@mkdir -p build
	python3 $(ABL)/tools/embed_keys.py $@ $(ABL_KEYS)

vpath %.c $(ABL)/src $(ABL)/platform/orbis build
build/abl/%.o: %.c $(wildcard $(ABL)/src/*.h $(ABL)/platform/orbis/*.h)
	@mkdir -p build/abl
	$(CC) $(ABL_CFLAGS) -c $< -o $@

clean:
	rm -rf build

.PHONY: all clean
