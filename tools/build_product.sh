#!/usr/bin/env bash
# Run after lunch. Both phases share AOSP's evaluated product and output tree.
set -euo pipefail
tools_dir=$(dirname "$(realpath "$0")")
: "${ANDROID_BUILD_TOP:?Source build/envsetup.sh and run lunch ps4_android-cp2a-VARIANT}"
: "${ANDROID_PRODUCT_OUT:?Run lunch ps4_android-cp2a-VARIANT}"
[[ ${TARGET_PRODUCT:-}-${TARGET_RELEASE:-}-${TARGET_BUILD_VARIANT:-} =~ ^ps4_android-cp2a-(user|userdebug|eng)$ ]] || {
    echo "Expected lunch ps4_android-cp2a-user, -userdebug or -eng" >&2
    exit 1
}
cd "$ANDROID_BUILD_TOP"

# The tree's pinned prebuilts/r8 stops at API 36 and warns on every d8/r8
# action for this API 37 product, so it clamps the level it compiles against.
# PS4_R8_API37 points at AOSP prebuilts/r8 7966fc3f..., which supports 37. The
# wrapper verifies both revisions and the compiler hashes, then mounts the
# compiler read-only for this build only. PS4_R8_APPLIED stops the re-exec
# from recursing.
if [[ -n ${PS4_R8_API37:-} && -z ${PS4_R8_APPLIED:-} ]]; then
    export PS4_R8_APPLIED=1
    exec "$tools_dir/with_android17_r8.sh" "$PS4_R8_API37" "$0" "$@"
fi
if [[ -z ${PS4_R8_API37:-} ]]; then
    echo "PS4_R8_API37 is unset: building with the API 36 d8/r8 compiler." >&2
    echo "Every dex action will warn about API level 37. See BUILDING.md." >&2
fi

ruby=device/sony/ps4/ruby
: "${PS4_KERNEL_IMAGE:?Set PS4_KERNEL_IMAGE to the Product 38 Linux 7.3.0 bzImage}"
: "${PS4_KERNEL_SHA256:?Set PS4_KERNEL_SHA256 to the expected bzImage SHA-256}"
[[ -s $PS4_KERNEL_IMAGE ]] || {
    echo "PS4_KERNEL_IMAGE is missing or empty: $PS4_KERNEL_IMAGE" >&2
    exit 1
}
[[ $PS4_KERNEL_SHA256 =~ ^[0-9a-f]{64}$ ]] || {
    echo "PS4_KERNEL_SHA256 must be a lowercase SHA-256 digest" >&2
    exit 1
}
actual_kernel_sha256=$(sha256sum "$PS4_KERNEL_IMAGE" | cut -d ' ' -f 1)
[[ $actual_kernel_sha256 == "$PS4_KERNEL_SHA256" ]] || {
    echo "PS4_KERNEL_IMAGE hash mismatch" >&2
    exit 1
}
# PS4_KERNEL_DIR: folder with the modules and wifi-kernel.json of a kernel built from source.
python3 -B "$tools_dir/kernel/check_wifi_modules.py" "$PS4_KERNEL_IMAGE" \
    "${PS4_KERNEL_DIR:-$tools_dir/../device/sony/ps4/kernel/prebuilt-7.3}"
# Android 17's extractor does not handle this zstd-compressed x86 bzImage.
# Read the release from the hashed bzImage itself: the x86 boot protocol's
# setup header stores an uncompressed kernel_version string, pointed to by the
# 16-bit field at 0x20E relative to 0x200 (Documentation/arch/x86/boot.rst).
kernel_release=$(python3 -I -c '
import re, struct, sys
image = open(sys.argv[1], "rb").read()
if len(image) < 0x210 or image[0x1FE:0x200] != b"\x55\xaa" or image[0x202:0x206] != b"HdrS":
    raise SystemExit("PS4_KERNEL_IMAGE is not an x86 bzImage")
if struct.unpack_from("<H", image, 0x206)[0] < 0x200:
    raise SystemExit("bzImage boot protocol is too old to carry kernel_version")
pointer = struct.unpack_from("<H", image, 0x20E)[0]
if not pointer:
    raise SystemExit("bzImage has no kernel_version string")
start = pointer + 0x200
end = image.find(b"\0", start, start + 512)
if end < 0:
    raise SystemExit("unterminated bzImage kernel_version string")
match = re.fullmatch(rb"([0-9]+\.[0-9]+\.[0-9]+[^\x00 ]*) .*", image[start:end], re.DOTALL)
if not match:
    raise SystemExit("unexpected bzImage kernel_version string")
print(match.group(1).decode())
' "$PS4_KERNEL_IMAGE")
[[ $kernel_release == 7.3.0* ]] || {
    echo "Product 38 requires a Linux 7.3.0 kernel, found $kernel_release" >&2
    exit 1
}
# Android 17's kernel list ends at 6.18. Its compatibility check (libvintf) lets a
# newer kernel through only by this part of its name, and runs at the end of droid.
[[ $kernel_release == *-mainline-* ]] || {
    echo "The kernel name must contain -mainline- (CONFIG_LOCALVERSION), found $kernel_release" >&2
    exit 1
}
[[ ! -f vendor/boot28/mesa/Android.bp ]] || {
    echo "Isolate the legacy BOOT28 Mesa prebuilts from this product view." >&2
    exit 1
}
(cd "$ruby/inputs" && sha256sum -c ../17068098.sha256 ../17068098-libraries.sha256)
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

if ! cmp -s "$PS4_KERNEL_IMAGE" "$ANDROID_PRODUCT_OUT/kernel"; then
    install -D -m 0644 "$PS4_KERNEL_IMAGE" "$ANDROID_PRODUCT_OUT/kernel"
fi
printf '%s  %s\n' "$PS4_KERNEL_SHA256" "$ANDROID_PRODUCT_OUT/kernel" | sha256sum -c -
printf 'Linked kernel release: %s\n' "$kernel_release"

# A JNI table that registers a method the Java class does not declare compiles
# cleanly on both sides and then aborts the first process that loads the
# library. In zygote that is a boot loop, so check the source before building.
python3 -B "$tools_dir/check_jni_registration.py" "$ANDROID_BUILD_TOP"

# The Android libraries consumed by Meson and the independent product modules
# can share one Soong invocation. Mesa prebuilts must exist before droid.
hardware/ps4/graphics/mesa/build.sh \
    libps4_fences libps4_scanout libps4_composer_target \
    android.hardware.graphics.composer3-service.ps4 \
    android.hardware.graphics.allocator-service.minigbm mapper.minigbm libvulkan \
    NexusLauncherRelease Login SetupWizardPrebuilt_cl3b SetupWizardDesktopPrebuilt_cl3b
python3 -B hardware/ps4/graphics/mesa/provenance.py --verify "$out/ps4-mesa"
space
build/soong/soong_ui.bash --make-mode droid

cmp "$PS4_KERNEL_IMAGE" "$ANDROID_PRODUCT_OUT/kernel"
# Use the same variant defaults and PS4_ADB_AUTH_REQUIRED override as package_ps4.py.
python3 -B "$tools_dir/verify_product.py" "$ANDROID_BUILD_TOP" "$out" "$PS4_KERNEL_SHA256"
