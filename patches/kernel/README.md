# PS4 kernel patches

## Active Linux 7.3.0 series (Product 38)

Applied in order on top of PS4 Linux `7.3.0` base commit
`d43da64c7ce678a14384409d1625556551df93d1` with config
[ps4-mainline-7.3.config](../../device/sony/ps4/kernel/ps4-mainline-7.3.config)
(built with Android clang `r596125`, `ARCH=x86_64 LLVM=1 LLVM_IAS=1`):

1. [android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch](android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch):
   Set `.atomic_create_state = drm_atomic_helper_bridge_create_state` in
   `ps4_bridge_funcs` to fix a NULL instruction-fetch Oops in `drm_bridge_attach()`.
2. [android-mainline-7.3.0-ps4-7.3.4-backports.patch](android-mainline-7.3.0-ps4-7.3.4-backports.patch):
   Backport `linux-ps4-7.3.4` AMDGPU/CIK/SDMA/GFX7 fixes for Liverpool/Gladius.
3. [android-mainline-7.3.0-ps4-hdmi-iec958-unmute.patch](android-mainline-7.3.0-ps4-hdmi-iec958-unmute.patch):
   Ensure HDA ATI HDMI (`1002:9921`) unmutes IEC958 digital output (`AC_DIG1_ENABLE`)
   and handles PS4 ELD/stream setup cleanly.
4. [android-mainline-7.3.0-ps4-samu-jailstation.patch](android-mainline-7.3.0-ps4-samu-jailstation.patch):
   Port PS4 SAMU + JailStation CCP (`samu_ccp`, `samu_dm`, `samu_eap`, `samu_xts`).
5. [android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch](android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch):
   Skip redundant `dce_v8_0_encoder_dpms(ON)` once `ps4_bridge` is live, pulse
   MN864729 `TSRST_FIFOSRST | TSRST_VIFSRST` + `UPDCTRL` on VSYNC after
   `ps4_bridge_retrain_dp()` (eliminating the 1-line `y=0` wrap), expose HDMI
   hotplug state via `EXTCON_DISP_HDMI` (`CONFIG_EXTCON=y`) for Android's
   `WiredAccessoryManager`, and calibrate Liverpool's `DENTIST` effective audio
   DTO VCO (`3,192,374 kHz`) to lock HDA DMA to exact wallclock rate.

All five checksums are locked in [reproduce/product38/patches.sha256](../../reproduce/product38/patches.sha256)
and verified by `python3 -B reproduce/check.py`.

## Patch 6 (in the `#18` prebuilt, not yet validated on hardware)

6. [android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch](android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch):
   Set `EXTCON_DISP_HDMI` after every successful `ps4_bridge` enable instead of
   only in the MN864729 branch, so Aeolia (MN86471A) reports an HDMI sink and
   Android routes audio to the TV. Applies on top of patch 5. Included in prebuilt `#18`; the validated
   Product 38 kernel `#17` has patches 1-5 only.

The original PS4 (Aeolia) also needs `initcall_blacklist=mwifiex_sdio_init` on the
kernel command line (set in `device/sony/ps4/BoardConfig.mk`): the built-in
`mwifiex_sdio` initialization holds `rtnl_lock` and blocks netd's one-shot
setup, so Android never finishes booting. Wired Ethernet still works.

## Historical ACK 6.18.21 series (Products 35–37)

Used by the historical [Product 35–37 replay](../../reproduce/product35/README.md)
on ACK 6.18.21 base `3938c8d97142d5cf31543aa96f864a2cf832dda0`:

- [ack-6.18.21-ps4-iommu-force-isolation.patch](ack-6.18.21-ps4-iommu-force-isolation.patch)
- [ack-6.18.21-ps4-baikal-iommu-detect-candidate.patch](ack-6.18.21-ps4-baikal-iommu-detect-candidate.patch)
- [ack-6.18.21-ps4-desktop-suspend.patch](ack-6.18.21-ps4-desktop-suspend.patch)
- [ack-6.18.21-ps4-no-samu.patch](ack-6.18.21-ps4-no-samu.patch)
- Diagnostic patches under `diagnostic/`:
  `ack-6.18.21-netconsole-before-amdgpu.patch`,
  `ack-6.18.21-ps4-flip-latch.patch`, and
  `ack-6.18.21-ps4-scanout-sample.patch`.
