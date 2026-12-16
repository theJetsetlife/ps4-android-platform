TARGET_BOARD_PLATFORM := ps4
TARGET_BOOTLOADER_BOARD_NAME := ps4

# The upstream x86_64 variant is a compatible baseline. Modules in
# hardware/ps4 use their own btver2 compiler flags.
TARGET_ARCH := x86_64
TARGET_ARCH_VARIANT := x86_64
TARGET_CPU_ABI := x86_64

TARGET_NO_BOOTLOADER := true
TARGET_NO_KERNEL := false

# Verification containers use Android header v4; this does not establish the
# PS4 loader's actual boot-image contract.
BOARD_BOOT_HEADER_VERSION := 4
BOARD_MKBOOTIMG_ARGS += --header_version $(BOARD_BOOT_HEADER_VERSION)
BOARD_KERNEL_PAGESIZE := 4096
BOARD_INIT_BOOT_HEADER_VERSION := 4
BOARD_MKBOOTIMG_INIT_ARGS += --header_version $(BOARD_INIT_BOOT_HEADER_VERSION)

# Build the read-only system payload using the Ruby filesystem format.
# The PS4 loader and physical partition layout are qualified separately.
BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := erofs

BOARD_VENDOR_SEPOLICY_DIRS += device/sony/ps4/sepolicy
