# PS4 Linux 7.3 kernel prebuilt

`bzImage` is PS4 Linux `7.3.0-ps4-boot-test+` build `#24`, built with
Android clang (`LLVM=1 LLVM_IAS=1`), as recorded in the kernel's version string.

**Working-tree qualification warning (2026-12-27):** the current `bzImage` in
this checkout identifies itself as build `#32` and has SHA-256
`94ec4455a0bf80a23931e5b6c50b63ebe8317189a2a8b35e297c06ff7f6716ce`. It does
not match the `#24` artifact documented below. A local output artifact was
found with the same SHA-256. The image's embedded config has SHA-256
`f99d281c53015cc883da2098014d3873539a48e01acb0fa016713f6126eca3ea`; its
metadata identifies Android Clang 20.0.0 based on r547379. The matching source
worktree is based on `d43da64c7ce678a14384409d1625556551df93d1`, but has 49
tracked changes and 13 untracked files. There is no #32 build log or clean,
ordered source snapshot tying those changes to the image. This is partial
provenance evidence, not reproducibility or qualification. Do not label or
package it as the documented `#24` or `#28` kernel.
Some derived config files in the retained output directory were regenerated
with a mismatched host toolchain during inspection. The `.config` was restored
to the hash extracted from the image; the other generated config headers are
not build evidence.

- **SHA-256**: `a675a50f613edb83704eb66f1e3455869ecb9cd32c28bda075a1f6c1c878065b`
- **Base commit**: `d43da64c7ce678a14384409d1625556551df93d1`
- **Kernel config**: `../ps4-mainline-7.3.config` (with `../ps4-mainline-virt.config`
  enabling AMD KVM, `vsock`, and `vhost-vsock`; no embedded initramfs).
- **Previous prebuilts**:
  - build `#23`, SHA-256 `79376622ceb95e85d479fb8a270122a33e5b9651ba0b4b10fc9f00612720ba85` (patches 1-13; booted Android 17 on original PS4 CUH-1115A)
  - build `#22`, SHA-256 `8992af3932073716e8b7f3c7c5c6a9d16e5202a1c586befe5c10485306390579` (patches 1-12)
  - build `#21`, SHA-256 `9b1d1310e9aabbb622a14dcd06e3bf46498c222f48168ba151dfbe525c968552` (patches 1-11; booted Android on original PS4)
  - build `#20`, SHA-256 `1cdd2b1f4fe19d7f5e082dc90ea061658b6ddb9bda3be198e25edd470dc2253c` (patches 1-10; booted Android and recovery)
  - build `#19`, SHA-256 `937269de30b1a3e5b37f277fa3d84c13944ee620720603962a2b9330d34c823e` (patches 1-9; booted Android on original PS4)
  - build `#18`, SHA-256 `04332607c5cdf3133fa295958e5c0fea76147773d79695329fc4d3baff4a06fb` (patches 1-6; booted on original PS4 CUH-1115A with HDMI audio)
  - build `#17`, SHA-256 `1dc52bdef43e91bd714b8dfa3368b5b531aa04d9ef34c7a62644c3aee7ce0d62` (patches 1-5; validated on PS4 Slim CUH-2215B in Product 38)

## Patch series applied

1. `patches/kernel/android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch`
2. `patches/kernel/android-mainline-7.3.0-ps4-7.3.4-backports.patch`
3. `patches/kernel/android-mainline-7.3.0-ps4-hdmi-iec958-unmute.patch`
4. `patches/kernel/android-mainline-7.3.0-ps4-samu-jailstation.patch`
5. `patches/kernel/android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch`
6. `patches/kernel/android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch` (`#18`)
7. `patches/kernel/android-mainline-7.3.0-ps4-sky2-aeolia-phy-irq.patch` (`#19`)
8. `patches/kernel/android-mainline-7.3.0-ps4-xhci-debugfs-bar-names.patch` (`#19`)
9. `patches/kernel/android-mainline-7.3.0-ps4-trng-early-register.patch` (`#19`)
10. `patches/kernel/android-mainline-7.3.0-ps4-kexec-restart.patch` (`#20`, `CONFIG_KEXEC_FILE=y`)
11. `patches/kernel/android-mainline-7.3.0-ps4-kexec-handoff.patch` (`#21`)
12. `patches/kernel/android-mainline-7.3.0-ps4-restart-no-reset.patch` (`#22`)
13. `patches/kernel/android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch` (`#23`)
14. `patches/kernel/android-mainline-7.3.0-ps4-kexec-reliability.patch` (`#24`)

`#24` is flashed and boot-validated on Android 17 (`SELinux=Enforcing`, `slot=_a`,
`verifiedbootstate=green`) on the original PS4 (`CUH-1115A`, Aeolia); live
Linux→Linux kexec reboot transitions on `#24` and PS4 Slim (`CUH-2215B`, Baikal)
hardware validation remain open.

Android's AOSP boot image supplies the Android ramdisk and the PS4 `BoardConfig.mk`
command line. Rebuild from the PS4 kernel tree and update both `bzImage` and this
file whenever the kernel patch series changes.
