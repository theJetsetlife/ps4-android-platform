$(call inherit-product, $(SRC_TARGET_DIR)/product/desktop_common.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
# Supply first-stage /init and the Android ramdisk tools for init_boot.img.
$(call inherit-product, $(SRC_TARGET_DIR)/product/generic_ramdisk.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system_ext.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/aosp_product.mk)

PRODUCT_NAME := ps4_android
PRODUCT_DEVICE := ps4
PRODUCT_BRAND := Android
PRODUCT_MODEL := PS4 Android Platform
PRODUCT_SHIPPING_API_LEVEL := 37
DEVICE_MANIFEST_FILE += device/sony/ps4/manifest.xml

# Vendor and ODM share system.img. Include their policy in the image file
# list and supply the framework services required by frozen VINTF matrices.
PRODUCT_PACKAGES += \
    vendor_compatibility_matrix.xml \
    selinux_policy_nonsystem \
    selinux_policy_vendor \
    selinux_policy_odm \
    hwservicemanager \
    android.hidl.allocator@1.0-service

PRODUCT_PACKAGES += \
    android.hardware.graphics.composer3-service.ps4 \
    android.hardware.graphics.allocator-service.minigbm \
    resize2fs \
    mapper.minigbm \
    libps4_fences \
    libps4_scanout \
    libEGL_mesa \
    libGLESv1_CM_mesa \
    libGLESv2_mesa \
    libgallium_dri \
    vulkan.radeon \
    libdrm_amdgpu \
    amdgpu.ids

# The Android 17 vendor APEX supplies the audio core and effect HALs.
PRODUCT_PACKAGES += com.android.hardware.audio
$(call inherit-product, frameworks/av/services/audiopolicy/audio_policy_config_vendor_1.mk)
$(call inherit-product, hardware/interfaces/audio/aidl/default/audio_effects.mk)
PRODUCT_COPY_FILES += \
    device/sony/ps4/audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/bluetooth_with_le_audio_policy_configuration_7_0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/bluetooth_with_le_audio_policy_configuration_7_0.xml

PRODUCT_VENDOR_PROPERTIES += \
    ro.hardware.egl=mesa \
    ro.hardware.vulkan=radeon

# Android 17 supplies this by default only on user builds. Require host
# authentication even when adbd selects its fallback network transport.
ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_SYSTEM_PROPERTIES += ro.adb.secure=1
endif

# Put the system-as-root image in the PS4 super partition and build a
# 32 GiB ext4 userdata image matching the PS4 GPT layout.
PRODUCT_USE_DYNAMIC_PARTITIONS := true
PRODUCT_USE_DYNAMIC_PARTITION_SIZE := true
PRODUCT_BUILD_SUPER_PARTITION := true
PRODUCT_BUILD_USERDATA_IMAGE := true

# Build Android product boot containers for verification. Header v4 and this
# kernel/init_boot linkage are not claims about the PS4 loader contract.
PRODUCT_BUILD_BOOT_IMAGE := true
PRODUCT_BUILD_INIT_BOOT_IMAGE := true
PRODUCT_BUILD_VENDOR_BOOT_IMAGE := false
PRODUCT_BUILD_RECOVERY_IMAGE := false

# Engineering bring-up only. Both services run in software, without a TEE.
ifeq ($(TARGET_BUILD_VARIANT),eng)
PRODUCT_PACKAGES += \
    android.hardware.security.keymint-service.nonsecure \
    com.android.hardware.gatekeeper.nonsecure
endif

# First stage reads the ramdisk fstab. Second stage parses /system/etc/init
# after switching root, when the ramdisk is no longer visible.
# The PS4 seeder override belongs in system_ext, parsed after system.
PRODUCT_COPY_FILES += \
    device/sony/ps4/init.ps4-prng.rc:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/init/init.ps4-prng.rc \
    device/sony/ps4/init.android-desktop.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.android-desktop.rc \
    device/sony/ps4/fstab.android-desktop:$(TARGET_COPY_OUT_RAMDISK)/first_stage_ramdisk/system/etc/fstab.android-desktop \
    device/sony/ps4/fstab.android-desktop:$(TARGET_COPY_OUT_SYSTEM)/etc/fstab.android-desktop \
    device/sony/ps4/init.ps4-data-resize.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.ps4-data-resize.rc

# Mount only a verified private Ruby desktop input tree. A partial tree must
# fail on the missing APKs instead of silently selecting a different launcher.
ifneq ($(wildcard device/sony/ps4/ruby/inputs/*),)
ifneq ($(shell cd device/sony/ps4/ruby/inputs && sha256sum -c ../17068098.sha256 >/dev/null && echo verified),verified)
$(error Missing or altered Ruby 17068098 desktop APKs)
endif
ifneq ($(shell cd device/sony/ps4/ruby/inputs && sha256sum -c ../17068098-libraries.sha256 >/dev/null && echo verified),verified)
$(error Missing or altered Ruby 17068098 desktop libraries)
endif
$(call soong_config_set,ps4,ruby_build,17068098)
PRODUCT_PACKAGES += \
    NexusLauncherRelease \
    SetupWizardPrebuilt_cl3b \
    SetupWizardDesktopPrebuilt_cl3b \
    Login \
    privapp-permissions-ps4-ruby-product.xml \
    privapp-permissions-ps4-ruby-system_ext.xml \
    vendor.google.libraries.desktop.serviceability.xml
PRODUCT_COPY_FILES += \
    device/sony/ps4/ruby/inputs/system/framework/vendor.google.libraries.desktop.serviceability.jar:$(TARGET_COPY_OUT_SYSTEM)/framework/vendor.google.libraries.desktop.serviceability.jar
PRODUCT_PACKAGE_OVERLAYS += device/sony/ps4/ruby/overlay
endif
