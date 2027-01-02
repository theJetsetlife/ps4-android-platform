# Use AOSP's release ART on this eng product. Product 31 repeatedly lost
# SystemUI during startup with libartd. Keep the eng shell and diagnostics.
PRODUCT_ART_TARGET_INCLUDE_DEBUG_BUILD := false

# The eng default (runtime_libart.mk) turns off every build-time dexpreopt and every
# on-device dexopt to speed up platform iteration. On this CPU that leaves system_server,
# the framework and every app running in the interpreter: system_server needs minutes to
# start, and the framework Watchdog kills it before it finishes. Compile at build time.
# OVERRIDE_DISABLE_DEXOPT_ALL is a plain make variable read with ?= in runtime_libart.mk.
OVERRIDE_DISABLE_DEXOPT_ALL := false
# With a profile available the default filter is speed-profile, which compiles only the
# methods the profile names. services.jar is 37 MB and the profile covers a small part of
# it, so first boot spent over a minute in interpreted package-manager and permission code.
# Compile system_server's jars and the apps in full.
PRODUCT_SYSTEM_SERVER_COMPILER_FILTER := speed
PRODUCT_DEX_PREOPT_DEFAULT_COMPILER_FILTER := speed

$(call inherit-product, $(SRC_TARGET_DIR)/product/desktop_common.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/large_screen_common.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
# ARM64 native bridge (Digitalis): installs libberberis_arm64.so, host proxies,
# Android 17 arm64 guest libraries, binfmt_misc runners, and self-check binary.
$(call inherit-product, device/sony/ps4/native-bridge/native-bridge.mk)
# Supply first-stage /init and the Android ramdisk tools for init_boot.img.
$(call inherit-product, $(SRC_TARGET_DIR)/product/generic_ramdisk.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system_ext.mk)

# Keep the standard apps (including Camera2 and Calendar) without inheriting
# telephony_product.mk, sample APNs or the mobile data roaming default.
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_product.mk)
$(call inherit-product-if-exists, frameworks/base/data/sounds/AllAudio.mk)
PRODUCT_PRODUCT_PROPERTIES += ro.config.notification_sound?=pixiedust.ogg
PRODUCT_PACKAGES += \
    initial-package-stopped-states-aosp.xml \
    messaging \
    PhotoTable \
    preinstalled-packages-platform-aosp-product.xml \
    ThemePicker

# ps4-abl's reboot path and Linux-hosted OEM bootloader mode: a PS4 hardware
# reset only returns to the PS4 system, so every Android reboot, recovery,
# bootloader, fastbootd and OTA slot transition runs via kexec (ps4-abl/).
PRODUCT_PACKAGES += \
    ps4-abl-kexec \
    ps4-abl-kexec-recovery \
    ps4-abl-bootloader

# DualShock 4 pairings carried over from the PS4 system software (bt-bonds/)
PRODUCT_PACKAGES += ps4-bt-bonds

# Native Android 17 A/B Boot Control HAL, OTA update_engine, post-boot
# verifier, OEM Lock HAL, and Settings System Update integration.
PRODUCT_PACKAGES += \
    com.android.hardware.boot \
    android.hardware.boot-service.default_recovery \
    android.hardware.oemlock-service.ps4 \
    bootctl \
    update_engine \
    update_engine_client \
    update_engine_sideload \
    update_verifier \
    otapreopt_script \
    Ps4SystemUpdater \
    Ps4MicrophoneMessage \
    Ps4RebootToOrbis

AB_OTA_POSTINSTALL_CONFIG += \
    RUN_POSTINSTALL_system=true \
    POSTINSTALL_PATH_system=system/bin/otapreopt_script \
    FILESYSTEM_TYPE_system=erofs \
    POSTINSTALL_OPTIONAL_system=true

# OEM unlocking + FRP persistent data block (/dev/block/by-name/frp_persist).
PRODUCT_SYSTEM_PROPERTIES += ro.oem_unlock_supported=1
PRODUCT_VENDOR_PROPERTIES += ro.frp.pst=/dev/block/by-name/frp_persist

PRODUCT_USE_HSUM := true
PRODUCT_CHARACTERISTICS := desktop
PRODUCT_PACKAGE_OVERLAYS += device/sony/ps4/overlay

# OpenBook's Android 17 desktop framework and SystemUI behavior, fused with Ruby's existing Google launcher.
PRODUCT_PACKAGES += \
    Ps4DesktopFrameworkOverlay \
    Ps4DesktopSystemUIOverlay
PRODUCT_RELEASE_CONFIG_MAPS += device/sony/ps4/desktop/release/release_config_map.textproto

# OpenBook's USB UVC camera path using AOSP's external camera provider.
PRODUCT_PACKAGES += android.hardware.camera.provider-V1-external-service
DEVICE_MANIFEST_FILE += device/sony/ps4/desktop/camera/manifest.xml
PRODUCT_COPY_FILES += \
    device/sony/ps4/desktop/camera/external_camera_config.xml:$(TARGET_COPY_OUT_VENDOR)/etc/external_camera_config.xml \
    device/sony/ps4/desktop/camera/standin/640x480.jpg:$(TARGET_COPY_OUT_VENDOR)/etc/camera_standin/640x480.jpg \
    device/sony/ps4/desktop/camera/standin/1280x720.jpg:$(TARGET_COPY_OUT_VENDOR)/etc/camera_standin/1280x720.jpg \
    device/sony/ps4/desktop/camera/standin/1920x1080.jpg:$(TARGET_COPY_OUT_VENDOR)/etc/camera_standin/1920x1080.jpg \
    frameworks/native/data/etc/android.hardware.camera.external.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.camera.external.xml
PRODUCT_COPY_FILES += \
    device/sony/ps4/display_settings.xml:$(TARGET_COPY_OUT_VENDOR)/etc/display_settings.xml \
    device/sony/ps4/fstab.android-desktop:$(TARGET_COPY_OUT_VENDOR)/etc/fstab.android-desktop \
    device/sony/ps4/ueventd.rc:$(TARGET_COPY_OUT_VENDOR)/etc/ueventd.rc

PRODUCT_NAME := ps4_android
PRODUCT_DEVICE := ps4
PRODUCT_BRAND := Android
# PRODUCT_NAME and PRODUCT_DEVICE are internal lunch/build identifiers.
# PRODUCT_MODEL supplies Android's user-facing model and default device name.
PRODUCT_MODEL := PlayStation 4
PRODUCT_SHIPPING_API_LEVEL := 37
DEVICE_MANIFEST_FILE += device/sony/ps4/manifest.xml

# OpenBook boot animation (480x480, centered by Android bootanimation); Ruby's source asset remains available.
PRODUCT_COPY_FILES += \
    device/sony/ps4/desktop/media/bootanimation.zip:$(TARGET_COPY_OUT_PRODUCT)/media/bootanimation.zip

# The kernel must come from the same folder as its modules (see BoardConfig.mk).
PRODUCT_COPY_FILES += \
    $(or $(PS4_KERNEL_MODULES),device/sony/ps4/kernel/prebuilt-7.3)/bzImage:kernel

# Vendor and ODM share system.img. Include their policy in the image file
# list and supply the framework services required by frozen VINTF matrices.
PRODUCT_PACKAGES += \
    vendor_compatibility_matrix.xml \
    selinux_policy_nonsystem \
    selinux_policy_vendor \
    selinux_policy_odm \
    hwservicemanager \
    android.hidl.allocator@1.0-service \
    android.hardware.drm-service.clearkey \
    shell_and_utilities_vendor

# base_vendor.mk is deliberately NOT inherited: it would pull in the recovery modules
# (PRODUCT_BUILD_RECOVERY_IMAGE := false) and set ro.zygote?=zygote32, which is wrong on
# a core_64_bit_only product. shell_and_utilities_vendor is the one piece of it that is
# a real gap - it supplies /vendor/bin/sh and /vendor/bin/toybox for vendor init scripts.

# This product inherits no vendor makefile layer, which is where upstream
# installs the system feature declarations. Without them hasSystemFeature()
# is false for everything: no EthernetService is created, so the wired
# interface is never given an address by the framework, and UsbService never
# starts.
PRODUCT_COPY_FILES += \
    device/sony/ps4/permissions/ps4_core_hardware.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/ps4_core_hardware.xml \
    frameworks/native/data/etc/android.hardware.ethernet.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.ethernet.xml \
    frameworks/native/data/etc/android.hardware.usb.host.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.usb.host.xml \
    frameworks/native/data/etc/android.hardware.gamepad.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.gamepad.xml \
    frameworks/native/data/etc/android.hardware.wifi.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.wifi.xml \
    frameworks/native/data/etc/android.hardware.bluetooth.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.bluetooth.xml \
    frameworks/native/data/etc/android.hardware.bluetooth_le.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.bluetooth_le.xml \
    frameworks/native/data/etc/android.hardware.location.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.location.xml \
    frameworks/native/data/etc/android.hardware.opengles.aep.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.opengles.aep.xml \
    frameworks/native/data/etc/android.hardware.vulkan.version-1_3.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.version-1_3.xml \
    frameworks/native/data/etc/android.hardware.vulkan.level-1.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.level-1.xml \
    frameworks/native/data/etc/android.hardware.vulkan.compute-0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.compute-0.xml \
    device/sony/ps4/init.ps4-fan.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.ps4-fan.rc \
    device/sony/ps4/init.ps4-ddr3.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.ps4-ddr3.rc \
    device/sony/ps4/init.ps4-bluetooth.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.ps4-bluetooth.rc \
    device/sony/ps4/init.ps4-performance.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.ps4-performance.rc \
    device/sony/ps4/wifi/init.ps4-wifi.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.ps4-wifi.rc \
    device/sony/ps4/wifi/wpa_supplicant.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant.conf \
    device/sony/ps4/wifi/wpa_supplicant_overlay.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant_overlay.conf

# Android init starts Marvell modules asynchronously on boot. MediaTek stays built in.
# Android 17's WifiNative uses the existing wifi.interface with wificond and
# supplicant when no vendor HAL is supported. Scan and association still
# require hardware validation. See docs/WIFI-BRINGUP.md.
PRODUCT_PACKAGES += \
    android.hardware.bluetooth-service.default \
    libwpa_client \
    toolbox_vendor \
    wpa_supplicant \
    hostapd \
    wificond

# Enable standard desktop Bluetooth profiles (HID host for DualShock 4 / mice /
# keyboards, A2DP source + AVRCP for audio, GATT/BLE, OPP, PAN, BAS).
# init.ps4-bluetooth.rc turns HFP AG on for the Fat, whose Marvell chip carries
# call audio over SDIO. It is off by default because the Slim's MT7668 SDIO combo
# controller routes SCO to unwired PCM/I2S pins and does not carry HCI SCO
# packets over SDIO; leaving HFP AG enabled causes VoIP calls without a USB mic
# to hijack BT headphones onto a silent SCO link and drop A2DP stereo output.
PRODUCT_PRODUCT_PROPERTIES += \
    bluetooth.device.class_of_device=108,1,4 \
    bluetooth.hfp.software_datapath.enabled=true \
    bluetooth.profile.a2dp.source.enabled=true \
    bluetooth.profile.avrcp.target.enabled=true \
    bluetooth.profile.bas.client.enabled=true \
    bluetooth.profile.gatt.enabled=true \
    bluetooth.profile.hfp.ag.enabled=false \
    bluetooth.profile.hid.device.enabled=true \
    bluetooth.profile.hid.host.enabled=true \
    bluetooth.profile.opp.enabled=true \
    bluetooth.profile.pan.nap.enabled=true \
    bluetooth.profile.pan.panu.enabled=true \
    bluetooth.sco.disable_enhanced_connection=true \
    bluetooth.sco.managed_by_audio=true \
    ro.bluetooth.a2dp_offload.supported=false

PRODUCT_VENDOR_PROPERTIES += \
    wifi.interface=wlan0

# system_server cannot start without a health HAL: BatteryService.onStart
# rethrows the NoSuchElementException HealthServiceWrapper.create() raises when
# neither the AIDL nor the HIDL service exists, which kills system_server and
# with it zygote. Report AC power without a battery on this desktop.
PRODUCT_PACKAGES += \
    android.hardware.health-service.ps4

# HintManagerService's constructor reads mSupportInfo.headroom without a null check, and
# mSupportInfo is only assigned when an IPower service exists, so system_server dies in
# startOtherServices without one. The reference implementation reports every optional
# capability, headroom included, as unsupported.
PRODUCT_PACKAGES += \
    android.hardware.power-service.example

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
# OpenBook's Linux Terminal uses Android Virtualization Framework; the app stays disabled until enabled by the user.
$(call inherit-product, packages/modules/Virtualization/apex/product_packages.mk)

PRODUCT_PACKAGES += com.android.hardware.audio
$(call inherit-product, frameworks/av/services/audiopolicy/audio_policy_config_vendor_1.mk)
$(call inherit-product, hardware/interfaces/audio/aidl/default/audio_effects.mk)
PRODUCT_COPY_FILES += \
    device/sony/ps4/audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_configuration.xml \
    device/sony/ps4/ps4_bluetooth_audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/ps4_bluetooth_audio_policy_configuration.xml

PRODUCT_VENDOR_PROPERTIES += \
    ro.hardware.egl=mesa \
    ro.hardware.vulkan=radeon \
    ro.opengles.version=196610 \
    ro.hardware.audio.tinyalsa.period_size_multiplier=2 \
    media.c2.hal.selection?=aidl

# SurfaceFlinger triple-buffered pipelining & 60 Hz phase offsets for AMD
# Jaguar + GCN2 (paired with Composer3 presentPipelined). Disables dynamic
# refresh-rate content detection on fixed-60 Hz HDMI.
PRODUCT_VENDOR_PROPERTIES += \
    ro.surface_flinger.max_frame_buffer_acquired_buffers=3 \
    ro.surface_flinger.vsync_event_phase_offset_ns=2000000 \
    ro.surface_flinger.vsync_sf_event_phase_offset_ns=6000000 \
    ro.surface_flinger.present_time_offset_from_vsync_ns=0 \
    ro.surface_flinger.use_content_detection_for_refresh_rate=false

# PSI-driven lmkd tuning for 4.84 GiB RAM + 2.42 GiB LZ4 zram (replaces legacy
# watermark kill storms; kills the heaviest low-priority task first and lets
# zram absorb cold anonymous pages up to 90% utilization).
PRODUCT_SYSTEM_PROPERTIES += \
    ro.lmk.use_psi=true \
    ro.lmk.use_minfree_levels=false \
    ro.lmk.psi_partial_stall_ms=100 \
    ro.lmk.psi_complete_stall_ms=150 \
    ro.lmk.thrashing_limit=50 \
    ro.lmk.thrashing_limit_decay=25 \
    ro.lmk.swap_free_low_percentage=10 \
    ro.lmk.kill_heaviest_task=true \
    ro.lmk.kill_timeout_ms=100 \
    ro.lmk.swap_util_max=90

# Without dalvik.vm.heap* the runtime defaults to a 16 MB growth limit, which system_server
# exhausted (OutOfMemoryError in AppOpsManager) 11 minutes after boot. This is the standard
# profile for a 4 GB device (required across all build variants, including user).
$(call inherit-product, frameworks/native/build/phone-xhdpi-4096-dalvik-heap.mk)

# The PS4 ACK has no /dev/ashmem. Select libcutils memfd before Zygote starts.
PRODUCT_SYSTEM_PROPERTIES += sys.use_memfd=true
# No legacy OMX service; enable Codec2 AIDL GraphicBufferSource for screenrecord & MediaRecorder.
PRODUCT_SYSTEM_PROPERTIES += debug.stagefright.c2inputsurface=-1
# AC-only console. Use Android’s power-loss writeback policy.
PRODUCT_SYSTEM_PROPERTIES += ro.config.batteryless=true
# apexd would map each installed module out of the userdata partition with
# device-mapper. /data is mounted straight from that partition, so the kernel
# refuses ("device busy") and no module update installs. Without this it copies
# modules to /data/apex. It also rules out the single-pass start that the
# mapping would allow.
PRODUCT_SYSTEM_PROPERTIES += apexd.config.use_fiemap=false
# apexd unpacks compressed modules into /data on the first start. On a USB SSD
# that took 3.5 minutes with only the boot splash on the screen. Unpacked modules
# add 247 MB to the system partition.
PRODUCT_COMPRESSED_APEX := false

# Eng and userdebug bring-up images use unauthenticated TCP ADB by default so a
# tester never has to hold or share a private host key. User builds require
# host authentication; an unauthenticated override is rejected below.
PS4_ADB_AUTH_REQUIRED ?= $(if $(filter eng userdebug,$(TARGET_BUILD_VARIANT)),false,true)
ifneq ($(filter false 0 no,$(strip $(PS4_ADB_AUTH_REQUIRED))),)
ifeq ($(filter eng userdebug,$(TARGET_BUILD_VARIANT)),)
$(error PS4_ADB_AUTH_REQUIRED=false is only supported on eng/userdebug builds)
endif
PRODUCT_SYSTEM_PROPERTIES += ro.adb.secure=0
else ifneq ($(TARGET_BUILD_VARIANT),user)
# build/soong/scripts/gen_build_prop.py adds the same line to user builds.
PRODUCT_SYSTEM_PROPERTIES += ro.adb.secure=1
endif

# adbd takes the USB transport whenever the FunctionFS endpoint exists, and init.usb.rc
# creates it before adbd starts. This console has no USB gadget, so name the TCP port
# explicitly; adbd then listens on it whichever transport it selects. Authentication
# still applies through ro.adb.secure. With PS4_ADB_AUTH_REQUIRED=false,
# Android 17's debuggable adbd keeps this listener but skips host-key auth.
PRODUCT_SYSTEM_PROPERTIES += service.adb.tcp.port=5555
ifneq ($(TARGET_BUILD_VARIANT),user)
PRODUCT_SYSTEM_PROPERTIES += persist.adb.tcp.port=5555

# Boot log collector: starts itself before /data is mounted and adbd before the
# framework, and keeps one folder of logs per boot (bootlog/).
PRODUCT_PACKAGES_DEBUG += ps4-bootlog
endif

# With ro.adb.secure=1 and no UI to approve a host, adb works only for a key
# already authorised. Install the one named by PS4_ADB_KEYS into the image so
# it survives a userdata wipe, which the fstab permits. It is read from the
# environment so that no key or path is recorded in this tree.
ifneq ($(PS4_ADB_KEYS),)
ifeq ($(TARGET_BUILD_VARIANT),user)
$(error PS4_ADB_KEYS is for private eng and userdebug builds: a user build carries no ADB key)
endif
ifeq ($(wildcard $(PS4_ADB_KEYS)),)
$(error PS4_ADB_KEYS names a file that does not exist: $(PS4_ADB_KEYS))
endif

PRODUCT_ADB_KEYS := $(PS4_ADB_KEYS)
PRODUCT_COPY_FILES += $(PS4_ADB_KEYS):$(TARGET_COPY_OUT_RECOVERY)/root/system/product/etc/security/adb_keys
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
PRODUCT_BUILD_RECOVERY_IMAGE := true

# Recovery modules (base_vendor.mk, which normally lists them, is not
# inherited; see above). fastbootd and the fastboot HAL serve
# adb reboot fastboot. The PS4 has no USB device mode, so recovery runs adbd
# and fastbootd over TCP (init.recovery.ps4.rc); ps4-abl hands recovery the
# console's IPv4 address on the kernel command line.
PRODUCT_PACKAGES += \
    adbd.recovery \
    cgroups.recovery.json \
    init_second_stage.recovery \
    ld.config.recovery.txt \
    linker.recovery \
    otacerts.recovery \
    recovery \
    servicemanager.recovery \
    shell_and_utilities_recovery \
    watchdogd.recovery \
    fastbootd \
    android.hardware.fastboot-service.example_recovery
PRODUCT_COPY_FILES += \
    device/sony/ps4/init.recovery.ps4.rc:$(TARGET_COPY_OUT_RECOVERY)/root/init.recovery.android-desktop.rc

# The PS4 gives Android no TEE, so both services run in software in every
# variant: keys and the screen lock need them, but nothing in hardware backs them.
PRODUCT_PACKAGES += \
    android.hardware.security.keymint-service.nonsecure \
    com.android.hardware.gatekeeper.nonsecure

# First stage reads the ramdisk fstab. Second stage parses /system/etc/init
# after switching root, when the ramdisk is no longer visible.
PRODUCT_COPY_FILES += \
    device/sony/ps4/init.android-desktop.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.android-desktop.rc \
    device/sony/ps4/fstab.android-desktop:$(TARGET_COPY_OUT_RAMDISK)/first_stage_ramdisk/system/etc/fstab.android-desktop \
    device/sony/ps4/fstab.android-desktop:$(TARGET_COPY_OUT_SYSTEM)/etc/fstab.android-desktop \
    device/sony/ps4/init.ps4-data-resize.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.ps4-data-resize.rc \
    device/sony/ps4/init.ps4-browser-flags.rc:$(TARGET_COPY_OUT_SYSTEM)/etc/init/init.ps4-browser-flags.rc \
    device/sony/ps4/media_codecs.xml:$(TARGET_COPY_OUT_VENDOR)/etc/media_codecs.xml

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
# Headless boot reserves one slot before creating the foreground owner.
PRODUCT_SYSTEM_PROPERTIES += fw.max_users=2
# Ruby DesktopWelcomeActivity inflates Material widgets with this donor theme.
PRODUCT_PRODUCT_PROPERTIES += setupwizard.theme=glif_expressive
PRODUCT_PACKAGES += \
    NexusLauncherRelease \
    Ps4LocalSearch \
    Ps4RubyLauncherOverlay \
    SetupWizardPrebuilt_cl3b \
    SetupWizardDesktopPrebuilt_cl3b \
    Login \
    ps4-procfs-reader \
    privapp-permissions-ps4-ruby-product.xml \
    privapp-permissions-ps4-ruby-system_ext.xml \
    vendor.google.libraries.desktop.serviceability.xml
PRODUCT_COPY_FILES += \
    device/sony/ps4/ruby/inputs/system/framework/vendor.google.libraries.desktop.serviceability.jar:$(TARGET_COPY_OUT_SYSTEM)/framework/vendor.google.libraries.desktop.serviceability.jar
PRODUCT_PACKAGE_OVERLAYS += device/sony/ps4/ruby/overlay

# tools/stage_ruby_services.py installs the signed bundle as a unit.
ifneq ($(wildcard vendor/sony/ps4/ruby-services/Android.bp),)
ifneq ($(shell cd vendor/sony/ps4/ruby-services && sha256sum -c 17068098.sha256 embedded.sha256 >/dev/null && echo verified),verified)
$(error Missing or altered Ruby 17068098 Google services)
endif
$(call inherit-product, vendor/sony/ps4/ruby-services/services.mk)
endif
endif

# tools/stage_ruby_apps.py installs Ruby's preinstalled apps, features and
# their permission files.
ifneq ($(wildcard vendor/sony/ps4/ruby-apps/Android.bp),)
ifneq ($(shell cmp -s device/sony/ps4/ruby/apps/17068098-apps.sha256 vendor/sony/ps4/ruby-apps/17068098-apps.sha256 && cd vendor/sony/ps4/ruby-apps && sha256sum -c 17068098-apps.sha256 >/dev/null && echo verified),verified)
$(error Missing, stale, or altered Ruby 17068098 apps; re-run tools/stage_ruby_apps.py)
endif
$(call inherit-product, vendor/sony/ps4/ruby-apps/apps.mk)
endif
