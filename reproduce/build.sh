#!/usr/bin/env bash
# Build in an exclusively new workspace. No deployment or access to block devices.
set -eo pipefail
umask 077
if [[ $# != 4 || ! $1 =~ ^(36|37|38)$ ]]; then
    echo "usage: $0 36|37|38 NEW_WORKSPACE RUBY_TREE FIRMWARE_ROOT" >&2
    exit 2
fi
version=$1
export PS4_PLATFORM=$(realpath "$(dirname "$0")/..")
kit=$PS4_PLATFORM/reproduce/product35
work=$(realpath -m "$2")
ruby=$(realpath -e "$3")
fw=$(realpath -e "$4")
: "${ANDROID_NDK_HOME:?supply the absolute path to NDK r30}"
grep -Eq '^Pkg.Revision *= *30\.0\.16248370[[:space:]]*$' "$ANDROID_NDK_HOME/source.properties"
[[ "$ANDROID_NDK_HOME" == /* && "$work" != *[[:space:]]* ]]
for tool in repo git bwrap python3 dump.erofs ninja xz; do command -v "$tool" >/dev/null; done
if [[ -n $(git -C "$PS4_PLATFORM" status --porcelain) ]]; then
    echo "Use a clean platform checkout to record the exact revision." >&2
    exit 1
fi
python3 -B "$PS4_PLATFORM/reproduce/check.py"
if [[ "$version" == 38 ]]; then
    (cd "$fw" && sha256sum -c "$PS4_PLATFORM/reproduce/product38/firmware.sha256")
else
    (cd "$fw" && sha256sum -c "$kit/firmware.sha256")
fi
mkdir -- "$work"
git -C "$PS4_PLATFORM" rev-parse HEAD > "$work/platform.commit"
echo "$version" > "$work/product"
top=$work/android
mkdir "$top"
key=()
if [[ -n ${PS4_REPLAY_ADB_PUBLIC_KEY:-} ]]; then
    key=(--adb-public-key "$(realpath -e "$PS4_REPLAY_ADB_PUBLIC_KEY")")
fi
"$kit/manifest.sh" "$work/manifest"
cd "$top"
repo init -u "file://$work/manifest" -b boot28-pinned --no-clone-bundle
repo sync -j4 --no-clone-bundle
python3 -B "$kit/apply.py" "$top" --apply
"$PS4_PLATFORM/reproduce/product36/apply.sh" "$top"
if [[ "$version" == 37 ]]; then
    "$PS4_PLATFORM/reproduce/product37/apply.sh" "$top"
elif [[ "$version" == 38 ]]; then
    "$PS4_PLATFORM/reproduce/product38/apply.sh" "$top"
fi
python3 -B "$kit/stage.py" "$top" "$ruby" "${key[@]}"
if [[ "$version" == 38 ]]; then
    # Recreate the translator and every patched project from the pins and compare the trees.
    python3 -B "$PS4_PLATFORM/reproduce/product38/check_android.py" "$top"
    # The product leaves the preinstalled Ruby apps out without an error if they are not staged.
    mkdir "$work/ruby-view"
    for part in product system_ext vendor; do
        ln -s "$ruby/${part}_a" "$work/ruby-view/$part"
    done
    python3 -B "$PS4_PLATFORM/tools/stage_ruby_apps.py" "$work/ruby-view" \
        "$top/prebuilts/sdk/tools/linux/bin/aapt2" "$top/vendor/sony/ps4/ruby-apps"
fi
if [[ "$version" == 38 ]]; then
    git init "$work/mainline"
    git -C "$work/mainline" fetch --depth=1 https://android.googlesource.com/kernel/common f560422e05b78b2bd66b55ff70e3a4de104e0c65
    "$PS4_PLATFORM/reproduce/product38/kernel.sh" "$work/mainline" "$fw" "$top" "$work/kernel"
    cp "$work/kernel/staged/bzImage" "$work/kernel/staged/mwifiex.ko" \
       "$work/kernel/staged/mwifiex_sdio.ko" "$work/kernel/staged/wifi-kernel.json" \
       "$top/device/sony/ps4/kernel/prebuilt-7.3/"
    kernel="$top/device/sony/ps4/kernel/prebuilt-7.3/bzImage"
    export PS4_KERNEL_DIR="$top/device/sony/ps4/kernel/prebuilt-7.3"
else
    git init "$work/ack"
    git -C "$work/ack" fetch --depth=1 https://android.googlesource.com/kernel/common 3938c8d97142d5cf31543aa96f864a2cf832dda0
    "$kit/kernel.sh" "$work/ack" "$fw" "$top" "$work/kernel"
    python3 -B "$kit/verify_kernel.py" "$work/kernel/out"
    kernel="$work/kernel/out/arch/x86/boot/bzImage"
fi
PS4_KERNEL_SHA256=$(sha256sum "$kernel" | cut -d' ' -f1)
export PS4_KERNEL_SHA256
export PS4_R8_API37="$work/r8"
git init "$PS4_R8_API37"
git -C "$PS4_R8_API37" fetch --depth=1 https://android.googlesource.com/platform/prebuilts/r8 7966fc3f199dd167c1a7acc9ea5fa62241e58b7a
git -C "$PS4_R8_API37" checkout --detach FETCH_HEAD
python3 -m venv "$work/venv"
source "$work/venv/bin/activate"
python3 -m pip install meson==1.12.1 Mako==1.4.3 MarkupSafe==3.0.4 packaging==26.4 ply==3.11 PyYAML==6.0.4
export MESON="$work/venv/bin/meson"
"$kit/build.sh" "$top" "$kernel" "$work/package"
if [[ "$version" == 38 ]]; then
    python3 -B "$PS4_PLATFORM/tools/verify_product.py" "$top" "$top/out-ps4" "$PS4_KERNEL_SHA256"
else
    python3 -B "$PS4_PLATFORM/reproduce/product36/verify.py" "$top/out-ps4"
fi
product="$top/out-ps4/target/product/ps4"
ui=system/system_ext/priv-app/SystemUI/SystemUI.apk
dump.erofs --cat --path="/$ui" "$product/system.img" | cmp - "$product/$ui"
sha256sum "$product/$ui" > "$work/SystemUI.sha256"
echo "Verified Product $version in $work/package"
