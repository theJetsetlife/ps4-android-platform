TARGET_BOARD_PLATFORM := ps4
TARGET_BOOTLOADER_BOARD_NAME := ps4

# Android 17 uses this legacy-named switch to install the vendor AIDL
# ISupplicant/default lazy service alongside wpa_supplicant.
WIFI_HIDL_UNIFIED_SUPPLICANT_SERVICE_RC_ENTRY := true

# Every PS4 has AMD Jaguar cores (btver2): AVX, but no AVX2, BMI2 or FMA.
# The Product 35 kit and soong-jaguar-feature-list.patch add this variant to the build system.
TARGET_ARCH := x86_64
TARGET_ARCH_VARIANT := jaguar
TARGET_CPU_ABI := x86_64

# ARM64 native bridge (Digitalis Apache-2.0 Berberis ARM64 guest): adds arm64-v8a
# ABI and builds the Android 17 arm64 guest libraries and host proxies from source.
include device/sony/ps4/native-bridge/BoardConfig.mk

# AOSP's Android desktop reference uses 160 dpi. Keep the 1080p HDMI desktop
# at the same physical density until display measurements justify changing it.
TARGET_SCREEN_DENSITY := 160

TARGET_NO_BOOTLOADER := true
TARGET_NO_KERNEL := false

# Marvell Wi-Fi loads on the Android init boot event. Keep modules out of
# the ramdisk and omit the default boot-time modules.load list.
# PS4_KERNEL_MODULES: folder inside the Android tree with another kernel's modules.
PS4_KERNEL_MODULES ?= device/sony/ps4/kernel/prebuilt-7.3
BOARD_VENDOR_KERNEL_MODULES := \
    $(PS4_KERNEL_MODULES)/mwifiex.ko \
    $(PS4_KERNEL_MODULES)/mwifiex_sdio.ko
BOARD_VENDOR_KERNEL_MODULES_LOAD := false
BOARD_VENDOR_KERNEL_MODULES_BLOCKLIST_FILE := device/sony/ps4/wifi/modules.blocklist
BOARD_DO_NOT_STRIP_VENDOR_MODULES := true

# Verification containers use Android header v4; this does not establish the
# PS4 loader's actual boot-image contract.
BOARD_BOOT_HEADER_VERSION := 4
BOARD_MKBOOTIMG_ARGS += --header_version $(BOARD_BOOT_HEADER_VERSION)
BOARD_KERNEL_PAGESIZE := 4096
BOARD_INIT_BOOT_HEADER_VERSION := 4
BOARD_MKBOOTIMG_INIT_ARGS += --header_version $(BOARD_INIT_BOOT_HEADER_VERSION)

# Match the observed PS4 layout: 14 GiB super, 128 MiB boot, 16 MiB init_boot,
# and 8 MiB vbmeta slots. The installed userdata partition holds 32 GiB.
BOARD_BOOTIMAGE_PARTITION_SIZE := 134217728
BOARD_INIT_BOOT_IMAGE_PARTITION_SIZE := 16777216

# Recovery (adb reboot recovery / adb reboot fastboot -> fastbootd). The
# recovery_a/b partitions are 32 MiB, too small for the 19 MB kernel plus a
# ramdisk, so recovery.img carries only the recovery ramdisk; ps4-abl boots it
# with the same slot's AVB-verified boot kernel and command line.
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 33554432
BOARD_EXCLUDE_KERNEL_FROM_RECOVERY_IMAGE := true
TARGET_RECOVERY_FSTAB := device/sony/ps4/fstab.android-desktop
BOARD_SUPER_PARTITION_SIZE := 15032385536
BOARD_SUPER_PARTITION_ALIGNMENT := 1048576
BOARD_SUPER_PARTITION_GROUPS := ps4_dynamic_partitions
BOARD_PS4_DYNAMIC_PARTITIONS_PARTITION_LIST := system
# A/B devices require the sum of dynamic group maxima to fit in half of super.
# Keep 1 MiB below that 7 GiB limit for LP metadata and alignment.
BOARD_PS4_DYNAMIC_PARTITIONS_SIZE := 7515144192
BOARD_BUILD_SUPER_IMAGE_BY_DEFAULT := true
BOARD_USERDATAIMAGE_PARTITION_SIZE := 34359738368
BOARD_USERDATAIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_USES_METADATA_PARTITION := true
TARGET_USERIMAGES_USE_EXT4 := true

# Native Android 17 A/B OTA updates (physical A/B inside the 14 GiB dynamic
# super partition + dedicated A/B boot, init_boot, recovery, and vbmeta slots).
AB_OTA_UPDATER := true
AB_OTA_PARTITIONS := \
    boot \
    init_boot \
    recovery \
    system \
    vbmeta

# PS4_AVB_KEY names the private release key, kept outside the source. Without it
# the images get AOSP's public test key, which a console
# that is on a release channel refuses.
# The system hashtree stays enforced in eng.
BOARD_AVB_ENABLE := true
BOARD_AVB_ALGORITHM := SHA256_RSA4096
ifneq ($(PS4_AVB_KEY),)
ifeq ($(wildcard $(PS4_AVB_KEY)),)
$(error PS4_AVB_KEY names a file that does not exist: $(PS4_AVB_KEY))
endif
BOARD_AVB_KEY_PATH := $(PS4_AVB_KEY)
else
BOARD_AVB_KEY_PATH := external/avb/test/data/testkey_rsa4096.pem
endif
BOARD_AVB_SYSTEM_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_DISABLE_HASHTREE_FOR_ENG := false

# Keep the Android boot-container command line aligned with the external loader bundle.
# Eng and userdebug send every kernel message level, debug included, to the
# console and netconsole.
PS4_KERNEL_LOGLEVEL := $(if $(filter user,$(TARGET_BUILD_VARIANT)),7,8)
BOARD_KERNEL_CMDLINE += console=tty0 panic=0 loglevel=$(PS4_KERNEL_LOGLEVEL) \
    printk.devkmsg=on printk.time=1 log_buf_len=8M \
    ia32_emulation=true \
    androidboot.hardware=android-desktop \
    androidboot.hardware.platform=android-desktop \
    androidboot.slot_suffix=_a androidboot.force_normal_boot=1 \
    androidboot.verifiedbootstate=orange androidboot.veritymode=enforcing \
    androidboot.selinux=enforcing \
    androidboot.hypervisor.vm.supported=0 \
    androidboot.hypervisor.protected_vm.supported=0 \
    androidboot.boot_part_uuid=461befee-a437-4cde-9d9d-b3d8a7d3f5a1
# Keep VT mode setting and logging, but suppress fbcon before takeover.
# Only an explicit diagnostic build should display console text.
ifneq ($(PS4_KERNEL_LOG_ON_TV),true)
BOARD_KERNEL_CMDLINE += ps4_silent_hdmi vt.color=0x00 vt.global_cursor_default=0
endif

# Build the read-only system payload using the Ruby filesystem format.
# The PS4 loader and physical partition layout are qualified separately.
BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := erofs

BOARD_VENDOR_SEPOLICY_DIRS += device/sony/ps4/sepolicy
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += device/sony/ps4/sepolicy_private
