PRODUCT_MAKEFILES := $(LOCAL_DIR)/ps4_android.mk

# Stable and beta ship user. Dev is userdebug with the team's ADB keys.
COMMON_LUNCH_CHOICES := \
    ps4_android-cp2a-user \
    ps4_android-cp2a-userdebug \
    ps4_android-cp2a-eng
