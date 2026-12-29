# Marvell Wi-Fi bring-up

R5 (`ps4.r5.20261227`, kernel `#33`) is the raw-flash test image that loads the
Marvell driver after Android starts. It booted on the original PS4 (CUH-1115A)
on December 28, 2026, but its network failed because of two kernel faults.
Kernels `#35` and `#36` fix both. With `#35`, Ethernet works on that console and
the Wi-Fi card comes up after a cold start and after a restart from Android. Two
more faults, in Android, then kept Wi-Fi from working. With both fixes added by
hand, the Aeolia console connected to a 2.4 GHz WPA2 network. With Ethernet
unplugged, all 68 internet pings succeeded. One of two warm restarts powered
off the console. Kernel #39 needs a clean hardware test with the packaged
Wi-Fi module, including reconnection after a router restart.

## Two kernel faults (December 28, 2026)

### Networking locks up

The built-in MediaTek driver registered two Wi-Fi devices on every console,
even without a MediaTek chip. When mwifiex found the Marvell card it asked for
the country's radio rules. cfg80211 then called the MediaTek driver's
`mtk_reg_notify()` while holding the kernel's network lock (RTNL), and
`wiphy_apply_custom_regulatory()` took the same lock again. From then on, every
network request waited forever, so Ethernet failed too.

- **On the console:** R5's first start had no Ethernet or Wi-Fi. The
  blocked-task report at shutdown shows `reg_regdb_apply` → `mtk_reg_notify` →
  `wiphy_apply_custom_regulatory`, with seven tasks blocked.
- **In QEMU:** on the same kernel, `iw reg set DE` makes the next `ip link set`
  hang, with the same stack.
- **Fix:** [this patch](../patches/kernel/android-mainline-7.3.0-ps4-mt76x8-regulatory-deadlock.patch)
  registers the MediaTek devices only when a matching card is probed, and sets
  the channel flags without taking the lock. In QEMU nothing hangs any more. That
  also holds for a test kernel with only the locking change, where both
  MediaTek devices still exist.
- **On the console with `#35`:** Android finished starting in 41.5 s, Ethernet
  ran at 1 Gbit/s, `wlan0` appeared and no task was blocked.

The startup hang that led to `initcall_blacklist=mwifiex_sdio_init` on kernel
`#28` was probably the same fault. That is an inference, not a finding.

### The Wi-Fi card disappears after a restart

The PS4 payload turns the shared Bluetooth/WLAN chip off before it starts
Linux, and the kernel turns it back on. When Android restarts by kexec, nothing
turned the chip off. R5's second start was such a restart. It logged
`mmc0: error -84 whilst initialising SDIO card` and had no `wlan0`, while
Ethernet worked.

- **Fix:** [this patch](../patches/kernel/android-mainline-7.3.0-ps4-wlan-power-cycle.patch)
  turns the chip off, waits 500 ms and turns it on, at every start and on every
  southbridge. QEMU has no such chip, so only a console can test it.
- **On the console with `#35`:** a cold start and one restart from Android, where
  the fault was, both logged `icc: BT/WLAN power cycled` and found the card. A subsequent
  restart powered off the console before the next kernel could be checked.

### Kernels

| Build | Name | Use |
| --- | --- | --- |
| `#33` | `7.3.0-ps4-boot-test+` | R5 as packaged. Has both faults. |
| `#35` | `7.3.0-ps4-boot-test+` | `#33` with both fixes. Keeps the name, so R5's modules load. |
| `#36` | `7.3.0-mainline-ps4-boot-test+` | Earlier integration build. |
| `#37` | `7.3.0-mainline-ps4-boot-test+` | Scan timestamps and restored kexec PCI exceptions. |
| `#39` | `7.3.0-mainline-ps4-boot-test+` | Current prebuilt with silent HDMI and a 1080p splash. |

On December 28 only `boot_a` and `vbmeta_a` were replaced on the R5 test SSD, to
try `#35` without erasing it. Both read back correctly. A cold start and the
first restart from Android passed. A second restart powered off the console.

## Two Android faults (December 28, 2026)

These showed up on the original PS4 with kernel `#35`, once the kernel faults were
gone. Both fixes are in the image after R5.

### Wi-Fi doesn't switch on

mwifiex offers Wi-Fi Direct, but has no separate device for it. `wpa_supplicant`
then registers `wlan0` itself as the Wi-Fi Direct interface (`isP2pIface()`), so
Android gets no normal Wi-Fi interface and gives up. It also leaves `wlan0` in the
supplicant, so every later try fails too.

- **Fix:** [wpa_supplicant_overlay.conf](../device/sony/ps4/wifi/wpa_supplicant_overlay.conf)
  sets `p2p_disabled=1`, as AOSP's cuttlefish, dragonboard and yukawa devices do.
  The supplicant reads it on top of its own copy in `/data`, which an update
  never replaces.
- **On the console:** with that line added by hand, Wi-Fi switched on, and came
  back after being switched off and on.

### Scans find nothing

`Nl80211Utils.createWiphyFeatures()` uses the bit positions 29 and 30 as masks.
Other feature bits of the Marvell driver match them, so Android asks for scans
with a random MAC address, which this driver doesn't offer. The kernel refuses
each one with `EOPNOTSUPP`.

- **Fix:** [this patch](../patches/android17/wifi-nl80211-feature-bits.patch)
  tests the bits themselves.
- **On the console:** `iw` found networks while every Android scan failed. With
  the patched `com.android.wifi` module, Android listed nine networks and no scan
  failed.

## How the driver is loaded

The candidate starts from the kernel #28 series at platform commit
`e3a5051870b5caa17a90821784c49509129af5fb`. The base kernel SHA-256 is
`35d41ccc670c2e846ccb210896f046c524bf1e9990ae215ce8ab935e3ead7593`.
Kernel #32 has the interface naming changes, but its station setup still
runs under RTNL. It is excluded from this candidate.

The additional patch preserves the PS4 station interface name `wlan0`,
omits unsolicited default uAP/P2P interfaces, and limits the SD8897 common
function `02df:912c` to 150 MHz. The clock fix follows
[striker91n's MMC fixup](https://github.com/striker91n/ps4-linux-7.3/blob/main/drivers/mmc/core/quirks.h).
That clock fix applies to SD8897. It does not establish a fix for SD8797.

Both `CONFIG_MWIFIEX` and `CONFIG_MWIFIEX_SDIO` become modules.
The firmware and cfg80211 remain built into the same kernel.
`initcall_blacklist=mwifiex_sdio_init` must be absent from every boot path.
The two modules ship under `/vendor/lib/modules` with the Android-generated
dependency file. The boot-time module load list is empty. The module
blocklist prevents uevent-based autoload. The explicit
`vendor.ps4-wifi-driver` service loads the driver asynchronously on Android
init's `boot` event using vendor modprobe without `--use-blocklist`.
With the earlier `sys.boot_completed=1` trigger, WifiService tried to open
`wlan0` too soon. On an Aeolia cold boot the driver only started 41 seconds
in, then finished in 0.6 seconds. Verify cold boot and restart with Wi-Fi
already enabled. Confirm association without switching Wi-Fi off and on.

Delayed loading only moved the network lockup past Android startup. The kernel
retains hung-task reports after 60 seconds, including lock-blocker information.
Treat a service exit, a registered wiphy, and a usable station interface as
separate observations.

## Build inputs

Use PS4 Linux base commit `d43da64c7ce678a14384409d1625556551df93d1` in a
fresh source checkout. Apply the kernel entries from
[the patch manifest](../reproduce/product38/patches.sha256) in order.
Use [the mainline config](../device/sony/ps4/kernel/ps4-mainline-7.3.config)
as the starting .config. Set `CONFIG_EXTRA_FIRMWARE_DIR` to your local firmware
directory. Verify the resolved values against [the R5 fragment](../device/sony/ps4/kernel/ps4-r5-wifi.config)
after `olddefconfig`. The mainline config already selects modules.
Set `KBUILD_BUILD_VERSION=39` and strip debug sections with
`llvm-strip --strip-debug` on the copies of both modules intended for packaging.

Use Android Clang 20, release `r547379`, with `ARCH=x86_64 LLVM=1
LLVM_IAS=1`. Firmware comes from the configured `CONFIG_EXTRA_FIRMWARE_DIR`
and includes `mrvl/sd8797_uapsta.bin` and `mrvl/sd8897_uapsta.bin`.
Validate configuration with `tools/kernel/check_fragments.py` before
building both `bzImage` and `modules` in the same Kbuild invocation.
Build `#39` uses build user `ps4-builder`, build host `ps4-build`, and timestamp
`Mon Dec 28 12:00:00 UTC 2026`. The kernel and module hashes are in
[wifi-kernel.json](../device/sony/ps4/kernel/prebuilt-7.3/wifi-kernel.json).
R5's own `#33` used timestamp `Sun Dec 27 12:00:00 UTC 2026`; its `bzImage`
SHA-256 is `6037a9ef6d0e9fa0487b141b00bccaed86c44dcf93adc2ad2ecf2dd3829fa86c`.

The R5 patch also adds `drivers/gpu/drm/amd/amdgpu/ps4_bridge_link_policy.h`.
Patch 5 of the #28 series includes that header, but none of the 15 patches
creates it, so they do not build from a fresh checkout without the R5 patch.

Package only the matching kernel and both Marvell modules from that output.
`tools/kernel/check_wifi_modules.py` checks the recorded hashes, x86-64
ELF architecture, module dependency, and kernel release. Both the product
build and payload verifier invoke it. The payload verifier also compares
the installed and packed modules with the recorded input files.
This procedure has not established bit-for-bit reproducibility across hosts.

## Hardware acceptance

State A means the SSD is in the PC and the console is off. Use offline
inspection only. For State B, start netconsole before ADB and keep both
running together. First confirm that Android actually booted.

Read `/sys/bus/sdio/devices/*/uevent` from the console. The Wi-Fi function
IDs distinguish the two chips.

| Wi-Fi function | Chip |
| --- | --- |
| `02DF:9129` | Marvell 88W8797 |
| `02DF:912D` | Marvell 88W8897 |

The SD8897 common-function ID `02DF:912C` is the clock-fix target.
Do not infer radio hardware from the model name or the presence of a
MediaTek wiphy. A retained Aeolia log recorded a MediaTek P2P callback
crash when `iw` attempted interface creation with Marvell disabled.

Both faults came and went between starts, so test one cold start and at least
three restarts from Android. A fixed kernel prints
`icc: BT/WLAN power cycled`, then an `mmc0: new … SDIO card` line. `error -84`,
or no `mmc0: new` line, means the card was not found.

1. Match the running kernel and module build to the candidate manifest.
2. Verify Android boot completion, the absence of the initcall blacklist,
   and loading of both Marvell modules. Save the complete netconsole log.
3. Confirm `wlan0` belongs to the Marvell SDIO device. Confirm firmware
   initialization and collect any error or hung-task backtrace.
4. Through Android Settings, enable Wi-Fi, scan, connect, and obtain an
   address. Check DNS and data transfer with Ethernet unplugged.
5. Disable and re-enable Wi-Fi, verify reconnection, and repeat after an
   operator-authorized reboot. Record Bluetooth coexistence and stability.

Publish only sanitized findings. Keep raw logs, network names, addresses,
and device identifiers outside the public repository.
