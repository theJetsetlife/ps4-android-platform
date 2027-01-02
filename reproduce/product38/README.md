# Product 38 (OpenBook Desktop + Linux 7.3 + Digitalis ARM64)

Product 38 unifies the OpenBook Android 17 desktop integration (`codex/openbook-kernel-7.3`),
the Linux `7.3.0` PS4 kernel (with SAMU/JailStation CCP, 7.3.4 GPU backports, HDMI IEC958
audio unmute, and MN864729 HDMI line-0 VSYNC resync), the Digitalis ARM64 native bridge,
Mesa3D Sea Islands / Liverpool GCN2 fixes, full Ruby Desktop interaction fixes, audio/media
SELinux MLS policies, and default-enabled AVF Linux Terminal.

## Applying Product 38 patches

Use the [replay wrapper](../README.md) with argument `38` (which now invokes
[kernel.sh](kernel.sh) to reconstruct and compile Linux `7.3.0` `#94` directly
from public `android-mainline` commit `f560422e05b78b2bd66b55ff70e3a4de104e0c65`
plus [mainline-7.3-ps4-base.patch.xz](mainline-7.3-ps4-base.patch.xz),
[kernel-series.txt](kernel-series.txt), and [firmware.sha256](firmware.sha256)),
or apply [apply.sh](apply.sh) to a Product 36 staged AOSP checkout (superseding
[Product 37](../product37/README.md)) before running
`reproduce/product35/stage.py`:

```bash
./reproduce/product38/apply.sh "$ANDROID_BUILD_TOP"
```

All patch checksums are locked in [patches.sha256](patches.sha256) and checked
by `python3 -B reproduce/check.py` (pass `--mainline "$MAINLINE_REPO"` to
verify exact Kernel `#94` source tree hash `7745cc98d914af5d01f9a631cb201cc3b9c59af3`).

## Clean-room check

[check_android.py](check_android.py) recreates all 34 patched Android projects on temporary Git indexes,
from the pinned public commits and the files in this repository. It compares them with
[projects.lock](projects.lock) and does not touch the checkout:

```bash
python3 -B reproduce/product38/check_android.py "$ANDROID_BUILD_TOP"
```

`--compare` also lists every file in the checkout that differs, so a change that exists only on one PC
is found. Run it before every push. `--write-lock` records new trees after a patch was added.
`external/mesa3d` and `external/minigbm` are checked by `hardware/ps4/graphics/mesa/provenance.py`.

## Android 17 patch stack

This table covers the releases up to `ps4.r5.4`. The newer ones are in the
[patch guide](../../patches/android17/README.md#ps4r55-patches).

| Project | Patch | Purpose |
| --- | --- | --- |
| `art` | `art-libnativebridge-cpu-abi.patch` | Expose `arm64-v8a` ABI through `libnativebridge` for Digitalis translation |
| `frameworks/base` | `frameworks-base-native-services-host-abi.patch` | Route translated native services cleanly on x86-64 host ABI |
| `frameworks/base` | `ruby-login-known-signer.patch` | Authorize Ruby Login (`INTERACT_ACROSS_USERS_FULL` `knownSigner`) |
| `frameworks/base` | `ruby-desktop-drag-and-idesktopmode.patch` | Add `DragEvent.getInputSource()` / `getMetaState()` and full Ruby `IDesktopMode` codes 13-20 with `FLAG_ONEWAY` handling |
| `frameworks/base` | `ruby-desktop-clipdata-and-user-switcher.patch` | Add `ClipData`/`ClipDescription.containsContentUri()` and `UserProperties.getShowInUserSwitcher()` |
| `frameworks/base` | `ruby-taskbar-recent-tasks.patch` | Send the change flags Ruby's taskbar needs to reload its list of open windows |
| `frameworks/base` | `systemui-reboot-to-orbis-power-menu.patch` | "Reboot to Orbis" next to Restart in the power menu; opens the existing app, which asks first |
| `frameworks/libs/native_bridge_support` | `native-bridge-libbinder-ndk-arm64.patch` | Fix ARM64-to-x86-64 `libbinder_ndk` custom trampolines |
| `frameworks/libs/native_bridge_support` | `native-bridge-libbinder-ndk-arm32.patch` | Add ARM32-to-x86 `libbinder_ndk` custom trampolines |
| `frameworks/libs/native_bridge_support` | `berberis-vulkan-nullable-holder.patch` | Null-guard optional Vulkan out-struct proxy holders (`GuestHolder`/`HostHolder`) |
| `external/mesa3d` | `mesa3d-ps4-liverpool-gcn2-fixes.patch` | Liverpool 128 KiB/TCC L2 cache, 14-bit SDMA 2.0 limits, and 2-SE VGT workarounds |
| `external/mesa3d` | `mesa3d-ps4-radv-vram-heap.patch` | Disable APU fake heap inflation on Liverpool/Gladius to report exact 3,072 MiB VRAM |
| `external/mesa3d` | `mesa3d-radeonsi-utrace-fini-null.patch` | Guard `si_utrace_fini`/`u_trace_fini` against NULL dereference under GPU `-ENOMEM` |
| `external/mesa3d` | `mesa3d-radv-astc-bc3.patch` | Transcode 4x4/8x8/12x12 ASTC textures to hardware BC3 (8 bpp) in RADV compute decode (4x VRAM reduction) |
| `packages/modules/Virtualization` | `ps4-terminal-default-enabled.patch` | Default-enable `VmTerminalApp` (`com.android.virtualization.terminal`) |
| `hardware/interfaces` | `audio-aidl-hdmi-external-port.patch` | Support dynamic external `AUDIO_DEVICE_OUT_HDMI` port in `ModulePrimary` and ALSA `{0, 3}` routing in `StreamPrimary` |
| `packages/modules/Bluetooth` | `bluetooth-mt7668-sniff-subrating.patch` | Handle MT7668 `CommandStatus` on `HCI_Sniff_Subrating` without aborting GD HCI |
| `packages/modules/Bluetooth` | `bluetooth-mt7668-le-set-privacy-mode.patch` | Send `LE_SET_PRIVACY_MODE` only to controllers that list the command, so a new LE bond no longer stops Bluetooth |
| `packages/modules/Wifi` | `wifi-nl80211-feature-bits.patch` | Read the nl80211 feature word as bits, so scans work on drivers without random-MAC scanning |
| `system/sepolicy` | `sepolicy-kexec-loader.patch` | Private attribute `kexec_loader`: the one domain allowed `kexec_image_load`/`kexec_initramfs_load` and `misc` access (only PS4 `ps4_abl` carries it) |
| `system/core` | `init-reboot-rescue-target.patch` | Handle `sys.powerctl=reboot,rescue` (`adb reboot rescue`) via BCB `boot-rescue` + kexec |
| `packages/modules/adb` | `adb-recovery-keeps-authentication.patch` | Authenticate in recovery where ro.adb.secure asks for it |
| `system/core` | `fastbootd-through-adb-only.patch` | Accept network connections only through adb |
| `bootable/recovery` | `recovery-restart-after-wipe.patch` | Start Android right after a requested wipe; keep a bootloader wipe request when the wipe fails |
| `bootable/recovery` | `recovery-menu-always-visible.patch` | Show the menu instead of "No command"; no automatic restart of fastbootd without a screen; a leftover rescue request no longer blocks the bootloader menu |
| `bootable/recovery` | `recovery-rescue-esc-key.patch` | Leave rescue mode with Esc or any restart; Esc also cancels ADB sideload |

The graphics build applies the `external/mesa3d` patches itself and needs an untouched
Mesa checkout, so `apply.sh` only checks their checksums.

## Device tree additions (`device/sony/ps4`)

- `desktop/`: OpenBook framework/SystemUI overlays (including `config_isMainUserPermanentAdmin=true`
  so clean-boot Setup Wizard receives a valid `FLAG_MAIN` admin user), CP2A aconfig release maps,
  USB UVC external camera provider config, and boot animation.
- `audio_policy_configuration.xml` & `sepolicy/genfs_contexts`: External removable `HDMI Out`
  (`AUDIO_DEVICE_OUT_HDMI` @ `44100 Hz`, `Fallback` `AUDIO_DEVICE_OUT_STUB`) driven by kernel
  `EXTCON_DISP_HDMI` (`/devices/pci0000:00/0000:00:01.0/extcon` labeled `sysfs_extcon`).
- `ueventd.rc`, `sepolicy/ps4_bluetooth.te`, & `ps4_android.mk`: Bluetooth `rfkill`/`hci*`
  permissions, `hal_bluetooth_default` SELinux rules, and full desktop Bluetooth profile properties.
- `overlay/frameworks/base/packages/SettingsProvider/`: Default stay-awake timeout for console use.
- `native-bridge/` & `sepolicy/ps4_native_bridge.te`: Digitalis ARM64 (+ opt-in 32-bit) native bridge integration.
- `sepolicy_private/ps4_memfd_mls.te` & `sepolicy/hal_audio_fmq.te`: `mlstrustedobject` and
  `audioserver_tmpfs` rules under `sys.use_memfd=true` for app audio, `system_server` `SoundPool`,
  and AVF `crosvm_vu_snd`.
- `permissions/ps4_core_hardware.xml`: Vulkan 1.3 / Level 1 / Compute 0, OpenGL ES AEP,
  touchscreen/game_controls/verified_boot, microphone, and network location features for Play Store compatibility.
- `kernel/ps4-mainline-virt.config`, `kernel/ps4-mainline-7.3.config`, and
  `kernel/prebuilt-7.3/bzImage`: Linux 7.3.0 kernel configuration (`CONFIG_EXTCON=y`,
  `CONFIG_KEXEC_FILE=y`) and prebuilt (see `kernel/prebuilt-7.3/README.md`).
- `init.recovery.ps4.rc`, `BoardConfig.mk` and `ps4_android.mk`: kernel-less 32 MiB
  recovery with `adbd` (5555) and `fastbootd` over TCP (5554), booted by ps4-abl;
  `misc` in `fstab.android-desktop` and `sepolicy/file_contexts`.
- `health/main.cpp`: battery capacity 100 on a console without a battery
  (no low-battery warning in Setup).
- `media_codecs.xml` and `init.ps4-browser-flags.rc`: software AV1 off and a
  Chrome/WebView GPU memory budget, so browser video plays as VP9 without drops.
- `ruby/apps/` and `tools/stage_ruby_apps.py`: Ruby 17068098 preinstalled apps
  and features, staged from a SHA-256 lock (this repository is public; Ruby and
  proprietary assets are permitted, with only personal data and private signing
  keys excluded from Git).
- `ps4-abl/`, `sepolicy_private/ps4_abl.te` and `tools/sync_ps4_abl.py`:
  ps4-abl's reboot path. A PS4 hardware reset only returns to the PS4 system,
  so `ps4-abl-kexec` (Android and recovery) loads the kernel ps4-abl chooses
  during init's shutdown trigger and the kernel executes it at the restart;
  it also marks the slot successful at `sys.boot_completed=1`. Sources are
  copied from the ps4-abl tree with their commit in `ps4-abl/SOURCE.txt`.

## Linux 7.3.0 kernel patch series

Applied in order on top of PS4 Linux 7.3.0 base commit `d43da64c7ce678a14384409d1625556551df93d1`:

1. `patches/kernel/android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch`
2. `patches/kernel/android-mainline-7.3.0-ps4-7.3.4-backports.patch`
3. `patches/kernel/android-mainline-7.3.0-ps4-hdmi-iec958-unmute.patch`
4. `patches/kernel/android-mainline-7.3.0-ps4-samu-jailstation.patch`
5. `patches/kernel/android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch`
6. `patches/kernel/android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch`
7. `patches/kernel/android-mainline-7.3.0-ps4-sky2-aeolia-phy-irq.patch`
8. `patches/kernel/android-mainline-7.3.0-ps4-xhci-debugfs-bar-names.patch`
9. `patches/kernel/android-mainline-7.3.0-ps4-trng-early-register.patch`
10. `patches/kernel/android-mainline-7.3.0-ps4-kexec-restart.patch`
11. `patches/kernel/android-mainline-7.3.0-ps4-kexec-handoff.patch`
12. `patches/kernel/android-mainline-7.3.0-ps4-restart-no-reset.patch`
13. `patches/kernel/android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch`
14. `patches/kernel/android-mainline-7.3.0-ps4-kexec-reliability.patch`
15. `patches/kernel/android-mainline-7.3.0-ps4-kexec-and-dce8-polish.patch`

Kernel `#39` adds patches 16–21 and uses
`device/sony/ps4/kernel/ps4-r5-wifi.config`:

16. `patches/kernel/android-mainline-7.3.0-ps4-r5-wifi.patch`
17. `patches/kernel/android-mainline-7.3.0-ps4-mt76x8-regulatory-deadlock.patch`
18. `patches/kernel/android-mainline-7.3.0-ps4-wlan-power-cycle.patch`
19. `patches/kernel/android-mainline-7.3.0-ps4-mwifiex-scan-boottime.patch`
20. `patches/kernel/android-mainline-7.3.0-ps4-kexec-bus-master.patch`
21. `patches/kernel/android-mainline-7.3.0-ps4-silent-splash.patch`

Kernel `#41` (`ps4.r5.3`) adds patch 22:

22. `patches/kernel/android-mainline-7.3.0-ps4-restart-from-kernel.patch`

Kernel `#42` and `#43` (`ps4.r5.3.1`) add patches 23–24 (plus read-only
`CONFIG_UFS_FS=y` in `device/sony/ps4/kernel/ps4-mainline-7.3.config`):

23. `patches/kernel/android-mainline-7.3.0-ps4-kexec-sdio-wlan.patch`
24. `patches/kernel/android-mainline-7.3.0-ps4-kexec-sky2-no-carrier.patch`

Kernels `#44` to `#58` (`ps4.r5.5`) add patches 25–34 (plus `CONFIG_PS4_DDR3=y`, `CONFIG_BT_HCIBTUSB=y`
and six RTL8761 firmware files):

25. `patches/kernel/android-mainline-7.3.0-ps4-mts-baikal-kexec-rx-storm.patch`
26. `patches/kernel/android-mainline-7.3.0-ps4-restart-to-orbis.patch`
27. `patches/kernel/android-mainline-7.3.0-ps4-gladius-shader-power-up.patch`
28. `patches/kernel/android-mainline-7.3.0-ps4-gladius-dp-pixel-clock.patch`
29. `patches/kernel/android-mainline-7.3.0-ps4-gladius-dp-vid-n.patch`
30. `patches/kernel/android-mainline-7.3.0-ps4-kexec-ahci-ports.patch`
31. `patches/kernel/android-mainline-7.3.0-ps4-kexec-display-idle.patch`
32. `patches/kernel/android-mainline-7.3.0-ps4-high-res-timers.patch`
33. `patches/kernel/android-mainline-7.3.0-ps4-ddr3-block-device.patch`
34. `patches/kernel/android-mainline-7.3.0-ps4-kexec-gpu-interrupts.patch`

Kernel `#94` (`ps4.r5.5`) adds patches 35–44. Patch 35 changes the Wi-Fi modules
as well:

35. `patches/kernel/android-mainline-7.3.0-mwifiex-failed-init.patch`
36. `patches/kernel/android-mainline-7.3.0-ps4-kexec-keep-bus-master.patch`
37. `patches/kernel/android-mainline-7.3.0-ps4-splash-normal-boot-only.patch`
38. `patches/kernel/android-mainline-7.3.0-ps4-kexec-gladius-compute-reset.patch`
39. `patches/kernel/android-mainline-7.3.0-ps4-menu-1080p.patch`
40. `patches/kernel/android-mainline-7.3.0-ps4-gladius-ring-retry.patch`
41. `patches/kernel/android-mainline-7.3.0-ps4-vbstate-warning.patch`
42. `patches/kernel/android-mainline-7.3.0-ps4-aeolia-hdmi-events.patch`
43. `patches/kernel/android-mainline-7.3.0-ps4-hdmi-replug-modeset.patch`
44. `patches/kernel/android-mainline-7.3.0-ps4-gpu-readout.patch`

See [the build and test procedure](../../docs/WIFI-BRINGUP.md).
