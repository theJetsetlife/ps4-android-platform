#!/usr/bin/env bash
# Integrated build. The caller must choose a private output directory and key.
set -eo pipefail
if [[ $# != 3 ]]; then
    echo "usage: $0 STAGED_AOSP KERNEL_IMAGE NEW_PACKAGE_DIR" >&2
    exit 2
fi
export PS4_PLATFORM=$(realpath "$(dirname "$0")/../..")
top=$(realpath -e "$1")
export PS4_KERNEL_IMAGE=$(realpath -e "$2")
package=$(realpath -m "$3")
: "${ANDROID_NDK_HOME:?expected Android NDK r30}" "${PS4_R8_API37:?expected pinned R8 checkout}"
: "${PS4_KERNEL_SHA256:?supply the reviewed kernel digest}" "${MESON:?path to Meson}"
test ! -e "$package"
test -d "$top/.repo"
test ! -L "$top/out-ps4"
export OUT_DIR=out-ps4
cd "$top"
if [[ -e device/sony/ps4/adbkey.pub ]]; then
    export PS4_ADB_KEYS=device/sony/ps4/adbkey.pub
else
    unset PS4_ADB_KEYS
fi
source build/envsetup.sh
lunch ps4_android-cp2a-eng
test "$(realpath -m "${ANDROID_PRODUCT_OUT:?}")" = "$(realpath -m "$top/$OUT_DIR/target/product/ps4")"
"$PS4_PLATFORM/tools/build_product.sh"
python3 -B "$PS4_PLATFORM/reproduce/product35/verify_desktop.py" "$top/$OUT_DIR"
python3 -B "$PS4_PLATFORM/tools/package_ps4.py" "$top" "$top/$OUT_DIR" "$PS4_KERNEL_SHA256" "$package"
