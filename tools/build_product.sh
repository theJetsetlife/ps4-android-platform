#!/usr/bin/env bash
# Run after lunch. Both phases share AOSP's evaluated product and output tree.
set -euo pipefail
: "${ANDROID_BUILD_TOP:?Source build/envsetup.sh and run lunch ps4_android-cp2a-eng}"
: "${ANDROID_PRODUCT_OUT:?Run lunch ps4_android-cp2a-eng}"
[[ ${TARGET_PRODUCT:-}-${TARGET_RELEASE:-}-${TARGET_BUILD_VARIANT:-} == ps4_android-cp2a-eng ]] || {
    echo "Expected lunch ps4_android-cp2a-eng" >&2
    exit 1
}
cd "$ANDROID_BUILD_TOP"
ruby=device/sony/ps4/ruby
[[ ! -f vendor/boot28/mesa/Android.bp ]] || {
    echo "Isolate the legacy BOOT28 Mesa prebuilts from this product view." >&2
    exit 1
}
(cd "$ruby/inputs" && sha256sum -c ../17068098.sha256)
out=${OUT_DIR:-out}
[[ $(realpath -m "$ANDROID_PRODUCT_OUT") == "$(realpath -m "$out")/target/product/ps4" ]] || {
    echo "OUT_DIR and ANDROID_PRODUCT_OUT disagree. Run lunch again." >&2
    exit 1
}
space() {
    df -h "$ANDROID_BUILD_TOP" "$out" "${TMPDIR:-/tmp}"
}
space
trap space EXIT

# The Android libraries consumed by Meson and the independent product modules
# can share one Soong invocation. Mesa prebuilts must exist before droid.
hardware/ps4/graphics/mesa/build.sh \
    libps4_fences libps4_scanout libps4_composer_target \
    android.hardware.graphics.composer3-service.ps4 \
    android.hardware.graphics.allocator-service.minigbm mapper.minigbm libvulkan \
    NexusLauncherRelease Login SetupWizardPrebuilt_cl3b SetupWizardDesktopPrebuilt_cl3b
space
build/soong/soong_ui.bash --make-mode droid

# Verify signed bytes even on products that nest product/system_ext in system.
while read -r digest relative; do
    apk=$ANDROID_PRODUCT_OUT/$relative
    if [[ ! -f $apk ]]; then apk=$ANDROID_PRODUCT_OUT/system/$relative; fi
    printf '%s  %s\n' "$digest" "$apk" | sha256sum -c -
done < "$ruby/17068098.sha256"
[[ -s $ANDROID_PRODUCT_OUT/system.img ]] || {
    echo "No system.img. Check the evaluated product image targets." >&2
    exit 1
}
sha256sum "$ANDROID_PRODUCT_OUT/system.img"
echo "Inspect image contents, freshness and AVB separately before product acceptance."
