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
    git -C "$dir" apply --index --whitespace=nowarn --check "$patch"
    git -C "$dir" apply --index --whitespace=nowarn "$patch"
    echo "Applied $(basename "$patch") -> $rel"
}

# The ARM64 translator: Digitalis (github.com/DigitalisX64, Apache-2.0) with OpenBook's
# Android 17 port and our changes for processors without FMA3 and AVX2.
translator=$(mktemp)
trap 'rm -f "$translator"' EXIT
xz -dc "$repo/reproduce/product38/arm64-translator.patch.xz" > "$translator"
apply_patch frameworks/libs/binary_translation    "$translator"

# hardware/ps4/graphics/mesa/provenance.py applies the external/mesa3d patches during the
# graphics build. It needs an untouched Mesa checkout, so do not apply them here.
apply_patch art                                   "$android/art-libnativebridge-cpu-abi.patch"
apply_patch frameworks/base                       "$android/frameworks-base-native-services-host-abi.patch"
apply_patch frameworks/base                       "$android/ruby-login-known-signer.patch"
apply_patch frameworks/base                       "$android/ruby-desktop-drag-and-idesktopmode.patch"
apply_patch frameworks/base                       "$android/ruby-desktop-clipdata-and-user-switcher.patch"
apply_patch frameworks/base                       "$android/systemui-lockscreen-snap-to-gone.patch"
apply_patch frameworks/base                       "$android/ruby-taskbar-recent-tasks.patch"
apply_patch frameworks/base                       "$android/ps4-desktop-keyboard-shortcuts.patch"
apply_patch frameworks/base                       "$android/ps4-desktop-fullscreen-hides-controls.patch"
apply_patch frameworks/base                       "$android/audio-managed-sco-keeps-output-on.patch"
apply_patch frameworks/base                       "$android/audio-usb-mic-keeps-headset-on-a2dp.patch"
apply_patch packages/apps/Launcher3               "$android/launcher3-recent-tasks-listener-flags.patch"
apply_patch frameworks/av                         "$android/audiopolicy-voip-a2dp-independent-mic.patch"
apply_patch frameworks/av                         "$android/audiopolicy-usb-mic-replaces-headset-mic.patch"
apply_patch frameworks/av                         "$android/audio-record-silence-while-input-fails.patch"
apply_patch frameworks/av                         "$android/aaudio-input-survives-microphone-change.patch"
apply_patch frameworks/libs/native_bridge_support "$android/native-bridge-libbinder-ndk-arm64.patch"
apply_patch frameworks/libs/native_bridge_support "$android/native-bridge-libbinder-ndk-arm32.patch"
apply_patch frameworks/libs/native_bridge_support "$android/berberis-vulkan-nullable-holder.patch"
apply_patch frameworks/libs/binary_translation    "$android/berberis-pcache-thread-exit.patch"
apply_patch packages/apps/Camera2                 "$android/camera2-unavailable-camera-id.patch"
apply_patch packages/modules/Virtualization       "$android/ps4-terminal-default-enabled.patch"
apply_patch packages/modules/Virtualization       "$android/virtualization-vm-stop.patch"
apply_patch hardware/interfaces                   "$android/audio-aidl-hdmi-external-port.patch"
apply_patch hardware/interfaces                   "$android/audio-hdmi-paced-by-hardware.patch"
apply_patch hardware/interfaces                   "$android/audio-silent-default-input.patch"
apply_patch hardware/interfaces                   "$android/audio-usb-capture-survives-overrun.patch"
apply_patch hardware/interfaces                   "$android/audio-aidl-bt-amsco-hfp-fix.patch"
apply_patch hardware/interfaces                   "$android/bluetooth-prefer-usb-adapter.patch"
apply_patch hardware/interfaces                   "$android/camera-always-present.patch"
apply_patch hardware/interfaces                   "$android/audio-bluetooth-no-lock-while-waiting.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-mt7668-sniff-subrating.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-mt7668-le-set-privacy-mode.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-sco-conceal-damaged-packets.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-hfp-basic-rate-packets.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-msbc-two-frames-per-packet.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-hfp-close-keeps-other-stream.patch"
apply_patch packages/modules/Bluetooth            "$android/bluetooth-msbc-widened-bytes.patch"
apply_patch packages/modules/Bluetooth "$android/bluetooth-hfp-no-wideband-on-marvell.patch"
apply_patch external/webrtc "$android/webrtc-avx2-only-where-checked.patch"
apply_patch build/soong                           "$android/soong-jaguar-feature-list.patch"
apply_patch art "$android/art-jaguar-instruction-set.patch"
apply_patch packages/modules/Wifi                 "$android/wifi-nl80211-feature-bits.patch"
apply_patch system/sepolicy                     "$android/sepolicy-kexec-loader.patch"
apply_patch system/core                         "$android/init-reboot-rescue-target.patch"
apply_patch frameworks/base                           "$android/openbook-systemui-shake-needs-strokes.patch"
apply_patch frameworks/base                           "$android/openbook-themed-typedarray-assets.patch"
apply_patch frameworks/native                         "$android/openbook-eventhub-touchpad-key-repeat.patch"
apply_patch frameworks/native                         "$android/openbook-gestures-keep-msc-timestamp.patch"
apply_patch packages/apps/WallpaperPicker2            "$android/openbook-wallpaper-preview-fullscreen.patch"
apply_patch packages/modules/Bluetooth                "$android/bluetooth-hogp-every-hid-service.patch"
apply_patch packages/modules/Bluetooth                "$android/bluetooth-ignore-unsolicited-response.patch"
apply_patch packages/modules/Bluetooth                "$android/bluetooth-restart-quietly-when-hal-goes.patch"
apply_patch packages/modules/Bluetooth                "$android/bluetooth-csr8510-clones.patch"
apply_patch packages/modules/Bluetooth                "$android/bluetooth-ignore-mismatched-response.patch"
apply_patch frameworks/base                           "$android/audio-retry-bluetooth-after-restart.patch"
apply_patch frameworks/base                           "$android/systemui-reboot-to-orbis-power-menu.patch"
apply_patch system/core                               "$android/init-eng-clean-shutdown.patch"
apply_patch system/core                               "$android/init-ps4-ddr3-swapoff.patch"
apply_patch bootable/recovery                         "$android/recovery-restart-after-wipe.patch"
apply_patch bootable/recovery                         "$android/recovery-menu-always-visible.patch"
apply_patch bootable/recovery                         "$android/recovery-rescue-esc-key.patch"
apply_patch packages/modules/adb                  "$android/adb-recovery-keeps-authentication.patch"
apply_patch system/core                           "$android/fastbootd-through-adb-only.patch"

echo "Verified Product 38 Android patch stack"
