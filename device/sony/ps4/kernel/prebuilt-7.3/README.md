# PS4 Linux 7.3 kernel prebuilt

`bzImage` is the selected PS4 Linux `7.3.0-ps4-boot-test+` (`#14`) kernel built
with Android clang (`r596125`, `LLVM=1`).

- **SHA-256**: `5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1`
- **Base commit**: `d43da64c7ce678a14384409d1625556551df93d1`
- **Kernel config**: `../ps4-mainline-7.3.config` (with `../ps4-mainline-virt.config`
  enabling AMD KVM, `vsock`, and `vhost-vsock`; no embedded initramfs).

## Patch series applied

1. `patches/kernel/android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch`
2. `patches/kernel/android-mainline-7.3.0-ps4-7.3.4-backports.patch`
3. `patches/kernel/android-mainline-7.3.0-ps4-hdmi-iec958-unmute.patch`
4. `patches/kernel/android-mainline-7.3.0-ps4-samu-jailstation.patch`
5. `patches/kernel/android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch`

Android's AOSP boot image supplies the Android ramdisk and the PS4 `BoardConfig.mk`
command line. Rebuild from the PS4 kernel tree and update both `bzImage` and this
file whenever the kernel patch series changes.
