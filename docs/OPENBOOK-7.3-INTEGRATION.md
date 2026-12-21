# OpenBook desktop and Linux 7.3 integration

## Revision

This work is based on private repository `main` at `4c98a2097923fdded9bf767efad65e3c66dc7c6f` and is published from branch `codex/openbook-kernel-7.3`. The Android target is Android 17 `ps4_android-cp2a-eng` (`CP2A.260605.016`). OpenBook is the design reference: [Mhsbrian/OpenBook](https://github.com/Mhsbrian/OpenBook). The local cp2a source snapshot did not preserve a separate OpenBook commit ID.

## Product changes

- OpenBook framework and SystemUI resource overlays plus its CP2A release/aconfig maps configure desktop behavior. They run alongside the Ruby launcher and Google app product integration.
- The default wallpaper and OpenBook boot animation are included.
- AOSP's external UVC camera provider, manifest and vendor config are packaged for USB cameras.
- USB audio policy remains included from the PS4 product configuration.
- AOSP AVF packages are inherited for the Linux development path and Android Terminal app.
- The product packages the Linux 7.3 kernel candidate. Its SHA-256 is `08e5244a491d1ebe529920b3e139b5c0d2264e1d377eac560a59a3eddd3a6ee6`; its source checkout commit is `d43da64c7ce678a14384409d1625556551df93d1`. Local PS4 GPU/bridge changes were present when it was built. The prebuilt has no embedded initramfs; AOSP supplies the Android ramdisk. KVM, AMD KVM, virtio and vsock settings are recorded in `device/sony/ps4/kernel/ps4-mainline-virt.config`.
- The kernel command line advertises VM support and disables protected-VM support. This does not establish runtime KVM operation on the console.

## Verification and next checks

The desktop overlay-only build and Mesa build/Android ELF checks passed in the source checkout. The full targeted image build is still running; no image build result is claimed by this revision. This repository does not claim runtime verification for the camera, audio, KVM, or desktop behavior. The current machine is in State A, with the Android SSD attached to CachyOS and the PS4 Slim powered off, so no live console checks have been run.

Before any clean-flash test across incompatible builds, wipe or format `userdata` as part of the flash procedure, equivalent to `fastboot -w`. Do not carry stale `/data` state into the test.

## Local-only inputs

The Ruby product integration remains present. Proprietary Ruby APK/library inputs and the local ADB authorization key are not tracked in Git; the user's local AOSP checkout retains those inputs. This keeps the project source branch free of those local credentials and proprietary blobs.
