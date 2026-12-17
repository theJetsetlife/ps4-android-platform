LOCAL_PATH := $(call my-dir)

# build.sh stages the Mesa Android libraries under OUT_DIR and records their
# SHA-256 in OUT_DIR/ps4-mesa/configuration.json after a complete run. Check
# them with `provenance.py --verify` before packaging; see patches/README.md.

include $(CLEAR_VARS)
LOCAL_MODULE := libgallium_dri
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MODULE_SUFFIX := .so
LOCAL_MULTILIB := 64
LOCAL_VENDOR_MODULE := true
LOCAL_PREBUILT_MODULE_FILE := $(OUT_DIR)/ps4-mesa/prebuilts/libgallium_dri.so
LOCAL_SHARED_LIBRARIES := libc++ libcutils liblog libsync libui libdrm libdrm_amdgpu libz
LOCAL_STRIP_MODULE := false
include $(BUILD_PREBUILT)

include $(CLEAR_VARS)
LOCAL_MODULE := libEGL_mesa
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MODULE_SUFFIX := .so
LOCAL_MULTILIB := 64
LOCAL_VENDOR_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := egl
LOCAL_PREBUILT_MODULE_FILE := $(OUT_DIR)/ps4-mesa/prebuilts/libEGL_mesa.so
LOCAL_SHARED_LIBRARIES := libgallium_dri libcutils libhardware liblog libnativewindow libsync libui libdrm
LOCAL_STRIP_MODULE := false
include $(BUILD_PREBUILT)

include $(CLEAR_VARS)
LOCAL_MODULE := libGLESv1_CM_mesa
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MODULE_SUFFIX := .so
LOCAL_MULTILIB := 64
LOCAL_VENDOR_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := egl
LOCAL_PREBUILT_MODULE_FILE := $(OUT_DIR)/ps4-mesa/prebuilts/libGLESv1_CM_mesa.so
LOCAL_SHARED_LIBRARIES := libgallium_dri
LOCAL_STRIP_MODULE := false
include $(BUILD_PREBUILT)

include $(CLEAR_VARS)
LOCAL_MODULE := libGLESv2_mesa
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MODULE_SUFFIX := .so
LOCAL_MULTILIB := 64
LOCAL_VENDOR_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := egl
LOCAL_PREBUILT_MODULE_FILE := $(OUT_DIR)/ps4-mesa/prebuilts/libGLESv2_mesa.so
LOCAL_SHARED_LIBRARIES := libgallium_dri
LOCAL_STRIP_MODULE := false
include $(BUILD_PREBUILT)

include $(CLEAR_VARS)
LOCAL_MODULE := vulkan.radeon
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MODULE_SUFFIX := .so
LOCAL_MULTILIB := 64
LOCAL_VENDOR_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_PREBUILT_MODULE_FILE := $(OUT_DIR)/ps4-mesa/prebuilts/vulkan.radeon.so
LOCAL_SHARED_LIBRARIES := libc++ libcutils libhardware liblog libnativewindow libsync libui libdrm_amdgpu libdrm libz
LOCAL_STRIP_MODULE := false
include $(BUILD_PREBUILT)
