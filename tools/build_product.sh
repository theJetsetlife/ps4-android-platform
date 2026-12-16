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
: "${PS4_KERNEL_IMAGE:?Set PS4_KERNEL_IMAGE to the qualified ACK 6.18.21 bzImage}"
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
# Android 17's extractor does not handle this zstd-compressed x86 bzImage.
# Read the Linux banner from Kbuild's sibling vmlinux in the same output tree.
kernel_release=$(python3 -c '
from pathlib import Path
import re, sys
image = Path(sys.argv[1])
if len(image.parents) < 4:
    raise SystemExit("unexpected Kbuild bzImage path")
vmlinux = image.parents[3] / "vmlinux"
if not vmlinux.is_file():
    raise SystemExit(f"missing Kbuild vmlinux for {image}")
match = re.search(rb"Linux version ([0-9]+\.[0-9]+\.[0-9]+[^\x00 ]*)", vmlinux.read_bytes())
if not match:
    raise SystemExit(f"no Linux version banner in {vmlinux}")
print(match.group(1).decode())
' "$PS4_KERNEL_IMAGE")
[[ $kernel_release == 6.18.21* ]] || {
    echo "Expected an ACK 6.18.21 kernel, found $kernel_release" >&2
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

install -D -m 0644 "$PS4_KERNEL_IMAGE" "$ANDROID_PRODUCT_OUT/kernel"
printf '%s  %s\n' "$PS4_KERNEL_SHA256" "$ANDROID_PRODUCT_OUT/kernel" | sha256sum -c -
printf 'Linked kernel release: %s\n' "$kernel_release"

# The Android libraries consumed by Meson and the independent product modules
# can share one Soong invocation. Mesa prebuilts must exist before droid.
hardware/ps4/graphics/mesa/build.sh \
    libps4_fences libps4_scanout libps4_composer_target \
    android.hardware.graphics.composer3-service.ps4 \
    android.hardware.graphics.allocator-service.minigbm mapper.minigbm libvulkan \
    NexusLauncherRelease Login SetupWizardPrebuilt_cl3b SetupWizardDesktopPrebuilt_cl3b
space
build/soong/soong_ui.bash --make-mode droid

# Verify original Ruby bytes even when partitions are nested in system.
for hashes in "$ruby/17068098.sha256" "$ruby/17068098-libraries.sha256"; do
    while read -r digest relative; do
        installed=$ANDROID_PRODUCT_OUT/$relative
        if [[ ! -f $installed ]]; then installed=$ANDROID_PRODUCT_OUT/system/$relative; fi
        printf '%s  %s\n' "$digest" "$installed" | sha256sum -c -
    done < "$hashes"
done
[[ -s $ANDROID_PRODUCT_OUT/system.img ]] || {
    echo "No system.img. Check the evaluated product image targets." >&2
    exit 1
}
for image in boot.img init_boot.img system.img; do
    [[ -s $ANDROID_PRODUCT_OUT/$image ]] || {
        echo "Missing product verification image: $ANDROID_PRODUCT_OUT/$image" >&2
        exit 1
    }
done
cmp "$PS4_KERNEL_IMAGE" "$ANDROID_PRODUCT_OUT/kernel"
sha256sum "$ANDROID_PRODUCT_OUT/boot.img" "$ANDROID_PRODUCT_OUT/init_boot.img" \
    "$ANDROID_PRODUCT_OUT/system.img"
echo "Inspect image contents, freshness and AVB separately before product acceptance."
