# PS4 kernel patches

## Active Linux 7.3.0 series (Product 38)

Applied in order on top of PS4 Linux `7.3.0` base commit
`d43da64c7ce678a14384409d1625556551df93d1` with config
[ps4-mainline-7.3.config](../../device/sony/ps4/kernel/ps4-mainline-7.3.config)
(built with Android clang `r547379`, `ARCH=x86_64 LLVM=1 LLVM_IAS=1`):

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

The series is locked in [reproduce/product38/patches.sha256](../../reproduce/product38/patches.sha256)
and verified by `python3 -B reproduce/check.py`.

## Patches 6-9 (prebuilt `#19`)

Prebuilt `#19` applied patches 1-9. Patch 6 first shipped in `#18`,
which booted on the original PS4 (CUH-1115A, Aeolia) with HDMI audio. Patches 7-9
were new in `#19`.

6. [android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch](android-mainline-7.3.0-ps4-bridge-aeolia-extcon-hdmi.patch):
   Set `EXTCON_DISP_HDMI` after every successful `ps4_bridge` enable instead of
   only in the MN864729 branch, so Aeolia (MN86471A) reports an HDMI sink and
   Android routes audio to the TV. Applies on top of patch 5.
7. [android-mainline-7.3.0-ps4-sky2-aeolia-phy-irq.patch](android-mainline-7.3.0-ps4-sky2-aeolia-phy-irq.patch):
   On Aeolia the sky2 GbE PHY interrupt stays asserted with nothing pending, so
   `sky2_intr`/`sky2_phy_intr` ran about 3,700 times a second and cost close to
   one CPU in softirq (input and UI stalls). Keep the PHY interrupt masked on
   Aeolia and follow the link from the one-second watchdog.
8. [android-mainline-7.3.0-ps4-xhci-debugfs-bar-names.patch](android-mainline-7.3.0-ps4-xhci-debugfs-bar-names.patch):
   Name the BAR2 and BAR4 xHCI controllers' debugfs directories by BAR on all
   three southbridges, so Aeolia's second and third controllers no longer fail
   with "debugfs: ... already exists".
9. [android-mainline-7.3.0-ps4-trng-early-register.patch](android-mainline-7.3.0-ps4-trng-early-register.patch):
   Register `ps4-trng` as soon as SAMU answers (about 5 s) instead of after a
   fixed 30 s delay, so Android's `prng_seeder` finds the hardware RNG at
   early-init. A real SAMU failure is retried at most five times.

## Patches 10-14 (reboot by kexec)

A PS4 hardware reset only returns to the PS4 system software, so Android
reboots by kexec into the kernel ps4-abl loads during shutdown
([reboot path](../../docs/BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux)).
Both need `CONFIG_KEXEC_FILE=y`.

10. [android-mainline-7.3.0-ps4-kexec-restart.patch](android-mainline-7.3.0-ps4-kexec-restart.patch)
    (`#20`): on a PS4, `RESTART` and `RESTART2` execute the loaded kernel with
    `kernel_kexec()`; without one they reset into the PS4 system and say so.
    Booted on the original PS4; its restart executed the loaded kernel, which
    then powered the console off.
11. [android-mainline-7.3.0-ps4-kexec-handoff.patch](android-mainline-7.3.0-ps4-kexec-handoff.patch)
    (`#21`): hand the hardware over as the PS4 kexec payload does: no amdgpu
    suspend in its shutdown hook, Aeolia MSIs off, GPU command processors
    halted and soft-reset just before the jump, and the LED set to blue and
    white together as a progress marker. `#21` booted Android on the original
    PS4; the jump itself is not yet tested. Baikal's MSIs are not handled yet.
12. [android-mainline-7.3.0-ps4-restart-no-reset.patch](android-mainline-7.3.0-ps4-restart-no-reset.patch)
    (`#22`): a PS4 restart never falls back to a hardware reset, which would
    leave Android for the PS4 system. Without a loaded kernel, or if kexec
    fails, the kernel prints `ps4: restart: STOP: ...` and halts.
13. [android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch](android-mainline-7.3.0-ps4-kexec-baikal-and-quiesce.patch)
    (`#23`): adds `baikal_shutdown()` in `drivers/ps4/sb-baikal.c` to disable
    PCI MSI/MSI-X and clear bus mastering across all eight Baikal southbridge
    functions during `kexec_in_progress`, matching Aeolia's kexec quiescing for
    PS4 Slim (CUH-2215B), and logs the active GPU PCI ID in
    `arch/x86/platform/ps4/kexec.c`. Booted Android 17 on CUH-1115A; live
    `adb reboot bootloader` passed `ps4-abl-kexec` AVB verification and
    `kexec_file_load`, then powered off after `Synchronizing SCSI cache`,
    leading directly to patch 14.
14. [android-mainline-7.3.0-ps4-kexec-reliability.patch](android-mainline-7.3.0-ps4-kexec-reliability.patch)
    (`#24`): hardens the Linux→Linux kexec handoff for both Aeolia and Baikal:
    (1) caps `kexec_file_load` bzImage64 segments (`purgatory`, `boot_params`,
    `kernel`, `initrd`) strictly inside the proven `< 0x7efe8000` PS4 low-RAM
    window instead of above 4 GiB high GDDR5; (2) halts GPU IH ring DMA,
    RLC/CP/MEC/SDMA, `CP_INT_CNTL_RING0`, and soft-resets `GRBM_SOFT_RESET`
    (`0x30005`) + `SRBM_SOFT_RESET` (`0x00100140`) inside
    `amdgpu_pci_shutdown()` before `disable_iommus()`; (3) preserves PCI Bus
    Master on root/IOMMU (`00:00.*`), GPU/audio (`00:01.*`), and southbridge
    PCIe glue & DDR3/SPM (`00:14.4`, `00:14.6`) during `pci_device_shutdown()`
    and calls `pci_set_master()` in `aeolia_probe()` / `baikal_probe()`;
    (4) keeps `sky2` out of `PCI_D3hot` / `sky2_power_aux()` while cleanly
    closing netdevs and masking `B0_IMSK`; (5) stops Aeolia/Baikal HPET timers
    without `hpet_disable()` re-enabling `HPET_CFG_ENABLE`; and (6) polls and
    drains Syscon's reply in `ps4sb_icc_led_atomic()` + `ps4sb_icc_init()` with
    a 250 ms blue+white LED checkpoint before `relocate_kernel()`. Boot-validated
    on PS4 Fat (`CUH-1115A`); live kexec transition testing on `#24` and PS4
    Slim (`CUH-2215B`) validation remain open.
15. [android-mainline-7.3.0-ps4-kexec-and-dce8-polish.patch](android-mainline-7.3.0-ps4-kexec-and-dce8-polish.patch)
    (`#28`): refines kexec shutdown quiescing across `sky2`, `pci-driver`,
    `xhci-aeolia`, `amdgpu_drv`, and `arch/x86/platform/ps4/kexec.c`, and
    demotes per-frame `PS4 DCE8 deferred pending flip` / `latched on ...`
    page-flip IRQ messages in `dce_v8_0.c` from `pr_info` to `pr_debug` so
    netconsole UDP traffic does not fire inside the GPU flip IRQ handler during
    gameplay. Boot-validated on PS4 Fat (`CUH-1115A`) on slot `_b` via live
    A/B OTA from Internet Archive.

## Patches 16–21 for kernel `#39`

These also need [the module config](../../device/sony/ps4/kernel/ps4-r5-wifi.config),
which builds the Marvell driver as modules that Android loads after it has started.
[The Wi-Fi bring-up guide](../../docs/WIFI-BRINGUP.md) has the evidence and the
open hardware checks.

16. [android-mainline-7.3.0-ps4-r5-wifi.patch](android-mainline-7.3.0-ps4-r5-wifi.patch)
    (`#33`): keep `wlan0` as the Marvell interface name, create no uAP or P2P
    interfaces unasked, and limit the SD8897 common function (`02df:912c`) to
    150 MHz. Replaces `initcall_blacklist=mwifiex_sdio_init`, which kernel `#28`
    needed on the original PS4.
17. [android-mainline-7.3.0-ps4-mt76x8-regulatory-deadlock.patch](android-mainline-7.3.0-ps4-mt76x8-regulatory-deadlock.patch)
    (`#35`, `#36`): stop the built-in MediaTek driver from locking up all
    networking on a country change. The first of its two parts is offline-ant's
    patch 0009 from linux-ps4-starwberry. Fault and fix reproduced in QEMU; on
    the original PS4, `#35` started with working Ethernet.
18. [android-mainline-7.3.0-ps4-wlan-power-cycle.patch](android-mainline-7.3.0-ps4-wlan-power-cycle.patch)
    (`#35`, `#36`): turn the Bluetooth/WLAN chip off and on at every start, so
    the Wi-Fi card is also found after a restart by kexec. On the original PS4,
    `#35` found it after a cold start and after one restart from Android. QEMU
    has no such chip.

19. [android-mainline-7.3.0-ps4-mwifiex-scan-boottime.patch](android-mainline-7.3.0-ps4-mwifiex-scan-boottime.patch)
    Report scan time using the host boot clock so access point restarts do not make networks appear stale.

20. [android-mainline-7.3.0-ps4-kexec-bus-master.patch](android-mainline-7.3.0-ps4-kexec-bus-master.patch)
    Keep bus mastering enabled for northbridge functions and ACPI/ICC during the PS4 kexec handoff.

21. [android-mainline-7.3.0-ps4-silent-splash.patch](android-mainline-7.3.0-ps4-silent-splash.patch)
    Use `ps4_silent_hdmi` to suppress framebuffer console text and cursor updates from takeover. Draw the 1920×1080 splash on normal boots.
    Notify DRM of the full framebuffer change so a shadow buffer reaches
    the display even with fbcon muted. Netconsole remains active.

22. [android-mainline-7.3.0-ps4-restart-from-kernel.patch](android-mainline-7.3.0-ps4-restart-from-kernel.patch)
    Send restarts the kernel starts itself, such as dm-verity's on corruption, through the kexec path. With no kernel loaded they halt instead of resetting into the PS4 system.
23. [android-mainline-7.3.0-ps4-kexec-sdio-wlan.patch](android-mainline-7.3.0-ps4-kexec-sdio-wlan.patch)
    Wire `.shutdown` on `mwifiex_sdio` and `btmrvl_sdio`, reset `sdhci-pci` on PS4 `kexec_in_progress`, and power off BT/WLAN via ICC (`off = 2`) before disabling southbridge MSIs.
24. [android-mainline-7.3.0-ps4-kexec-sky2-no-carrier.patch](android-mainline-7.3.0-ps4-kexec-sky2-no-carrier.patch)
    Close `sky2` cleanly during Aeolia kexec when `eth0` has no carrier (`carrier=0`), stopping `netconsole` and TX/RX DMA instead of leaving a carrier-off TX ring open across the jump.
25. [android-mainline-7.3.0-ps4-mts-baikal-kexec-rx-storm.patch](android-mainline-7.3.0-ps4-mts-baikal-kexec-rx-storm.patch)
    (`#44`): add `.shutdown = mts_shutdown` to Baikal GbE (`mts`), stop stale DMA and mask interrupts in `mts_probe()`, `mts_init_hw()`, and `mts_stop()`, and rebuild/mask zero-progress `MTS_ISR_RX_EMPTY` stalls in `mts_poll()` so kexec never leaves Baikal `eth0` desynced or storming CPU0 at ~145k IRQs/sec.
26. [android-mainline-7.3.0-ps4-restart-to-orbis.patch](android-mainline-7.3.0-ps4-restart-to-orbis.patch)
    An explicit `orbis` restart resets the hardware and returns to Orbis OS. Every other restart uses kexec.
27. [android-mainline-7.3.0-ps4-gladius-shader-power-up.patch](android-mainline-7.3.0-ps4-gladius-shader-power-up.patch)
    PS4 Pro: power up the shader units that Orbis leaves off, and keep the TCP steering that Orbis programmed.
28. [android-mainline-7.3.0-ps4-gladius-dp-pixel-clock.patch](android-mainline-7.3.0-ps4-gladius-dp-pixel-clock.patch)
    PS4 Pro: program the DP pixel clock for the real DPREFCLK. ATOMBIOS assumes a clock 0.24% higher.
29. [android-mainline-7.3.0-ps4-gladius-dp-vid-n.patch](android-mainline-7.3.0-ps4-gladius-dp-vid-n.patch)
    PS4 Pro: measure the DP Mvid/Nvid ratio over `0x80000` link symbols instead of `0x8000`. This cures the 4K picture that settled 384 px to the left.
30. [android-mainline-7.3.0-ps4-kexec-ahci-ports.patch](android-mainline-7.3.0-ps4-kexec-ahci-ports.patch)
    Stop the AHCI ports that share the xHCI PCI function at shutdown. Present in one working restart on the PS4 Pro; no fault has been traced to its absence.
31. [android-mainline-7.3.0-ps4-kexec-display-idle.patch](android-mainline-7.3.0-ps4-kexec-display-idle.patch)
    Before a kexec, wait for a running mode set and block new ones. Tested in five normal restarts in a row on the PS4 Pro.
32. [android-mainline-7.3.0-ps4-high-res-timers.patch](android-mainline-7.3.0-ps4-high-res-timers.patch)
    Trust the TSC on every PS4, not only on Baikal. Without a second clock source to compare with, Linux kept the TSC out of high-resolution mode and every sleep was rounded to 4 ms steps. On the PS4 Pro a 1 ms sleep went from 3.9 ms to 1.07 ms. Not tested on the PS4 Fat.
33. [android-mainline-7.3.0-ps4-ddr3-block-device.patch](android-mainline-7.3.0-ps4-ddr3-block-device.patch)
    PS4 Pro only: expose the 1 GB of DDR3 on the southbridge as `/dev/block/ps4ddr3`. Off until it is enabled; a failed self-test or any transfer error stops it. All 1024 MiB passed a full data check and three 500 MB swap rounds (863 MB/s write, 968 MB/s read).
34. [android-mainline-7.3.0-ps4-kexec-gpu-interrupts.patch](android-mainline-7.3.0-ps4-kexec-gpu-interrupts.patch)
    Before a kexec, switch the GPU's interrupts off before its interrupt ring. A PS4 Pro hung between the two. The restart power-off of the Pro had another cause, see patch 36.

35. [android-mainline-7.3.0-mwifiex-failed-init.patch](android-mainline-7.3.0-mwifiex-failed-init.patch)
    Keep the console running when the Wi-Fi chip does not answer its first command. Wi-Fi is still missing after such a start. Changes the Wi-Fi modules too.
36. [android-mainline-7.3.0-ps4-kexec-keep-bus-master.patch](android-mainline-7.3.0-ps4-kexec-keep-bus-master.patch)
    Fat and Pro: leave bus mastering on for every device at a restart; the Slim keeps the list from `#39`. The Pro passed ten restarts out of ten with `#82`. A Fat switched off on the way to the bootloader with `#87` and passed 13 out of 13 with `#89`, menus included. See the [restart audit](../../docs/RESTART-AUDIT.md).
37. [android-mainline-7.3.0-ps4-splash-normal-boot-only.patch](android-mainline-7.3.0-ps4-splash-normal-boot-only.patch)
    Draw the boot splash only on a normal Android start, so it no longer covers recovery and the bootloader menu.
38. [android-mainline-7.3.0-ps4-kexec-gladius-compute-reset.patch](android-mainline-7.3.0-ps4-kexec-gladius-compute-reset.patch)
    PS4 Pro: also reset the GPU's compute front end before a restart.
39. [android-mainline-7.3.0-ps4-menu-1080p.patch](android-mainline-7.3.0-ps4-menu-1080p.patch)
    Recovery, fastbootd, rescue and the bootloader menu use 1080p; Android keeps 4K on the Pro. Seen on all three consoles.
40. [android-mainline-7.3.0-ps4-gladius-ring-retry.patch](android-mainline-7.3.0-ps4-gladius-ring-retry.patch)
    PS4 Pro: test a GPU queue that did not answer up to two more times. Needed in 3 of 7 menu starts; the second test passed each time.
41. [android-mainline-7.3.0-ps4-vbstate-warning.patch](android-mainline-7.3.0-ps4-vbstate-warning.patch)
    Show yellow and orange Verified Boot states on the start picture. Not seen on a console yet.
42. [android-mainline-7.3.0-ps4-aeolia-hdmi-events.patch](android-mainline-7.3.0-ps4-aeolia-hdmi-events.patch)
    Fat: ask the power controller for HDMI cable messages, as on the Slim and the Pro. On a CUH-1115A the messages arrive in the same format.
43. [android-mainline-7.3.0-ps4-hdmi-replug-modeset.patch](android-mainline-7.3.0-ps4-hdmi-replug-modeset.patch)
    Set the HDMI chip up completely after a replug, also when the mode is the same as before. On a Fat the picture was back 0.25 s after the plug. Not tested on the Slim and the Pro; in recovery and the other menus a replug still leaves the screen black.
44. [android-mainline-7.3.0-ps4-gpu-readout.patch](android-mainline-7.3.0-ps4-gpu-readout.patch)
    Report the GPU load in `gpu_busy_percent` and the clock in `pp_dpm_sclk`, where monitoring tools look for them. On a Fat: 800 MHz, 0% at rest, 17% while menus were drawn. The Pro reports the load only. Not tested on the Slim and the Pro.

### Outside the default series

- [android-mainline-7.3.0-ps4-bt-bonds.patch](android-mainline-7.3.0-ps4-bt-bonds.patch)
  Offers the DualShock 4 pairings that the loader read from the PS4 system
  software once to `ps4-bt-bonds`. Compiled, not tested on a console.
- [android-mainline-7.3.0-ps4-gladius-fresh-queue.patch](android-mainline-7.3.0-ps4-gladius-fresh-queue.patch)
  Starts fresh Gladius queues. Only in the withdrawn test kernel `#67`, which
  did not bring Android back. Kept for reference.
- [android-mainline-7.3.0-ps4-slim-4k.patch](android-mainline-7.3.0-ps4-slim-4k.patch)
  Offers 4K on the Slim if its internal link is fast enough. Applies on top of the
  default series. Compiled as test kernel `#98`, never started.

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
