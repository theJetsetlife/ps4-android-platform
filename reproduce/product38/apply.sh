#!/usr/bin/env bash
# Apply Product 38 patches on top of a Product 36 staged AOSP checkout
# (before board staging). Supersedes Product 37's ruby-37-launch.patch.
set -euo pipefail

repo=$(realpath "$(dirname "$0")/../..")
top=$(realpath "${1:?pass AOSP root}")
android=$repo/patches/android17

(cd "$repo" && sha256sum -c "$repo/reproduce/product38/patches.sha256")

apply_patch() {
    local rel=$1
    local patch=$2
    local dir="$top/$rel"
    if [[ ! -d "$dir" ]]; then
        echo "Missing AOSP project: $dir" >&2
        exit 1
    fi
    git -C "$dir" apply --index --check "$patch"
    git -C "$dir" apply --index "$patch"
    echo "Applied $(basename "$patch") -> $rel"
}

apply_patch art                                   "$android/art-libnativebridge-cpu-abi.patch"
apply_patch frameworks/base                       "$android/frameworks-base-native-services-host-abi.patch"
apply_patch frameworks/base                       "$android/ruby-login-known-signer.patch"
apply_patch frameworks/base                       "$android/ruby-desktop-drag-and-idesktopmode.patch"
apply_patch frameworks/base                       "$android/ruby-desktop-clipdata-and-user-switcher.patch"
apply_patch frameworks/base                       "$android/systemui-lockscreen-snap-to-gone.patch"
apply_patch frameworks/libs/native_bridge_support "$android/native-bridge-libbinder-ndk-arm64.patch"
apply_patch frameworks/libs/native_bridge_support "$android/native-bridge-libbinder-ndk-arm32.patch"
apply_patch frameworks/libs/native_bridge_support "$android/berberis-vulkan-nullable-holder.patch"
apply_patch external/mesa3d                       "$android/mesa3d-ps4-liverpool-gcn2-fixes.patch"
apply_patch external/mesa3d                       "$android/mesa3d-ps4-radv-vram-heap.patch"
apply_patch external/mesa3d                       "$android/mesa3d-radeonsi-utrace-fini-null.patch"
apply_patch external/mesa3d                       "$android/mesa3d-radv-astc-bc3.patch"
apply_patch packages/modules/Virtualization       "$android/ps4-terminal-default-enabled.patch"
apply_patch packages/modules/Virtualization       "$android/virtualization-vm-stop.patch"
apply_patch hardware/interfaces                   "$android/audio-aidl-hdmi-external-port.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-mt7668-sniff-subrating.patch"
apply_patch packages/modules/Wifi                 "$android/wifi-nl80211-feature-bits.patch"
apply_patch system/sepolicy                     "$android/sepolicy-kexec-loader.patch"
apply_patch system/core                         "$android/init-reboot-rescue-target.patch"

echo "Verified Product 38 Android patch stack"
