#!/usr/bin/env bash
# Build a release in an existing, patched Android tree and verify it.
# PS4_CHANNEL: stable and beta are user builds, dev is a private userdebug build
# with the team's ADB keys (PS4_ADB_KEYS). Each needs its own PS4_AVB_KEY.
# One Android tree serves all three; give user and userdebug their own OUT_DIR.
# Publishes and flashes nothing. PART="module ..." builds only those modules.
set -uo pipefail
if [[ $# != 2 ]]; then
    echo "usage: $0 AOSP_ROOT BUILD_NUMBER" >&2
    exit 2
fi
plat=$(realpath "$(dirname "$0")/../..")
top=$(realpath -e "$1") || exit 2
export BUILD_NUMBER=$2
case ${PS4_CHANNEL:-} in
    stable|beta) variant=user; unset PS4_ADB_KEYS ;;
    dev) variant=userdebug; : "${PS4_ADB_KEYS:?public ADB keys of the team, one per line}" ;;
    *) echo "set PS4_CHANNEL to stable, beta or dev" >&2; exit 2 ;;
esac
: "${PS4_AVB_KEY:?path to the private AVB key of the $PS4_CHANNEL channel}"
lunch=ps4_android-cp2a-$variant
export PS4_AVB_KEY
: "${OUT_DIR:?set a dedicated output folder, relative to the Android tree}"
: "${ANDROID_NDK_HOME:?path to NDK r30}" "${MESON:?path to Meson 1.12.1}"
: "${PS4_R8_API37:?path to the pinned R8 checkout, see BUILDING.md}"
export OUT_DIR PS4_R8_APPLIED=1 PS4_ADB_AUTH_REQUIRED=true
unset PS4_KERNEL_LOG_ON_TV
# PS4_KERNEL_DIR: another kernel (bzImage, modules, wifi-kernel.json), in the Android tree.
kernel_dir=${PS4_KERNEL_DIR:-$plat/device/sony/ps4/kernel/prebuilt-7.3}
unset PS4_KERNEL_MODULES
if [ -n "${PS4_KERNEL_DIR:-}" ]; then
    kernel_dir=$(realpath -e "$PS4_KERNEL_DIR") || exit 2
    [[ $kernel_dir == "$top"/* ]] || { echo "PS4_KERNEL_DIR must be inside $top" >&2; exit 2; }
    export PS4_KERNEL_MODULES=${kernel_dir#"$top"/}
fi
export PS4_KERNEL_IMAGE=${PS4_KERNEL_IMAGE:-$kernel_dir/bzImage}
PS4_KERNEL_SHA256=$(sha256sum "$PS4_KERNEL_IMAGE" | cut -d' ' -f1)
export PS4_KERNEL_SHA256
# Android takes files only from its own folder. The private key stays where it is,
# the folder gets a link. The ADB keys are public.
PS4_AVB_KEY=$(realpath -e "$PS4_AVB_KEY") || exit 2
mkdir -p "$top/device/sony/ps4-private" &&
    ln -sfn "$PS4_AVB_KEY" "$top/device/sony/ps4-private/avb_$PS4_CHANNEL.pem" || exit 2
PS4_AVB_KEY=device/sony/ps4-private/avb_$PS4_CHANNEL.pem
if [ -n "${PS4_ADB_KEYS:-}" ]; then
    install -D -m 0644 "$PS4_ADB_KEYS" "$top/device/sony/ps4-private/adb_keys" || exit 2
    export PS4_ADB_KEYS=device/sony/ps4-private/adb_keys
fi
log=${LOG:-$PWD/android-build-$BUILD_NUMBER.log}

say() { printf '%s %s\n' "$(date '+%I:%M:%S %p')" "$*" | tee -a "$log"; }
stop() { say "STOP: $*"; tail -20 "$log" | cut -c1-240; exit 9; }
# Everything in the repository's folder must be in the tree. The tree may hold more, such as inputs.
same_inputs() {
    local out rc
    out=$(diff -rq --exclude=__pycache__ "$1" "$2"); rc=$?
    [ $rc -le 1 ] || return 1
    ! grep -vF "Only in $2" <<< "$out" | grep .
}
run() {
    bash -c 'set -eo pipefail; cd "$1"; plat=$2; lunch=$3; shift 3; goals=("$@"); set --
        source build/envsetup.sh; lunch "$lunch"
        exec "$plat/tools/with_android17_r8.sh" "$PS4_R8_API37" \
            build/soong/soong_ui.bash --make-mode "${goals[@]}"' _ "$top" "$plat" "$lunch" "$@" >> "$log" 2>&1
}
errors() { tr '\r' '\n' < "$log" | grep -a -A12 -E '^FAILED: |error:' | tail -50 | cut -c1-260; }

: > "$log"
cd "$top" || exit 9
! pgrep -x 'soong_ui|siso|ninja|soong_build' >/dev/null || stop "another build is running"
[ "$(df -B1 --output=avail "$OUT_DIR" | tail -1)" -gt $((40 * 1024**3)) ] || stop "less than 40 GiB free"
{
    cmp "$PS4_KERNEL_IMAGE" "$kernel_dir/bzImage" &&   # the makefile installs this one
    python3 -B "$plat/tools/kernel/check_wifi_modules.py" "$PS4_KERNEL_IMAGE" "$kernel_dir" &&
    (cd device/sony/ps4/ruby/inputs && sha256sum -c ../17068098.sha256 ../17068098-libraries.sha256) &&
    cmp device/sony/ps4/ruby/apps/17068098-apps.sha256 vendor/sony/ps4/ruby-apps/17068098-apps.sha256 &&
    (cd vendor/sony/ps4/ruby-apps && sha256sum -c 17068098-apps.sha256 >/dev/null) &&
    same_inputs "$plat/device/sony/ps4" device/sony/ps4 &&
    same_inputs "$plat/hardware/ps4" hardware/ps4 &&
    python3 -B "$plat/reproduce/product38/check_android.py" "$top" --compare &&
    python3 -B "$plat/tools/check_jni_registration.py" "$top" &&
    python3 -B hardware/ps4/graphics/mesa/provenance.py --verify "$OUT_DIR/ps4-mesa"
} >> "$log" 2>&1 || stop "a check before the build failed"

if [ -n "${PART:-}" ]; then
    # shellcheck disable=SC2086
    run -j"$(nproc)" $PART; rc=$?
    say "part build exit=$rc: $PART"
    [ $rc -eq 0 ] || errors
    exit $rc
fi
product=$OUT_DIR/target/product/ps4
# A new BUILD_NUMBER alone does not regenerate these files.
rm -f "$product/system/build.prop" "$product/vendor/build.prop" "$product/system/vendor/build.prop" \
      "$product/system/product/etc/build.prop" "$product/system/system_ext/etc/build.prop" \
      "$product/misc_info.txt"
cmp -s "$PS4_KERNEL_IMAGE" "$product/kernel" || install -D -m 0644 "$PS4_KERNEL_IMAGE" "$product/kernel" ||
    stop "could not put the kernel in the output"
say "checks passed; building $BUILD_NUMBER"
run -j"$(nproc)" droid vendorimage systemimage bootimage initbootimage recoveryimage vbmetaimage \
    superimage userdataimage target-files-package otatools; rc=$?
say "build exit=$rc"
[ $rc -eq 0 ] || { errors; exit 11; }
cmp "$PS4_KERNEL_IMAGE" "$product/kernel" || stop "the kernel in the product differs"
# The signing tool takes the names for the boot images from this file.
! grep -F '.fingerprint:' "$product/misc_info.txt" | grep -vF "/$BUILD_NUMBER:" | grep . ||
    stop "misc_info.txt names another build"
grep -qF "/$BUILD_NUMBER:" "$product/misc_info.txt" || stop "misc_info.txt has no build name"
export PS4_KERNEL_DIR=$kernel_dir
bash -c 'set -eo pipefail; plat=$1; lunch=$2; set --; source build/envsetup.sh; lunch "$lunch" >/dev/null
    python3 -B "$plat/tools/verify_product.py" "$ANDROID_BUILD_TOP" "$OUT_DIR" "$PS4_KERNEL_SHA256"' \
    _ "$plat" "$lunch" >> "$log" 2>&1 || stop "verify_product.py failed"
python3 -B "$plat/tools/release/check_avb_keys.py" --channel "$PS4_CHANNEL" "$product/vbmeta.img" >> "$log" 2>&1 ||
    stop "vbmeta is not signed by the $PS4_CHANNEL key"
say "BUILD AND VERIFICATION COMPLETE: $BUILD_NUMBER"
