$(call inherit-product, $(SRC_TARGET_DIR)/product/desktop_common.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system_ext.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/aosp_product.mk)

PRODUCT_NAME := ps4_android
PRODUCT_DEVICE := ps4
PRODUCT_BRAND := Android
PRODUCT_MODEL := PS4 Android Platform

PRODUCT_PACKAGES += \
    android.hardware.graphics.composer3-service.ps4 \
    android.hardware.graphics.allocator-service.minigbm \
    mapper.minigbm \
    libps4_fences \
    libps4_scanout

# Define the product for component builds while boot integration is in progress.
PRODUCT_BUILD_BOOT_IMAGE := false
PRODUCT_BUILD_INIT_BOOT_IMAGE := false
PRODUCT_BUILD_VENDOR_BOOT_IMAGE := false
PRODUCT_BUILD_RECOVERY_IMAGE := false
