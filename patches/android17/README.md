# Android 17 integration patches

## Product 38 unified patch stack

Apply the [Product 38 kit](../../reproduce/product38/README.md) on top of
Product 36 (superseding `ruby-37-launch.patch`) via `./reproduce/product38/apply.sh`:

- [art-libnativebridge-cpu-abi.patch](art-libnativebridge-cpu-abi.patch) (`art`):
  expose `arm64-v8a` ABI through `libnativebridge` for Digitalis translation.
- [frameworks-base-native-services-host-abi.patch](frameworks-base-native-services-host-abi.patch) (`frameworks/base`):
  route translated native services on the x86-64 host ABI.
- [native-bridge-libbinder-ndk-arm64.patch](native-bridge-libbinder-ndk-arm64.patch) (`frameworks/libs/native_bridge_support`):
  fix ARM64-to-x86-64 `libbinder_ndk` custom trampolines.
- [native-bridge-libbinder-ndk-arm32.patch](native-bridge-libbinder-ndk-arm32.patch) (`frameworks/libs/native_bridge_support`):
  add missing ARM32-to-x86 `AIBinder_Class_set paranoid` / `libbinder_ndk` custom trampolines.
- [mesa3d-ps4-liverpool-gcn2-fixes.patch](mesa3d-ps4-liverpool-gcn2-fixes.patch) (`external/mesa3d`):
  Liverpool 128 KiB/TCC L2 cache, 14-bit SDMA 2.0 limits, and 2-SE VGT workarounds.
- [mesa3d-ps4-radv-vram-heap.patch](mesa3d-ps4-radv-vram-heap.patch) (`external/mesa3d`):
  disable APU fake VRAM heap inflation on Liverpool/Gladius so RADV reports exact 3,072 MiB VRAM.
- [mesa3d-radeonsi-utrace-fini-null.patch](mesa3d-radeonsi-utrace-fini-null.patch) (`external/mesa3d`):
  guard `si_utrace_fini`/`u_trace_fini` against NULL dereference on GPU `-ENOMEM`.
- [mesa3d-radv-astc-bc3.patch](mesa3d-radv-astc-bc3.patch) (`external/mesa3d`):
  transcode `4x4`, `8x8`, and `12x12` ASTC textures to hardware-sampled BC3 (`8 bpp`)
  inside RADV's compute ASTC decode pass, cutting decoded ASTC VRAM footprint by 4x on
  PS4 GCN2 (preventing 358–375 MiB per-atlas RGBA8 blowups in ASTC-heavy mobile games).
- [ruby-login-known-signer.patch](ruby-login-known-signer.patch) (`frameworks/base`):
  authorize Ruby Login `INTERACT_ACROSS_USERS_FULL` via `knownSigner`.
- [ruby-desktop-drag-and-idesktopmode.patch](ruby-desktop-drag-and-idesktopmode.patch) (`frameworks/base`):
  add `DragEvent.getInputSource()` / `DragEvent.getMetaState()` for app-drawer drag-and-drop
  and full Ruby `IDesktopMode` transaction remapping (`13..20`, checking `IBinder.FLAG_ONEWAY`).
- [ruby-desktop-clipdata-and-user-switcher.patch](ruby-desktop-clipdata-and-user-switcher.patch) (`frameworks/base`):
  add `ClipData`/`ClipDescription.containsContentUri()` and `UserProperties.getShowInUserSwitcher()`
  (`UserTypeFactory`) required by Ruby Desktop Launcher and SystemUI user switcher.
- [ps4-desktop-keyboard-shortcuts.patch](ps4-desktop-keyboard-shortcuts.patch) (`frameworks/base`):
  wire standard PC/desktop hotkeys in `InputGestureManager` (`Alt+F4` close window,
  `Ctrl+Shift+Esc` and `Meta+Shift+Esc` Task Manager, `Meta+Left/Right/Up/Down` window
  snap/maximize/minimize, `Meta+Ctrl+T` Linux Terminal) and bind `bookmarks.xml`
  `Meta+E/C/P/F` directly to Gmail, Google Calendar, Google Contacts, and Google Files.
- [ps4-terminal-default-enabled.patch](ps4-terminal-default-enabled.patch) (`packages/modules/Virtualization`):
  set `android:enabled="true"` in `VmTerminalApp` so Linux Terminal appears in the
  app drawer out of the box.
- [audio-aidl-hdmi-external-port.patch](audio-aidl-hdmi-external-port.patch) (`hardware/interfaces`):
  allow `OUT_DEVICE` + `CONNECTION_HDMI` external dynamic port connection in `ModulePrimary`
  and route empty-address HDMI ports to ALSA `{card=0, device=3}` in `StreamPrimary`.
  Output streams that resolve to the default device also stay on `{0, 3}`: the PS4
  codec has no device 0, and opening it during a brief HDMI disconnect (display
  off/on) left the stream in `ERROR`, silencing audio until the HAL restarted.
- [audiopolicy-voip-a2dp-independent-mic.patch](audiopolicy-voip-a2dp-independent-mic.patch) (`frameworks/av`):
  keep `AUDIO_DEVICE_OUT_BLUETOOTH_A2DP` available during `AUDIO_MODE_IN_COMMUNICATION`
  when Bluetooth SCO is inactive and no SCO microphone is selected (including when a
  USB webcam/desktop mic is active or unplugged), so desktop VoIP apps like Discord
  keep voice output on stereo Bluetooth headphones instead of falling back to TV HDMI.
- [audio-aidl-bt-amsco-hfp-fix.patch](audio-aidl-bt-amsco-hfp-fix.patch) (`hardware/interfaces`):
  leave `Bluetooth::mScoConfig.isEnabled` unset (`std::nullopt`) until an explicit
  `BT_SCO=on/off` arrives so `HeadsetStateMachine` parameter updates under
  `bluetooth.sco.managed_by_audio=true` (AMSCO) do not suspend and disable
  `HFP_SOFTWARE_ENCODING_DATAPATH` speaker output, treat `DevicePortProxy::standby()`
  on already-`STANDBY`/`STARTED`/`STARTING` streams as a no-op, and lower
  `DevicePortProxy` `kMaxWaitingTimeMs` from 4500 ms to 1500 ms with a clean
  `STANDBY` fallback on `STARTING` timeout so stalled SCO starts cannot trigger
  `audioserver`'s 5 s `TimeCheck` watchdog crash.
- [bluetooth-mt7668-sniff-subrating.patch](bluetooth-mt7668-sniff-subrating.patch) (`packages/modules/Bluetooth`):
  synthesize `CommandComplete` when MediaTek MT7668 (`btmtksdio`) responds to
  `HCI_Sniff_Subrating (0x0811)` with `CommandStatus`, preventing GD HCI fatal aborts.
- [bluetooth-mt7668-le-set-privacy-mode.patch](bluetooth-mt7668-le-set-privacy-mode.patch)
  (`packages/modules/Bluetooth`): only send `LE_Set_Privacy_Mode (0x204e)` when the
  controller sets its supported-commands bit. The MT7668 advertises LL Privacy in its
  LE feature page but leaves octet 39 bit 2 clear, so the command returned
  `UNKNOWN_HCI_COMMAND` as a `CommandStatus` and `handle_command_response` aborted
  `com.android.bluetooth` immediately after every successful LE bond, discarding the
  bond. The resolving list stays in use. On a running build that predates this patch,
  `setprop bluetooth.core.gap.le.privacy.enabled false` followed by a Bluetooth restart
  leaves `privacy_mode` at `BTM_PRIVACY_NONE`, so the resolving list is never loaded and
  the command is never sent. That is a non-persistent diagnostic workaround, not the fix:
  it also drops host address privacy.
- [wifi-nl80211-feature-bits.patch](wifi-nl80211-feature-bits.patch) (`packages/modules/Wifi`):
  `Nl80211Utils.createWiphyFeatures()` used the bit positions 29 and 30 as masks, so
  almost every driver looked able to scan with a random MAC address. The kernel refused
  each scan on the original PS4's Marvell card and Android listed no networks.
- [systemui-lockscreen-snap-to-gone.patch](systemui-lockscreen-snap-to-gone.patch) (`frameworks/base`):
  when the lock screen scene snaps to Gone at boot, no transition reports the end of the
  going-away animation, so WindowManager keeps the app behind it hidden. SystemUI now ends
  an animation that nothing uses. On the original PS4 the animation ended after
  0.28 s and 0.35 s on two patched starts. An unpatched start between them took 113 s. Its unit tests have not been run.
- [init-reboot-rescue-target.patch](init-reboot-rescue-target.patch) (`system/core`):
  handle `sys.powerctl=reboot,rescue` (`adb reboot rescue`) in `init/reboot.cpp` by
  writing `boot-rescue` into the BCB (`misc`) and transitioning through recovery via
  the PS4 `kexec` shutdown hook (`ps4-abl-kexec`), instead of passing an unhandled
  reboot reason to the kernel.

## `ps4.r5.5` patches

[apply.sh](../../reproduce/product38/apply.sh) applies them in the right order. Unless the
[handoff](../../docs/HANDOFF.md) says otherwise, they are written but not yet tested in a full build on a console.

### Desktop and framework

| Patch | Project | What it does |
| --- | --- | --- |
| [ps4-desktop-fullscreen-hides-controls](ps4-desktop-fullscreen-hides-controls.patch) | `frameworks/base` | Hide the window controls of a fullscreen app with the status bar; the pointer at the top edge brings both back. |
| [init-eng-clean-shutdown](init-eng-clean-shutdown.patch) | `system/core` | Give `eng` builds the normal 6 s to shut down instead of 0, so `/data` can be unmounted. |
| [init-ps4-ddr3-swapoff](init-ps4-ddr3-swapoff.patch) | `system/core` | Switch the PS4 Pro's DDR3 swap off before a shutdown, as Android does for zram. |
| [sepolicy-kexec-loader](sepolicy-kexec-loader.patch) | `system/sepolicy` | Allow one domain, `ps4_abl`, to load a kernel for kexec. |
| [camera2-unavailable-camera-id](camera2-unavailable-camera-id.patch) | `packages/apps/Camera2` | Do not crash the Camera app when the camera it asks for is gone. |
| [openbook-themed-typedarray-assets](openbook-themed-typedarray-assets.patch) | `frameworks/base` | Read a themed string from the theme's own assets. Fixes launcher and SystemUI crashes during a theme change. |
| [openbook-systemui-shake-needs-strokes](openbook-systemui-shake-needs-strokes.patch) | `frameworks/base` | Count a pointer shake only for real strokes, not for touchpad jitter. |
| [openbook-wallpaper-preview-fullscreen](openbook-wallpaper-preview-fullscreen.patch) | `packages/apps/WallpaperPicker2` | Do not crash the wallpaper preview when it is granted fullscreen. |
| [openbook-eventhub-touchpad-key-repeat](openbook-eventhub-touchpad-key-repeat.patch) | `frameworks/native` | Turn the kernel's key repeat off for touchpads too. |
| [openbook-gestures-keep-msc-timestamp](openbook-gestures-keep-msc-timestamp.patch) | `frameworks/native` | Keep the last hardware timestamp for touch frames without one. |

### Sound

| Patch | Project | What it does |
| --- | --- | --- |
| [audio-hdmi-paced-by-hardware](audio-hdmi-paced-by-hardware.patch) | `hardware/interfaces` | Let the sound hardware set the pace of HDMI audio, with a shorter buffer. |
| [audio-silent-default-input](audio-silent-default-input.patch) | `hardware/interfaces` | Give apps silence instead of loud noise while no microphone is connected. |
| [audio-usb-capture-survives-overrun](audio-usb-capture-survives-overrun.patch) | `hardware/interfaces` | Use a longer USB capture buffer and try again after an overrun. |
| [audio-bluetooth-no-lock-while-waiting](audio-bluetooth-no-lock-while-waiting.patch) | `hardware/interfaces` | Do not hold the stream's lock while waiting for the headset, which made `audioserver` abort. |
| [audio-record-silence-while-input-fails](audio-record-silence-while-input-fails.patch) | `frameworks/av` | Send a recording app silence at the normal rate while its microphone fails, and restart the input. |
| [aaudio-input-survives-microphone-change](aaudio-input-survives-microphone-change.patch) | `frameworks/av` | Let AAudio recordings go on when the microphone changes. Stock Android ends them. |
| [audiopolicy-usb-mic-replaces-headset-mic](audiopolicy-usb-mic-replaces-headset-mic.patch) | `frameworks/av` | Prefer a USB microphone to the one of a Bluetooth headset in calls. |
| [audio-usb-mic-keeps-headset-on-a2dp](audio-usb-mic-keeps-headset-on-a2dp.patch) | `frameworks/base` | Keep the headset in stereo while a USB microphone is used in a call. |
| [audio-managed-sco-keeps-output-on](audio-managed-sco-keeps-output-on.patch) | `frameworks/base` | Do not send `BT_SCO=off` when the audio framework manages SCO. It muted headset calls. |
| [audio-retry-bluetooth-after-restart](audio-retry-bluetooth-after-restart.patch) | `frameworks/base` | Try a Bluetooth headset again for 10 s after a sound server restart. |
| [webrtc-avx2-only-where-checked](webrtc-avx2-only-where-checked.patch) | `external/webrtc` | Use AVX2 and FMA only in code that is called after a processor check. The PS4 has neither. |

### Bluetooth

| Patch | Project | What it does |
| --- | --- | --- |
| [bluetooth-prefer-usb-adapter](bluetooth-prefer-usb-adapter.patch) | `hardware/interfaces` | Use a USB Bluetooth adapter when one is plugged in. |
| [bluetooth-sco-conceal-damaged-packets](bluetooth-sco-conceal-damaged-packets.patch) | `packages/modules/Bluetooth` | Repair damaged call packets, and turn long losses into silence instead of static. |
| [bluetooth-hfp-basic-rate-packets](bluetooth-hfp-basic-rate-packets.patch) | `packages/modules/Bluetooth` | Option for sturdier call packets (`bluetooth.hfp.basic_rate_packets.enabled`, off). |
| [bluetooth-msbc-two-frames-per-packet](bluetooth-msbc-two-frames-per-packet.patch) | `packages/modules/Bluetooth` | Accept mSBC packets with two frames, as the 88W8897 sends them. |
| [bluetooth-msbc-widened-bytes](bluetooth-msbc-widened-bytes.patch) | `packages/modules/Bluetooth` | Remove and add the zero bytes with which the 88W8897 widens transparent call data. |
| [bluetooth-hfp-no-wideband-on-marvell](bluetooth-hfp-no-wideband-on-marvell.patch) | `packages/modules/Bluetooth` | Keep Marvell chips on CVSD, because they lose a quarter of the mSBC data. |
| [bluetooth-hfp-close-keeps-other-stream](bluetooth-hfp-close-keeps-other-stream.patch) | `packages/modules/Bluetooth` | Keep the call link open while the other direction still uses it. |
| [bluetooth-hogp-every-hid-service](bluetooth-hogp-every-hid-service.patch) | `packages/modules/Bluetooth` | Serve every HID service of a device, for example keyboard and touchpad in one. |
| [bluetooth-csr8510-clones](bluetooth-csr8510-clones.patch) | `packages/modules/Bluetooth` | Skip commands that CSR8510 clones never answer. |
| [bluetooth-ignore-unsolicited-response](bluetooth-ignore-unsolicited-response.patch) | `packages/modules/Bluetooth` | Log and drop a command response when no command is waiting. |
| [bluetooth-ignore-mismatched-response](bluetooth-ignore-mismatched-response.patch) | `packages/modules/Bluetooth` | Log and drop a response to another command than the one in flight. |
| [bluetooth-restart-quietly-when-hal-goes](bluetooth-restart-quietly-when-hal-goes.patch) | `packages/modules/Bluetooth` | Restart Bluetooth without a crash report when its HAL goes away. |

### Camera

| Patch | Project | What it does |
| --- | --- | --- |
| [camera-always-present](camera-always-present.patch) | `hardware/interfaces` | Always list one camera. It shows the first webcam, or a picture that asks for one. |

### Processor, translator and graphics

| Patch | Project | What it does |
| --- | --- | --- |
| [soong-jaguar-feature-list](soong-jaguar-feature-list.patch) | `build/soong` | List the instruction sets of the `jaguar` variant. The Product 35 kit already holds its compiler flags. |
| [art-jaguar-instruction-set](art-jaguar-instruction-set.patch) | `art` | Teach ART the `jaguar` variant: SSSE3, SSE4.1, SSE4.2 and POPCNT. |
| [berberis-pcache-thread-exit](berberis-pcache-thread-exit.patch) | `frameworks/libs/binary_translation` | Keep the translator's buffers until a thread's last key destructor has run. |
| [mesa3d-radv-android-imports](mesa3d-radv-android-imports.patch) | `external/mesa3d` | Recognize YV12 buffers and handle failed gralloc imports in RADV. Applied by the graphics build. |

The ARM64 translator itself is
[arm64-translator.patch.xz](../../reproduce/product38/arm64-translator.patch.xz):
[Digitalis](https://github.com/DigitalisX64) with OpenBook's Android 17 port and our changes for a processor
without FMA3 and AVX2. It changes about 940 files of `frameworks/libs/binary_translation`.

The `openbook-` patches and `mesa3d-radv-android-imports` come from
[OpenBook](https://github.com/Mhsbrian/OpenBook). These five come from
[android_device_pc_x86_64](https://github.com/mateusseiboth/android_device_pc_x86_64) by Mateus Seiboth: `bluetooth-hogp-every-hid-service`, `bluetooth-csr8510-clones`, `bluetooth-ignore-unsolicited-response`, `bluetooth-ignore-mismatched-response`, `bluetooth-restart-quietly-when-hal-goes`. All are Apache-2.0.

[hwui-frameinfo-animation-counter.patch](hwui-frameinfo-animation-counter.patch) belongs to an older build that used
Ruby's own framework classes. The current product does not apply it.

### Not applied yet

- [mesa3d-program-binary-units.patch](mesa3d-program-binary-units.patch) (`external/mesa3d`):
  a program loaded with `glProgramBinary` uses the texture units that the app sets. Passes
  [its test](../../tools/graphics/program_binary_units.c) on the original PS4; no game tried.
- [keymint-key-handover-draft.patch](keymint-key-handover-draft.patch) (`system/keymint`):
  draft for the [key change without a wipe](../../docs/OTA-AND-BOOTLOADER.md#planned-change-the-keys-without-a-wipe).
  Not compiled.

## Product 37 launcher candidate

Apply [the desktop launch change](ruby-37-launch.patch) once after Product 36
through the [replay wrapper](../../reproduce/README.md). See the
[Binder evidence](../../docs/RUBY-DESKTOP.md#app-drawer-on-product-36).

## Product 36 Ruby desktop integration

[ruby-36-desktop.patch](ruby-36-desktop.patch) applies to the staged
Product 35 frameworks/base tree. Use the [checked replay](../../reproduce/product36/README.md).
It maps private framework booleans consumed by the signed launcher,
keeps a passive navigation bar from taking keyboard focus and enters
desktop mode on an eligible PC without requiring an integrated touchpad.

## VM stop callback candidate

[virtualization-vm-stop.patch](virtualization-vm-stop.patch) applies at
`packages/modules/Virtualization` revision
`22f1c9ee92b146e10c8f5e71338618f77ab1631e`. The VM death callback passed
the translated stop reason as a context ID. A normal death could then skip
resource cleanup, and the app received the raw service enum. Pass the CID
first and deliver the translated reason to both handlers. The service's
HOST_SHUTDOWN value 18 maps to STOP_REASON_UNKNOWN in this API.
Preserve the public -1 sentinel passed directly by both Binder death
recipients. The host regression exercised this case too.

All nine Java inputs compiled in isolation with Product 36's classpath and
Error Prone flags. The argument-selection diagnostic cleared. A host harness
using the two source methods rejected a stale CID, cleaned up the current VM
once and delivered the translated reason. This patch is separate from the
Product 36 replay. Test VM shutdown, duplicate notifications and restart in
the next integration before claiming runtime coverage.

## PS4 release ART selection

Apply [ps4-release-art.patch](ps4-release-art.patch) from AOSP
`build/make` at `5ce6f787337d0223710bf7d4a16dbe6d2a35f777`. Check with
`git apply --check` before applying. This patch preserves the eng product.

Android 17 imports each product makefile with cleared local product variables.
Product 32 exported `ArtTargetIncludeDebugBuild=false` to Soong while
`runtime_libart.mk` still selected the debug APEX and libartd. During PS4
import the patch reads the root product value saved by `_import-node`.
It rejects a missing or conflicting value. Other targets keep the original
selection. Recheck this internal import mechanism on AOSP updates.

The image verifier requires the release CAPEX and vendor value
`persist.sys.dalvik.vm.lib.2=libart.so` and rejects the debug APEX.
Check zygote's loaded library on a clean boot as well. A persistent value
from an earlier runtime experiment could otherwise mask an incorrect image.

## Ruby launcher recent-task parcel contract

[`ruby-grouped-taskinfo-extras.patch`](ruby-grouped-taskinfo-extras.patch)
targets the Android 17 `frameworks/base` Shell shared class
`GroupedTaskInfo` and its unit test. Product 29 logcat showed the locked Ruby
launcher crashing in recent-task preloading because its reader expects a
trailing `TaskIdToExtraInfo`, while the Android 17 writer ends after
`mMinimizedTaskIds`. The patch adds this payload and tests metadata retrieval
and parcel consumption, including grouped tasks.

The development checkout includes this patch. Both
`WindowManager-Shell-shared` and the `WMShellUnitTests` APK compiled.
For another checkout, use `git apply --check` from frameworks/base before
applying it. Run `atest WMShellUnitTests:GroupedTaskInfoTest` on Android.
Check Home, the app drawer and recent tasks with the pinned Ruby APK.

## Ruby taskbar window list

[`launcher3-recent-tasks-listener-flags.patch`](launcher3-recent-tasks-listener-flags.patch)
applies to `packages/apps/Launcher3`. AOSP's launcher needs it to compile with
`ruby-taskbar-recent-tasks.patch`.

[`ruby-taskbar-recent-tasks.patch`](ruby-taskbar-recent-tasks.patch) applies to
`frameworks/base`. Ruby's `IRecentTasksListener.onRecentTasksChanged` takes an
int of update flags, and the taskbar reloads its window list only when
`flags & 9` is not zero. Android 17 sends no value, the launcher reads 0, and
the taskbar keeps the list it loaded at sign-in: closed apps stay next to the
divider and clicking them does nothing. The patch adds the argument and reports
every flag. Launcher3 in AOSP implements the same interface and is not part of
this product; a build that includes it needs the same argument there.

## Product 29 batteryless status bar

Apply [the SystemUI patch](systemui-batteryless.patch) from frameworks/base
at `94b4c163b7dfe5ce3607f7bb8456f9573f7de57d` with `git apply --check` first.
StatusBarRoot adds UnifiedBattery separately from the blocked status slots.
The PS4 sets ro.config.batteryless=true. Verify the packed SystemUI APK and
check the welcome screen with the icon blacklist unset.

## Boot 26 shared bitmaps and HDMI

Apply [the HWUI patch](hwui-shared-bitmap-hdmi.patch) from the `frameworks/base`
root after the Ruby bitmap JNI adaptations. Check with `git apply --reverse --check`
first to recognize an already patched tree. The PS4 product sets `sys.use_memfd=true`
because a failed native copy still raises an exception in Java. The display
change preserves the internal panel preference on systems that have one.

The current [graphics overlays](../../hardware/ps4/graphics/mesa/patches/README.md)
include the Mesa and minigbm warning fixes. Do not stack the earlier
candidate patches below on top of them. The isolated UID Gralloc4 change is
applied separately in the Android 17 `frameworks/native` checkout. The
historical tests below describe the candidates, not the current product.

The Android 17 `build/make` checkout at `5ce6f787337d0223710bf7d4a16dbe6d2a35f777`
needs [kernel zstd extraction](kernel-zstd.patch) for ACK 6.18.21. This
uses Android's host zstd target as an explicit build dependency.

The PS4 product also applies [eng AVB hashtree enforcement](eng-avb-hashtree-override.patch)
to `build/make` at the same commit. Android's default `eng` vbmeta sets the
hashtree-disabled flag; the PS4 BoardConfig opts out so the 14 GiB super image
is verified with dm-verity during hardware qualification. The upstream default
is unchanged for products that do not set the board override.

## Device changes for the 18 December boot

The [Baikal fixes](../../docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts)
live under [device/sony/ps4](../../device/sony/ps4). Sync the product,
audio policy, init files and SELinux directory together. They use the
Android 17 AIDL audio APEX and the standard mapper and Gatekeeper service
types. No framework null check, Mesa overlay change or AMDGPU workaround
is needed for these failures. Run the [image and policy checks](../../BUILDING.md#incremental-image-build)
after syncing.

## Audio range checks

[audio-aidl-float-bounds.patch](audio-aidl-float-bounds.patch) applies to
`hardware/interfaces` at `0162af698935100a590b7359581ac8b1b80693e5`.
The NDK backend generates anonymous integer enums for the AIDL bounds.
The patch converts the limits to `constexpr float` before comparing
voice volume, HFP volume, input gain, output volume and the RS2 threshold.
The integer endpoints 0, 1, 80 and 100 are exactly representable as floats.
The comparison operators, AIDL files and error results are unchanged.

From the PS4 checkout, use a clean matching source revision and apply
the patch once before [building the images](../../BUILDING.md#incremental-image-build).

```sh
patchfile="$PWD/patches/android17/audio-aidl-float-bounds.patch"
git -C "$ANDROID_BUILD_TOP/hardware/interfaces" apply --check "$patchfile"
git -C "$ANDROID_BUILD_TOP/hardware/interfaces" apply "$patchfile"
```

If a reverse check succeeds, the patch is already present.
The [warning log](../../docs/BUILD-DEPRECATIONS.md) distinguishes this
change from the Bluetooth IPC and stream compatibility warnings.

## API 37 compiler and Java annotations

Product10 started with the original cp2a Java toolchain. The following
fixes passed isolated tests while the job ran. Do not edit its inputs
during the build. Apply each patch only at its indicated AOSP project
root, after checking the revision and running `git apply --check`.

| Project | Pinned commit | Patch |
| --- | --- | --- |
| external/cronet | `e184145f12ee023d07372bd6db33341b671cee27` | [Cronet](cronet-annotation-classpath.patch) |
| packages/modules/Wifi | `67beff9acf0e91046d2a9a36a68cb06ef263d1f1` | [WifiDialog](wifi-annotation-classpath.patch) |
| packages/modules/AdServices | `4bf3dbecdfbe7a8d7b1f9721aae72565bed1dedd` | [AdServices](adservices-annotation-classpath.patch) |
| packages/modules/NetworkStack | `928a826ae4887ce0e5d3c7209870e238cacbf548` | [NetworkStack](networkstack-annotation-classpath.patch) |
| tools/platform-compat | `19ce1c9d406cec9feaf76618e7d772113883d73f` | [Java 21 processor](unsupportedappusage-java21.patch) |

These five module classpaths need compile-time annotation definitions.
Cronet's generator now adds the dependencies to the two affected targets.
The generator's postprocessor and formatter reproduced the two changed
library lists. NetworkStack needs the relocated VisibleForTesting class
and enum, so its helper uses Jar Jar to retain and rename just those two
classes. The helper is a compile-time dependency. The annotation processor
uses Java 21, matching its Soong target and the adjacent ChangeIdProcessor.
See [diagnostics](../../docs/BUILD-DEPRECATIONS.md) for the test scope.

For the API 37 D8/R8 warning, keep `--min-api 37`. The
[compiler wrapper](../../tools/with_android17_r8.sh) checks both Git
revisions and the SHA-256 pins of the compiler, map and SPDX metadata.
It mounts those files read-only in a private namespace. The cp2a Java
wrappers and platform libraries stay in use. Obtain
[AOSP prebuilts/r8](https://android.googlesource.com/platform/prebuilts/r8/+/7966fc3f199dd167c1a7acc9ea5fa62241e58b7a)
in separate storage with commit `7966fc3f199dd167c1a7acc9ea5fa62241e58b7a`.
Invoke from the AOSP root within the [NVMe mapping](../../BUILDING.md#nvme-resume)
with `OUT_DIR=out-ps4` and the PS4 lunch environment already set.

```sh
"$PS4_PLATFORM/tools/with_android17_r8.sh" "$R8_QPR2" \
    build/soong/soong_ui.bash --make-mode d8 r8
```

Use that same wrapper on subsequent build invocations to keep the tool
inputs consistent. Do not replace built host JARs by hand.

## Graphics validation

The [product10 build](../../docs/HANDOFF.md#current-checkpoint) used the
refreshed overlays, the framework Gralloc4 source change and the kernel
extractor fix. Android checked all five freshly linked ELFs. The optional
HIDL allocator patch is outside the selected AIDL graphics path. The list
below preserves the earlier review history and should not be applied as a
second patch series.

## Historical graphics candidates

| Patch | AOSP project and base revision | Warning and change | Verification still required |
| --- | --- | --- | --- |
| `minigbm-hidl-allocator-indices.patch` | minigbm `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` | Uses size_t for HIDL allocator iteration and rollback. Separate from the PS4 AIDL product overlay. | Link the HIDL service and test partial allocation rollback if selected. |
| `minigbm-handle-data-size.patch` | `external/minigbm` `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` | Replaces `offsetof` on the non-standard-layout `cros_gralloc_handle` with the same `sizeof(handle) - sizeof(native_handle_t)` size calculation already used by `cros_gralloc_driver.cc`. | Link the mapper and allocator and check Android buffer imports. |
| `frameworks-gralloc4-check-service.patch` | `frameworks/native` `ae266dcb706d083868578cfedce381ef44488a07` | Uses `AServiceManager_checkService` in Gralloc4's isolated-UID branch. Android 17 r1 Binder docs define this as immediate/nonblocking; regular callers retain `waitForService`. | Check service startup with both caller types, especially absent or late services. The isolated path no longer polls for five seconds. |
| `mesa-radeonsi-cxx-primitive-map.patch` | `external/mesa3d` `875160ed32cc5bc32777fa04870a0a57ed38c987` | Replaces the C99-indexed array in C++ with an explicit switch preserving all 16 primitive-to-register mappings and the bounds assertion. This location is outside the PS4 overlay hunk in the dirty source file. | Link RadeonSI and test draws and invalid input handling. |
| `mesa-android-diagnostics.patch` | `external/mesa3d` at the same revision with the PS4 overlay | Uses explicit component and field masks, removes duplicate SDMA initializers, bounds formatting, uses owned strings for variable lengths and gives tokenizers local state. | Link RADV and Gallium. Exercise SDMA, shader strings, OpenCL mangling, ACO diagnostics, HUD labels and extension parsing. |

Both Mesa patches passed `git apply --check` together. In an isolated tree
they reproduced all 26 tested source files byte for byte. The retained Meson
`compile_commands.json` supplied the Android API 37 x86-64 commands. With
outputs redirected and the live tree read-only, 34 objects compiled, including
nine RadeonSI generation variants. The checks promoted the relevant
`c99-designator`, `initializer-overrides`, `constant-conversion` and
`deprecated-declarations` warnings to errors. A source comparison matched
all 16 primitive mappings against the enum and generated register names.
The five mask and SDMA objects matched the previous release objects byte
for byte. Product10 subsequently completed the links. Final image and
hardware tests remain open.

Minigbm and Gralloc4 were tested in isolation using the product8 Android
Clang commands from the prerequisite phase, with the live source and
outputs mounted read-only. For minigbm, `git apply --unidiff-zero` requires
the pinned base with the [current AMDGPU overlay](../../hardware/ps4/graphics/mesa/patches/README.md#minigbm).
Fifteen minigbm and two Gralloc4 objects compiled with
`-Werror=invalid-offsetof` and `-Werror=deprecated-declarations`.
Android Clang r584948b's `llvm-dis` showed identical non-metadata IR for
all fifteen minigbm objects. For each Gralloc4 object the only non-metadata
differences were the isolated lookup call and its declaration. The regular
`waitForService` path remained intact. Product10 incorporates the isolated lookup
change. Binder startup timing remains untested.

Host ASan/UBSan checks passed for the PS4 minigbm and client-target tests
with mocked DRM calls. A separate host exercise of Android 17's
`libcutils/native_handle.cpp` verified the descriptor offset, data size,
clone, independent close and integer payload for one through five real
file descriptors. This does not exercise an Android allocator process.

The build log also has a large set of AOSP Kotlin/Java deprecation and API
surface warnings. Use the completed log and
[`docs/BUILD-DEPRECATIONS.md`](../../docs/BUILD-DEPRECATIONS.md) to sort those
by source owner and verify proposed replacements against the same Android 17
revision. Do not bulk-edit upstream framework APIs without checking their
behavior and compatibility.

## Ruby remote animation targets

Apply [ruby-remote-animation-target.patch](ruby-remote-animation-target.patch)
in AOSP frameworks/base at 94b4c163b7dfe5ce3607f7bb8456f9573f7de57d.
Product 33 recorded ten NexusLauncher crashes on the missing public float
`RemoteAnimationTarget.cornerRadius`. Ruby 17068098 reads and writes that
float immediately after rotationChange. Preserve that order and rebuild
the framework as a unit. The PS4 defaults to square targets. Retest
Recents and returning Home repeatedly on the rebuilt image.

## Live Hardware QA Graphics & Native Bridge Fixes (Dec 26, 2026)

- [berberis-vulkan-nullable-holder.patch](berberis-vulkan-nullable-holder.patch):
  Applies to `frameworks/libs/native_bridge_support`. Null-guards
  `GuestHolder::~GuestHolder()`, `GuestType<T*>::GuestType(...)`, and
  `HostHolder::~HostHolder()` in `android_api/libvulkan/proxy/gen_vulkan.go` so
  optional/nullable Vulkan out-struct pointers (such as
  `vkGetDeviceFaultInfoEXT`) do not SIGSEGV at `0x0`. Physically validated on
  PS4 Fat (`CUH-1115A`).
- [mesa3d-ps4-radv-vram-heap.patch](mesa3d-ps4-radv-vram-heap.patch):
  Applies to `external/mesa3d`. Adds `radv_use_apu_fake_heaps()` in
  `src/amd/vulkan/radv_physical_device.c` to disable APU `2/3 * (VRAM + GTT)`
  heap inflation for `CHIP_LIVERPOOL` and `CHIP_GLADIUS`, reporting exact
  `3,072.0 MiB` (`0xc0000000`) `DEVICE_LOCAL` VRAM. Physically validated via
  `cmd gpu vkjson` and 40-iteration `x86_64`/ARM64 Vulkan memory probes.
- [mesa3d-radeonsi-utrace-fini-null.patch](mesa3d-radeonsi-utrace-fini-null.patch):
  Applies to `external/mesa3d`. Guards `si_utrace_fini()` in
  `src/gallium/drivers/radeonsi/si_utrace.c` and `u_trace_fini()` in
  `src/util/perf/u_trace.c` against uninitialized `u_trace`/`si_ds_device`
  state when `si_create_context()` fails early under GPU `-ENOMEM`, preventing
  a `free_chunk(NULL)` SIGSEGV in `system_server`'s `RenderThread`. Flashed and
  boot-validated on PS4 Fat (`CUH-1115A`) in `libgallium_dri.so` (`5965671c...`).
- **Berberis ARM64 non-FMA3 JIT** (`frameworks/libs/binary_translation`,
  untracked OpenBook ARM64 translator files): added `!host_platform::kHasFMA`
  JIT lowerings in `lite_translator_fp_scalar.inc`,
  `lite_translator_simd_three_same.inc`, `lite_translator_simd_indexed.inc`,
  `lite_translator_simd_scalar_three_same.inc`, and
  `heavy_optimizer/arm64/frontend.cc` for scalar `FMADD`/`FMSUB`/`FNMADD`/`FNMSUB`
  (FP32 widened to FP64 for exact product), vector/indexed `FMLA`/`FMLS`, and
  `FRECPS`/`FRSQRTS` so AMD Jaguar (`btver2`, no FMA3) stays in JIT instead of
  trapping to the interpreter. Flashed and validated live on PS4 Fat
  (`CUH-1115A`) in `libberberis_arm64.so` (`8140d591...`, zero FMA3 `0x1f......`
  JIT breaks).
