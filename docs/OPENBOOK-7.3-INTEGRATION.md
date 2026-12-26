# OpenBook desktop and Linux 7.3 integration

## Revision

This integration merges the OpenBook desktop and Linux 7.3 work from
`codex/openbook-kernel-7.3` (`5ba7054`) into `main` as **Product 38**.
The Android target is Android 17 `ps4_android-cp2a-eng` (`CP2A.260605.016`).
OpenBook is the design reference: [Mhsbrian/OpenBook](https://github.com/Mhsbrian/OpenBook).

## Product changes

- OpenBook framework and SystemUI resource overlays plus its CP2A release/aconfig maps
  configure desktop behavior alongside the Ruby launcher and Google app integration.
  `device/sony/ps4/desktop/overlays/framework/res/values/config.xml` sets
  `config_isMainUserPermanentAdmin=true` so clean-boot Setup Wizard receives a valid
  `FLAG_MAIN` admin user (`User 10`) instead of crashing with `UserHandle cannot be null`.
- The default wallpaper and OpenBook boot animation are included.
- AOSP's external UVC camera provider, manifest, and vendor config are packaged for USB cameras.
- Digitalis `arm64-v8a` native bridge (`device/sony/ps4/native-bridge/`,
  `sepolicy/ps4_native_bridge.te`, and the 3 ABI/Binder patches) enables ARM64 Play Store apps.
- Audio/media SELinux MLS rules (`sepolicy_private/ps4_memfd_mls.te`, `sepolicy/hal_audio_fmq.te`)
  grant `mlstrustedobject` and `audioserver_tmpfs` access under `sys.use_memfd=true` for app
  audio, `system_server` `SoundPool`, and AVF `crosvm_vu_snd`.
- AOSP AVF packages are inherited for the Linux development environment, with `VmTerminalApp`
  default-enabled (`patches/android17/ps4-terminal-default-enabled.patch`).
- The product packages Linux `7.3.0-ps4-boot-test+` (`#14`, SHA-256
  `5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1`), built from base commit
  `d43da64c7ce678a14384409d1625556551df93d1` with the 5-patch kernel series recorded in
  [Product 38](../reproduce/product38/README.md#linux-730-kernel-patch-series). Full kernel
  configuration is saved at `device/sony/ps4/kernel/ps4-mainline-7.3.config`.
- `BoardConfig.mk` advertises `androidboot.hypervisor.vm.supported=1` and
  `androidboot.hypervisor.protected_vm.supported=0`.

## Physical validation status (PS4 Slim, SELinux Enforcing)

- **Physically validated**: Linux `7.3.0` with SAMU/JailStation CCP + 7.3.4 GPU backports +
  HDMI IEC958 unmute; Mesa3D Liverpool GCN2 fixes; Digitalis ARM64 native bridge running
  Play Store Minecraft Bedrock (`arm64-v8a`) smoothly; Ruby Login `knownSigner`; zero app
  `audioserver_tmpfs`/`mediaswcodec`/`ps4_media_fmq_tmpfs`/GPU `getattr` SELinux denials;
  AVF Linux Terminal downloading Ferrochrome `x86_64` and booting `crosvm`.
- **Built, awaiting next State B boot test**: `bzImage #14` MN864729 HDMI line-0 VSYNC resync,
  Setup Wizard `FLAG_MAIN` clean-boot fix, `DragEvent.getInputSource()` + full `IDesktopMode`
  13-20 Binder remapping, `system_server` `SoundPool` & `crosvm_vu_snd` SELinux rules, and
  default-enabled `VmTerminalApp`.

Before any clean-flash test across incompatible builds, wipe or format `userdata` and `metadata`
as part of the flash procedure, equivalent to `fastboot -w`.

## Public repository & upload restrictions

This repository is **public**. Ruby 17068098 APK/library inputs and proprietary
firmware blobs are permitted (staged via `reproduce/build.sh` or directly as
needed). The **only** upload restrictions are **personal data** (such as local
ADB authorization keys `PS4_ADB_KEYS`, local network IPs/MACs, credentials, or
userdata) and **private signing keys**, which must never be committed to Git.
