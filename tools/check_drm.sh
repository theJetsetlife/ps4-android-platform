#!/usr/bin/env bash
# Lightweight repeatable runtime DRM capability diagnostic for PS4 Android 17.
# Distinguishes legacy drmserver from modern AIDL MediaDrm (ClearKey vs Widevine).
set -u

ADB="${ADB:-adb}"

echo "=== PS4 Android 17 DRM Diagnostic ==="
if ! "$ADB" get-state >/dev/null 2>&1; then
    echo "ERROR: No adb device connected (set ADB='adb -s <host:port>' if needed)."
    exit 1
fi

echo "--- 1. Build & Device Properties ---"
"$ADB" shell "getprop ro.build.fingerprint; getprop ro.product.cpu.abilist; getprop sys.use_memfd; getprop media.c2.hal.selection; getenforce"

echo "--- 2. AIDL DRM Services (IDrmFactory / ICryptoFactory) ---"
"$ADB" shell "service list | grep -iE 'android\.hardware\.drm|IDrmFactory|ICryptoFactory|media\.drm|drm\.drmManager'" || echo "(none)"

echo "--- 3. Running DRM & Media Codec Processes ---"
"$ADB" shell "ps -A -Z | grep -iE 'drm|mediaswcodec|mediaextractor'" || echo "(none)"

echo "--- 4. Vendor DRM HAL Binaries, Init RC, & VINTF ---"
"$ADB" shell "ls -laZ /vendor/bin/hw/*drm* /vendor/etc/init/*drm* /vendor/etc/vintf/manifest/*drm* 2>/dev/null" || echo "(no vendor drm files)"
"$ADB" shell "grep -rnE 'android\.hardware\.drm|widevine' /vendor/etc/vintf/ /apex/*/etc/vintf/ 2>/dev/null" || echo "(no VINTF drm entries)"

echo "--- 5. MediaDrm Storage & Legacy drmserver Check ---"
"$ADB" shell "ls -ldZ /data/mediadrm /data/vendor/mediadrm /system/bin/drmserver 2>/dev/null" || true

echo "--- 6. Widevine Presence Check (Reported Separately from ClearKey) ---"
"$ADB" shell "find /vendor /system /apex -iname '*widevine*' 2>/dev/null" || echo "(no widevine files)"

echo "--- 7. SELinux AVC Denials for DRM / Media ---"
"$ADB" shell "dmesg 2>/dev/null | grep -iE 'avc:.*(hal_drm|clearkey|widevine|mediadrm)' | tail -n 20" || true

echo "--- 8. MediaDrm / Codec2 Dumpsys ---"
"$ADB" shell "dumpsys media.metrics 2>/dev/null | grep -iE 'drm|clearkey|widevine' | head -n 20" || true
"$ADB" shell "dumpsys media.player 2>/dev/null | grep -iE 'c2\.android\.(vp9|avc|hevc|av1)' | head -n 20" || true
