# PS4 Linux 7.3 kernel prebuilt

`bzImage` is PS4 Linux `7.3.0-ps4-boot-test+` build `#22`, built with
clang 23.1.7 / LLD 23.1.7 (`LLVM=1`), as recorded in the kernel's version string.

- **SHA-256**: `8992af3932073716e8b7f3c7c5c6a9d16e5202a1c586befe5c10485306390579`
- **Base commit**: `d43da64c7ce678a14384409d1625556551df93d1`
- **Kernel config**: `../ps4-mainline-7.3.config` (with `../ps4-mainline-virt.config`
  enabling AMD KVM, `vsock`, and `vhost-vsock`; no embedded initramfs).
- **Previous prebuilts**: build `#21`, SHA-256
  `9b1d1310e9aabbb622a14dcd06e3bf46498c222f48168ba151dfbe525c968552`
  (patches 1-11; booted Android on the original PS4), build `#20`, SHA-256
  `1cdd2b1f4fe19d7f5e082dc90ea061658b6ddb9bda3be198e25edd470dc2253c`
  (patches 1-10; booted Android and recovery), build `#19`, SHA-256
  `937269de30b1a3e5b37f277fa3d84c13944ee620720603962a2b9330d34c823e`
  (patches 1-9; booted Android on the original PS4 on December 25), build `#18`, SHA-256
  `04332607c5cdf3133fa295958e5c0fea76147773d79695329fc4d3baff4a06fb`
  (patches 1-6; booted on the original PS4, CUH-1115A Aeolia, with HDMI audio),
  and build `#17`, SHA-256
  `1dc52bdef43e91bd714b8dfa3368b5b531aa04d9ef34c7a62644c3aee7ce0d62`
  (patches 1-5; the kernel validated on the PS4 Slim in Product 38).

## Patch series applied

1. `patches/kernel/android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch`
2. `patches/kernel/android-mainline-7.3.0-ps4-7.3.4-backports.patch`
3. `patches/kernel/android-mainline-7.3.0-ps4-hdmi-iec958-unmute.patch`
4. `patches/kernel/android-mainline-7.3.0-ps4-samu-jailstation.patch`
5. `patches/kernel/android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch`
6. `patches/kernel/android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch`
   (from `#18`)
7. `patches/kernel/android-mainline-7.3.0-ps4-sky2-aeolia-phy-irq.patch` (`#19`)
8. `patches/kernel/android-mainline-7.3.0-ps4-xhci-debugfs-bar-names.patch` (`#19`)
9. `patches/kernel/android-mainline-7.3.0-ps4-trng-early-register.patch` (`#19`)
10. `patches/kernel/android-mainline-7.3.0-ps4-kexec-restart.patch` (`#20`,
    with `CONFIG_KEXEC_FILE=y`)

11. `patches/kernel/android-mainline-7.3.0-ps4-kexec-handoff.patch` (`#21`)
12. `patches/kernel/android-mainline-7.3.0-ps4-restart-no-reset.patch` (`#22`)

`#20` and `#21` booted Android on the original PS4 (CUH-1115A) on
December 25. `#22` is flashed and not yet booted; the kexec jump with the
hand-off (patch 11) is not yet tested.

Android's AOSP boot image supplies the Android ramdisk and the PS4 `BoardConfig.mk`
command line. Rebuild from the PS4 kernel tree and update both `bzImage` and this
file whenever the kernel patch series changes.
