# Restart audit (Android to Android)

[← Documentation Hub](README.md) · [Current Checkpoint](HANDOFF.md) · [Kernel patches](../patches/kernel/README.md)

An Android restart on a PS4 is a kexec: the running kernel shuts the hardware
down and starts the next one. On the PS4 Pro (Belize) this fails about as often
as it works. This page records what the source audit of January 1, 2027 found,
and how each change is tested. **The cause is not proven yet.** `#79` is the best
candidate so far.

## What is known

- No Pro kernel is proven good. `#50`, `#54`, `#58`, `#61`, `#72`, `#73` and
  `#74` each failed a restart, some after several good ones.
- Failures differ: powered off, hung with the light on, or started without a
  graphics device (`#65`, `#66`).
- The network log stops at the southbridge step even in good restarts. Its last
  line does not show where a failed restart stopped.
- `#59` to `#75` were built on kernels that had already failed. They are not a
  base for anything.
- The source used for those builds was not a clean `#58`. Six files differed:
  `amdgpu_drv.c`, `vce_gladius.c`, `vce_gladius.h`, `drm_file.c`,
  `mwifiex/sdio.c` and `drivers/ps4/Makefile`. Test kernels now start from the
  tree that [kernel.sh](../reproduce/product38/kernel.sh) assembles and checks
  (`6396de837674a87a787752dff29ed3d23823a4d0`).

## First suspect, ruled out: the GPU reset moved

`#76` put the reset back to the last step and failed its first restart, so the
order alone is not the cause.

The loader that starts Linux from the PS4 system stops the other processors
first and resets the GPU last. `kexec-handoff` did the same. One day later
`kexec-reliability` moved the reset into amdgpu's shutdown hook, where the other
processors and devices still run. It changed five more things at once, so none
of the six was tested alone. The header of `arch/x86/platform/ps4/kexec.c` still
describes the old order.

## Restart patches

"Seen on" names the console in the patch text. It is not a pass.

| Patch | What it changes | Seen on | Verdict |
| --- | --- | --- | --- |
| `kexec-restart` | A restart runs the kernel that `ps4-abl` loaded | – | Keep |
| `kexec-handoff` | GPU reset as the last step, southbridge interrupts off, light | Fat | Keep |
| `restart-no-reset` | Stops with a reason instead of a hardware reset | – | Keep |
| `kexec-baikal-and-quiesce` | Interrupts and bus mastering off on Baikal | Slim | Keep |
| `kexec-reliability` | Six changes, including the early GPU reset | Fat | Split; test the reset (`#76`) |
| `kexec-and-dce8-polish` | Network card stopped last, GPU interrupt line off | – | Keep |
| `wlan-power-cycle` | Wi-Fi chip off and on at each start | Fat | Keep |
| `kexec-bus-master` | Bus mastering stays on for the northbridge and ICC | Fat | Open; its text says not proven (`#79`, `#80`) |
| `restart-from-kernel` | Kernel-initiated restarts use kexec | – | Keep |
| `kexec-sdio-wlan` | Wi-Fi, Bluetooth and SD controller shut down, chip off | Fat | Keep |
| `kexec-sky2-no-carrier` | Network card closed when no cable is connected | Fat | Keep |
| `mts-baikal-kexec-rx-storm` | Slim network card stopped | Slim | Keep |
| `restart-to-orbis` | An explicit `orbis` request resets the hardware | Slim, Pro | Keep |
| `kexec-ahci-ports` | SATA ports behind the USB function stopped | – | Keep |
| `kexec-display-idle` | Waits for a running mode set | Pro | Keep |
| `kexec-gpu-interrupts` | GPU interrupts off before their ring | Pro | Keep |

Checked without finding a defect: the PS4's southbridge devices use unchanged
DMA addresses on Aeolia and Belize (`amd_iommu_def_domain_type()`), although the
log names the kernel-wide default, "Translated". `xhci-aeolia` shuts down every
controller and the SATA ports it shares.

## Fat code on the PS4 Pro

Belize is not Aeolia. Compared with the PS4's own kernel (described, not copied):

| Restart step | Same on both? |
| --- | --- |
| Southbridge interrupts off | Yes |
| Devices that keep bus mastering | No. The list was made for the Fat; on Belize, USB and SATA share one function. `#79` drops the list |
| Network card stop | Doubtful. Belize takes the Fat's path, and its own clock setup is missing in `sky2` |
| USB controller reset | No. Belize has extra steps that Aeolia does not have |

## Test kernels

Each is clean `#58` plus one change. A change that fails is taken out before the
next one goes in.

| Kernel | Change |
| --- | --- |
| `#76` | GPU halted and reset as the last step. **Failed restart 1** (January 1, 2027) |
| `#77` | Southbridge interrupts: stop new ones, mask, wait until idle, switch off |
| `#78` | No ICC command open or sent before the jump |
| `#79` | Bus mastering left on for every device. **6 of 6 worked** (January 1, 2027), 47 to 60 s for the five timed ones; the series was stopped by hand before 10 |
| `#80` | Bus mastering also cleared on the network card once it has stopped |

**Pass:** ten restarts in a row for a test kernel, thirty for a release. A fault
that hits one restart in ten still passes a series of ten about a third of the
time. A restart counts only with a new boot ID, the right kernel number,
`sys.boot_completed=1` and a render node in `/dev/dri`. Stop at the first
failure.

The Slim and the Fat run the same code and need the same series.

## Open for r5.5

- Android switched off only zram at shutdown, not the Pro's DDR3 swap.
  [init-ps4-ddr3-swapoff](../patches/android17/init-ps4-ddr3-swapoff.patch) adds it. Not
  tested on a console yet.
- If no kernel passes, a normal restart on the Pro restarts Android only and
  keeps the kernel. Android 17 has no userspace reboot any more, but
  `StatusBarManagerService.restart()` still restarts the framework. An installed
  update, recovery, fastbootd and the bootloader menu would then need a start
  from the PS4 system.

Every restart into Android, recovery, fastbootd or the bootloader uses the same
kernel path, so the change covers all of them. `adb reboot bootloader` worked
once with `#79`; recovery and fastbootd are not tested. Each slot needs its own
kernel with the change. A restart to the PS4 system is a hardware reset and is
not affected.

### Results on all three consoles (January 1 and 2, 2027)

| Console | Kernel | Result |
| --- | --- | --- |
| Pro | `#82` (bus mastering left on, Pro only) | 10 Android restarts out of 10 |
| Slim | `#87` | 3 Android restarts out of 3; recovery, fastbootd, rescue, bootloader and back |
| Fat | `#87` (still with the list) | 3 Android restarts out of 3, then the jump to the bootloader switched the console **off** |
| Fat | `#89` (bus mastering left on) | 13 out of 13: Android, recovery, fastbootd, rescue, three times the bootloader |

The Fat showed the same power-off as the Pro, so the release kernel leaves bus
mastering on for both. The Slim keeps the list: it has passed with it. The fault
was seen only once on the Fat, so a run of 30 on the Fat and the Pro is still
open.

One open point from the `#79` series: shortly after restart 5 the HDMI output
read as disconnected once. The TV had no picture during the restarts and showed
one again after restart 6.

## Starts from the PS4 system

Some starts on the Pro hung before Linux ran. The loader asked for one
contiguous block of about 19 MB below 2 GB, and a memory test on the console
found 1 MB and 4 MB blocks there but none of 19 MB. The loader now reads the
kernel and the ramdisk into blocks of at most 4 MB and joins them after the PS4
system has stopped. If memory is missing, it stops with a message and the PS4
keeps running. Three starts out of three worked on a Pro with firmware 13.52.
Other consoles and firmware versions are only covered by an emulator test.
