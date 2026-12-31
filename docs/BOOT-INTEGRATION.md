# PS4 kernel and Android boot integration

See the [current hardware checkpoint](HANDOFF.md) for the tested image and
[replay guide](../reproduce/README.md) for the active build procedure.
The investigations below retain their original build context.

Kernel qualification and Android image packaging have independent checks. The initial 15 December review used the local Android 17 r1 manifest, Cuttlefish configuration and pinned BOOT28 sources. See the [current gate status](#current-gate-status) for the 18 December boot diagnosis and image correction, and the [handoff](HANDOFF.md) for the next physical boot check.

## Current facts

| Area | Verified state | Integration consequence |
| --- | --- | --- |
| Canonical product (Product 38) | Product 38 uses Linux `7.3.0-ps4-boot-test+` (`#19`, SHA-256 `937269de30b1a3e5b37f277fa3d84c13944ee620720603962a2b9330d34c823e`), v4 boot containers, a 32 MiB kernel-less v4 `recovery`, 14 GiB `super`, 64 MiB `metadata`, 32 GiB installed ext4 `userdata`, `zram0` LZ4 swap (`50%`), AVB (`Flags: 0`), and SELinux `Enforcing`. ACK 6.18.21 remains supported for historical Product 35–37 replays. | Recheck every build against the loader FAT files (`EFI-SYSTEM` `/bzImage` + `bootargs.txt`), both copies of `fstab.android-desktop`, `init.android-desktop.rc`, and AVB descriptors (`vbmeta_a`). |
| Linux 7.3.0 kernel series | Base commit `d43da64c7ce678a14384409d1625556551df93d1` + 13 ordered patches in `patches/kernel/` (`atomic_create_state`, 7.3.4 GPU backports, HDMI IEC958 unmute, SAMU/JailStation CCP, MN864729 HDMI line-0 VSYNC resync, Aeolia HDMI extcon, Aeolia sky2 PHY interrupt, xHCI debugfs names, early `ps4-trng`, kexec restart, kexec hand-off, no reset fallback, Baikal southbridge kexec quiesce). Full `.config` is pinned in `device/sony/ps4/kernel/ps4-mainline-7.3.config` with AMD KVM + `vsock` (`ps4-mainline-virt.config`). | `#13`-`#17` were boot-validated on PS4 Slim (Baikal) with SAMU, HDMI audio, Digitalis ARM64, and `crosvm`; `#18` (patch 6) booted on the original PS4 (Aeolia) with HDMI audio; `#20` (patches 1-10, `CONFIG_KEXEC_FILE=y`) booted Android and recovery on the original PS4 on December 25; `#21` (patch 11) and `#22` (patch 12) booted Android there; `#23` (patch 13, Baikal kexec quiesce) is built, pending physical hardware test. See the [prebuilt README](../device/sony/ps4/kernel/prebuilt-7.3/README.md) for the compiler. |
| Bootloader (from December 24) | The nexHEN ELF payload carries [ps4-abl](#bootloader-ps4-abl), which boots `boot` + `init_boot` (or `recovery`) from the active A/B slot after AVB verification. It does not read `EFI-SYSTEM`. | ps4-abl computes `androidboot.vbmeta.*` and `verifiedbootstate` itself; `bootargs.txt` no longer feeds the boot. The kernel command line comes from `boot.img` (`BoardConfig.mk`). |
| Earlier SSD boot files and loader | Before ps4-abl, the payload booted loose `/bzImage`, initramfs, and `bootargs.txt` from `EFI-SYSTEM` (partition 12) and ran both ACK 6.18.21 and Linux 7.3.0. | Applies to builds before December 24 only. Those builds must update `EFI-SYSTEM/bzImage` and `bootargs.txt`'s `androidboot.vbmeta.digest` + `androidboot.vbmeta.size` together with `super` and `vbmeta_a`. |
| Ruby + OpenBook Desktop | Product 38 fuses OpenBook desktop overlays/aconfig/camera/AVF (`device/sony/ps4/desktop/`) with Ruby 17068098 signed APKs (`SetupWizard`, `Login`, `SetupWizardDesktop`, `NexusLauncherRelease`, GMS, Play Store, Chrome) and `vendor.google.libraries.desktop.serviceability.jar`. | Ruby inputs are SHA-256 verified at stage time (this repository is public; Ruby and proprietary assets are permitted, with only personal data and private signing keys excluded from Git). Clean-boot Setup Wizard (`config_isMainUserPermanentAdmin=true`), `knownSigner` Login, `DragEvent.getInputSource()`, and full `IDesktopMode` 13–20 remapping are included in Product 38. |
| Older Ruby bundle | The legacy candidate016 image lock is separate from recovery build 17068098; its recorded image hashes must not be applied to the newer files. | Never mix assets or hashes between releases. |
| AOSP image mechanics | Product 38 builds `ps4_android-cp2a-eng` (`CP2A.260605.016`) using `OUT_DIR=out-ps4` bind-mounted to NVMe storage, relative `PS4_ADB_KEYS=vendor/sony/ps4/adb_keys` (outside Git), and `m -j2` whenever `framework`/`metalava` runs. | Preserves SELinux `Enforcing`, `ro.adb.secure=1`, AVB `Flags: 0`, and `dm-verity`. |

## Bootloader: ps4-abl

ps4-abl is the project's own Android bootloader. It runs inside the nexHEN ELF
payload while Orbis still owns the hardware, so it needs no display, USB or
storage drivers of its own; the first pixel it hands over belongs to the
Android kernel. It is built with the payload, outside AOSP. It follows the
AOSP bootloader contracts; it is not UEFI, GBL or EDK II.

**Boot flow**

1. Find the Android SSD: the first `/dev/daN` (never `da0`) whose GPT has
   `boot_a` and `vbmeta_a`. Otherwise stop and list every disk seen and why it
   was rejected.
2. Prove `misc` is writable (rewrite and read back its first sector), or stop.
3. Read `misc`: the bootloader message (BCB) and `bootloader_control` (A/B).
   - `bootonce-bootloader` (`adb reboot bootloader`): clear it, then bootloader mode.
   - `boot-recovery` (`adb reboot recovery`): boot recovery.
   - `boot-recovery` + `--fastboot` (`adb reboot fastboot`): boot recovery, which starts fastbootd.
   - Otherwise the active slot, using AOSP's priority / tries / successful rules.
4. Verify with AVB (unmodified AOSP `libavb`): `vbmeta`, then `boot`, `init_boot`
   or `recovery`. Locked: only the embedded key, and a failure marks the slot
   unbootable and tries the other slot, then recovery. Unlocked: the boot goes
   ahead with `verifiedbootstate=orange`.
5. Assemble and kexec: the kernel from `boot` (recovery has none), the ramdisk
   from `init_boot` or `recovery`, and a bootconfig trailer with
   `androidboot.slot_suffix`, `force_normal_boot`, `verifiedbootstate`,
   `vbmeta.*`, `bootloader=ps4-abl` and the `androidboot.ps4.*` model facts.
   Recovery also gets `ip=<console IPv4>::0.0.0.0:<mask>::eth0:off` so adbd and
   fastbootd are reachable at the same address.

The payload has no fallback boot path: if ps4-abl cannot boot, the payload
stops and the PS4 notification says why.

**Bootloader mode** serves fastboot over TCP on port 5554
(`fastboot -s tcp:<console ip>`): `getvar`, `download`, `flash` (raw and
sparse), `erase`, `set_active`, `flashing lock|unlock` (confirmed on the
controller; a lock change wipes `userdata` through recovery), `oem` commands
(unlocked only), and the `reboot` variants. A locked device refuses every
write. A notification menu (Start, Restart bootloader, Recovery mode, Fastboot,
Switch active slot, Exit to the PS4 system) shows the fastboot address.
Controller input is not used: loading `libScePad` with `dlopen` from the
payload never returns on 9.00, so bootloader mode is driven by fastboot alone.
Without a controller, `flashing unlock` is refused (nobody can confirm at the
console). Use the bootloader mode of Android (`adb reboot bootloader`), which
accepts a controller or a USB keyboard.

## Reboot: ps4-abl on Linux

A PS4 hardware reset only ever returns to the PS4 system software, so an
Android reboot cannot reach a bootloader through the hardware. ps4-abl
therefore also runs on Linux, as `ps4-abl-kexec`:

1. Every reboot request (Android's `adb reboot [recovery|bootloader|fastboot]`,
   recovery's menu, fastbootd's `reboot*` commands) reaches init as
   `sys.powerctl`; init writes the request to `misc` and runs its `shutdown`
   trigger.
2. `ps4-abl-kexec.rc` (Android, `/system_ext/bin`) and
   `ps4-abl-kexec-recovery.rc` (recovery and fastbootd, `/system/bin` in the
   recovery image) run `ps4-abl-kexec ${sys.shutdown.requested:-1}` from that
   trigger. init keeps no property with the `sys.powerctl` command, and it
   refuses an empty `:-` default for an unset property (`adb reboot` leaves
   it unset), so the default is `1` (reboot). Only a framework power-off
   (`sys.shutdown.requested=0...`) loads nothing.
3. It makes the payload's decision (`misc` -> slot -> AVB with the same key),
   loads the chosen kernel, ramdisk and bootconfig with `kexec_file_load`,
   and carries the payload's facts and development netconsole along.
   `bootonce-bootloader` clears the BCB and kexecs the recovery kernel +
   ramdisk with `androidboot.ps4.bootloader_mode=1`, where `init.recovery.ps4.rc`
   starts `ps4-abl-bootloader --via-init` (genuine Linux-hosted OEM bootloader
   UI over `/dev/fb0` + USB keyboard/DualShock input + TCP 5554 Fastboot
   reporting `is-userspace=no`). `boot-recovery --fastboot` enters upstream
   userspace FastbootD (`is-userspace=yes`), and `boot-rescue` enters Android
   Rescue Mode. See [OTA-AND-BOOTLOADER.md](OTA-AND-BOOTLOADER.md) for the full
   4×4 transition matrix and A/B OTA architecture. A failure goes to the kernel
   log and netconsole. [HDMI stays silent](../BUILDING.md#kernel-messages-on-the-tv).
4. At the restart the kernel executes that kernel instead of resetting
   (`ps4: restart: executing the kernel ps4-abl loaded`, kernel patch 10).
   It never resets the hardware (patch 12): with nothing loaded, or if
   kexec fails, it prints `ps4: restart: STOP: ...` and halts. Patch 11
   hands the hardware over as the payload does (no amdgpu suspend, Aeolia
   MSIs off, GPU halted and soft-reset) and sets the LED to blue and white
   together just before the jump; patch 13 (`#23`) adds matching Baikal
   southbridge MSI/bus-master shutdown for PS4 Slim.
   Restarts the kernel starts itself take the same path (patch 22).
5. While the running slot is unproven, `ps4-abl-kexec --fallback` (`post-fs`)
   keeps the other slot's kernel loaded. A restart that no shutdown precedes,
   such as dm-verity's on corruption, then returns to the previous system.
   `--unload` drops it at `sys.boot_completed=1`. A proven slot loads nothing,
   because userdata may be newer than the other slot: the kernel halts there.
6. At `post-fs-data`, `ps4-abl-kexec.rc` runs AOSP's `update_verifier`. On a new
   slot it reads every block listed in `/data/ota_package/care_map.pb`, which
   the updater takes from the OTA package. `vold` marks the slot successful at
   the end of the boot, through `com.android.hardware.boot` and `misc` offset
   2048. `ps4-abl` never prematurely marks a slot successful.

`ps4-abl-kexec --check` loads the next kernel without writing `misc`. Use it to
prove a load before a restart: a run with a shutdown request spends one of an
unproven slot's tries and clears `bootonce-bootloader`. `--dry-run` neither
writes nor loads.

SELinux: `ps4_abl` is the only domain with the private `kexec_loader`
attribute, the one exception to AOSP's kexec neverallow and an addition to
its `misc` allowlist (`patches/android17/sepolicy-kexec-loader.patch`). It
opens only `boot_block_device`, `recovery_block_device` and
`misc_block_device` nodes by name; in recovery, init enters it from the
rootfs file through the rc's `seclabel`.

**Hardware results (original PS4, CUH-1115A, 9.00, December 25)**

| Path | Result |
| --- | --- |
| Android boot through ps4-abl (kernel `#20`) | `sys.boot_completed=1` at 38.8 s (134 s the day before, before APEX decompression was cached) |
| Recovery through ps4-abl | Recovery UI on HDMI, adbd in recovery mode, BCB cleared by recovery |
| `adb reboot recovery` / `bootloader` with the first rc | Nothing loaded (`${sys.powerctl}` does not expand); clean reset into the PS4 system |
| `ps4-abl-kexec` run by hand in recovery | Slot `_a` verified green and loaded (`kexec_loaded=1`) |
| kexec jump with kernel `#20` | `executing the kernel ps4-abl loaded`, then the console powered off: fixed in patch 11, not yet tested |
| Bootloader mode (payload, fastboot TCP 5554) | `getvar all` answers; locked `flashing unlock` refused; `fastboot reboot` boots Android |
| Android with kernel `#21` (fresh `userdata`) | `sys.boot_completed=1` at 135 s; `ps4-abl: slot _a marked successful` |
| `adb reboot` with `${sys.shutdown.requested:-}` | init refused the empty default, nothing loaded, the kernel reset into the PS4 system: fixed in the rc (`:-1`) and kernel patch 12 |
| `adb reboot` with kernel `#22` | The rc ran in `ps4_abl`, but the `/dev/block/by-name` links (made by first-stage init, labeled `tmpfs`) were not readable, so nothing loaded; the kernel stopped with `ps4: restart: STOP: no kernel loaded by ps4-abl` instead of resetting. Fixed with `allow ps4_abl tmpfs:lnk_file read` |

**USB.** Every PS4 USB controller is an xHCI host and the kernel has no USB
device-mode controller, so adb and fastboot over a USB cable are not possible.
Both run over the network, in Android, recovery and bootloader mode.

**Partitions used**: `misc` (16 KiB message + A/B metadata + ps4-abl state),
`boot_a/b`, `init_boot_a/b`, `recovery_a/b` (32 MiB, ramdisk only),
`vbmeta_a/b`. `package_ps4.py` writes the `_a` slot and leaves `misc` empty,
which ps4-abl initializes on first boot.

## Applying the two gates

[Requests §7](../requests.md#7-kernel-boot-and-cpu-compatibility) defines both acceptance gates. Record the canonical remote, branch, commit and local changes for each workstream. Use BOOT28 read-only at the commit above. Review its README, source locks, boot reports and service inventory before reuse. This repository is public (Ruby and proprietary blobs are permitted); keep personal data and private signing keys outside Git.

### Gate 1 — Independent kernel artifacts

Ruby Desktop, the Android product graph and the PS4 loader contract can remain unresolved during kernel qualification and compilation.

1. **Identify the source.** Reconcile legacy `googlebook/sources.json`, the kernel manifests, build scripts and [patch inventory](LEGACY-TOOL-INVENTORY.md) with the actual checkout. The ACK lock names `https://android.googlesource.com/kernel/common` and Clang `clang-r584948c` at `4a7d0a5e443c27d8f68fbd46abfab464e1355a69`. Verify the toolchain in use. Record patch order, hashes, upstream dependencies and final tree identity. Check for overlap between consolidated and individual patches. Preserve tracked and untracked work and build from a clean checkout or reviewed reproducible snapshot. Keep the 7.3.0 tree, patches, configs and evidence separate.
2. **Resolve configuration.** Pin the PS4 x86-64 base config, Android requirements, fragment order, compiler target and firmware sources and hashes. Identify built-in versus modular boot-critical drivers, firmware lookup paths and eventual initramfs/module placement needs. Use the selected tree's merge procedure and run `make -C "$KERNEL_SRC" O="$KERNEL_OUT" ARCH=x86_64 olddefconfig` with the selected toolchain. Pass `$KERNEL_OUT/.config` and every fragment to the [existing checker](../BUILDING.md#kernel-kconfig-fragments). Investigate any dropped or changed setting in Kconfig and repeat resolution before compiling. Never edit generated output to pass the check.
3. **Compile and inspect.** Define the expected kernel and module targets and paths first. Use native Kbuild with the same source, output directory, architecture and toolchain. Record commands, logs, exit codes, source/config hashes and artifact hashes. Inspect release, architecture, required drivers, modules and firmware dependencies. Report the validation level and remaining gaps. A checked kernel artifact alone establishes neither Android image compatibility nor a PS4 boot.

### Gate 2 — Android product and boot images

#### Product builds for verification

Use the actual `ps4_android-cp2a-eng` image targets during integration. Inspect the evaluated graph and record the requested targets, input hashes, tooling and build status. A disabled target, a no-op or an old output does not verify an image. Fix missing dependencies in the owning layer. Standalone packaging tests cannot substitute for these builds.

The checks below determine product acceptance. Report partial outputs and missing requirements explicitly. Keep signing and security settings intact.

#### Product and Ruby inputs

Record the Android 17 manifest, product, vendor, framework interface, Cuttlefish and build tool revisions and local changes. Review the evaluated `ps4_android-cp2a-eng` product and vendor graph.

- Follow the legacy clean-room instructions in docs/BOOT28/CLEANROOM-BUILD.md. The documented recovery is the official Googlebook Ruby image for build 17068098; check the archive against the pinned ZIP SHA-256 in googlebook/sources.json.
- Verify the extracted 17068098 partitions against the matching local source-input manifest and image checksums. The candidate016 lock refers to an older set and is not a substitute for the newer build's manifest.
- Review the legacy product import and each package/property it contributes. A conditional import that silently does nothing is not proof that Ruby is present; verify the evaluated product graph and generated package/property lists.
- Inventory Ruby desktop, GMS/Chrome, input, audio, native bridge, APEX and vendor service dependencies. Compare ABI, linker namespace, Jaguar CPU baseline, init services, VINTF declarations and SELinux policy against Android 17 and PS4 hardware.
- Keep Ruby service contracts and desktop behavior. Adapt only dependencies shown to be ChromeOS-specific or incompatible with PS4, and record evidence for each adaptation. Do not silently disable a service, fabricate hardware state or replace Ruby with a generic desktop.

#### Handoff and packaging contract

The intended boot approach uses an x86 `bzImage` and initramfs. Verify the
loader's precise input requirements and handoff. The kernel configuration
must support loading the initramfs and include the
boot-critical storage, filesystem, device and Android init requirements.
Determine which drivers and firmware must be built in or supplied in the
initramfs from the selected kernel, hardware and loader evidence. Resolve and
check those options through Kbuild as described in Gate 1.


- Match the selected kernel path and hash, modules and ramdisks to the evaluated product inputs. Trace dependencies through the actual Android build targets.
- Confirm the actual PS4 loader's required artifact format and the relationship between that artifact and Android boot, init_boot, vendor_boot, recovery and vbmeta images.
- Confirm the partition map, image sizes, boot header version, kernel command line, bootconfig, ramdisk contents, fstab, init selection, AVB policy and signature requirements from the current product evidence.
- Verify Android 17 product variables and build targets in the pinned local AOSP source. Cuttlefish's kernel copy path and header version are comparison points only.
- Wire the selected kernel into the product only after the artifact path is understood. Keep the PS4-specific loader outside AOSP image generation when that is what the verified boot chain requires.
- Preserve AVB, dm-verity and SELinux enforcing. Reject legacy permissive boot arguments and unverified partition or fstab assumptions.

#### Artifact verification

Before generation, specify expected components, headers, sizes, partition limits, AVB descriptors, signatures and loader checks for each image. Pin tool versions, commands and input hashes. Define how to compare a repeat build and account for any nondeterministic fields.

Use the verified native Android targets. Let Soong/Kati/Ninja own outputs. Record exit status, logs and hashes, unpack each image with the pinned tools, inspect AVB metadata and compare the contents and repeat-build results with the contract. A successful `m bootimage` alone cannot establish loader acceptance.

Static artifact inspection comes before runtime checks. QEMU is optional, secondary verification and cannot establish PS4 hardware support. The operator authorized physical desktop testing on the designated development SSD. Check the current SSD location before choosing offline inspection or live capture. A kernel build, Android boot image, kernel init log, SurfaceFlinger startup and visible physical desktop are separate milestones.

## USB debugging

Android 17's `system/core/rootdir/init.usb.configfs.rc` starts `adbd`
for the ADB function and binds the gadget to `sys.usb.controller` after
FunctionFS is ready. This requires an actual USB device controller, gadget
and FunctionFS support, and matching init and SELinux configuration.

The preserved G02 kernel's `drivers/usb/host/xhci-aeolia.c` identifies
Aeolia as an xHCI host controller. The historical QEMU-oriented config enables
Aeolia xHCI, USB gadget, libcomposite, configfs and FunctionFS. Those options
do not establish that a PS4 port supports device mode or identify a USB device
controller. Review the actual console's controller and port capabilities and
the selected kernel's resolved configuration before configuring a USB gadget.
Do not connect two host ports with an ordinary USB cable.

If a suitable device controller is established, reuse Android's existing
configfs and adbd integration and verify the selected UDC, init ordering,
permissions and SELinux policy. Preserve ADB authentication. Otherwise,
investigate an appropriately supported USB networking adapter and authenticated
ADB over that network, or another authorized network transport. USB adapter
support and physical operation remain unverified.

Android 17 `packages/modules/adb/daemon/main.cpp` initializes USB only when
the FunctionFS endpoint exists. If adbd starts without USB and has no configured
TCP port, its source falls back to the default TCP transport. For an eng or
userdebug build, `adbd_main()` defaults to unauthenticated access when
`ro.adb.secure` is absent (ADB revision `9084198a2d4b0f6a0f174260fb42da33485b684d`).
Soong's `scripts/gen_build_prop.py` supplies it by default only for user
builds. The PS4 product restores the authentication setting from legacy
`device/sony/ps4/device.mk` at `cf5b843aa2cf809fde5f481b46f80a1c175fde3d`.
It imports neither a host key nor the legacy TCP port override.

The verifier checks `ro.adb.secure=1` in the packed system properties and
rejects a generic ramdisk with `/force_debuggable`. Host authentication and
daemon privileges are separate. The eng defaults still include `ro.secure=0`
and `ro.debuggable=1`. Verify the full property set, adbd startup, key
approval and transport isolation before connecting the product to a network.
The AOSP example gadget HAL names a DWC3 controller and must not be copied
as the PS4 controller identity.

## Current gate status

**Product 38 (December 22, 2026)** unified `codex/openbook-kernel-7.3` with Linux
`7.3.0-ps4-boot-test+` (`#14`), Digitalis ARM64 native bridge, Mesa3D Liverpool GCN2
fixes, audio/media SELinux MLS rules, Ruby Login `knownSigner`, clean-boot Setup Wizard
`FLAG_MAIN`, Ruby `IDesktopMode` 13–20 / `DragEvent.getInputSource()`, and default-enabled
AVF Linux Terminal (`VmTerminalApp`). All `sepolicy_neverallows`, `apex_sepolicy_tests`,
136 platform unit tests, `reproduce/check.py`, and `tools/check_docs.py` passed.
The flashed State A SSD matches `vbmeta.img` AVB digest
`345229c69f7386a73a2a88bf160b360a76e26c8cfce18c202549cfe773bae98e` and `bzImage #14`
SHA-256 `5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1`. See
[HANDOFF.md](HANDOFF.md#current-checkpoint) for the next State B console checklist.

Historically, Product 33 completed setup on the Slim, Product 35 reached Android in
~99 seconds with validated Ethernet and AC power, and Product 36 added the inherited
CRTC reset and desktop overlays.

### Product 35 startup helpers

The init log recorded three nonzero one-shot exits before a successful
boot. The postinstall mount reported a missing system_b. Android's
cppreopts script exits 1 without the system-other-odex-marker. The
kcmdlinectrl update-props path returns 1 on a failed misc read. Its
bootloader_message helper requires a /misc fstab entry, which this product
lacks even though the GPT has a misc slot. misctrl uses the same helper,
and its status alone cannot identify the exact failing check. Capture logd
before drawing further conclusions. Keep the existing partition contents
untouched. These exits are separate from the prng_seeder startup failure.

### Earlier boot evidence

Product 28 lost signal on its first attempt. The
[diagnostic kernel](HISTORY.md#product-28-diagnostic) scheduled AMDGPU after
netconsole and reached Ruby welcome. The initial loss of signal remains
unexplained. Keep that diagnostic kernel for the next comparison.

The ACK 6.18.21 no-SAMU kernel has built
successfully. The incremental `droid` target completed in 56m59s with 2,408
Ninja steps. The final image pass completed in 13m12s overall and ran 31
incremental Ninja actions in 3m01s. It rebuilt system, vbmeta and super after
the animation rule and asset were synced into the separate AOSP checkout. The
packed-product verifier and all 121 host tests passed with the pinned kernel
source and product output configured. Two earlier attempts omitted
`OUT_DIR=out-ps4` and resolved the default symlink; they failed before
touching NVMe product output. The successful pass validated its NVMe mapping
and protected preserved outputs with read-only binds. The build log contains
`Invalid sparse file format at header magic` during `super.img` generation,
but the produced file has a valid Android sparse header; `simg2img` and
`lpdump` decoded its metadata and showed the expected read-only `system_a`
partition. No Soong job is active.
See the [handoff](HANDOFF.md#current-checkpoint) for the completed log and
next boot checks.

The product changes in this build address the two repeated Java crash
signatures in the SSD's DropBox reports: SetupWizard's null `WifiManager` and
the Ruby taskbar's missing `0x010501d5` dimension. Product 27 also recorded a
single SystemUI startup ANR at 171 seconds during high boot CPU load; no
repeat appears in the retained reports. Product 27's early Personal/Work
redraw had no matching GPU reset or HDMI retrain in netconsole. The first
`mCurrentFocus=null` snapshot at 182 seconds coincides with repeated taskbar
crashes; the network/check-in activity appeared around 231 seconds and
SetupWizard then crashed at 247 seconds on the null `WifiManager`. This points
to UI process/window restarts for the black/redraw behavior. Verify recovery
with the fresh build. Read-only inspection of the SSD's ext4 userdata confirms
`/nvram` is absent. The pinned MT7668 driver requests
`/data/nvram/APCFG/APRDEB/WIFI` and validates a 512-byte
`WIFI_CFG_PARAM_STRUCT`; enabling Android's Wi-Fi service does not supply
that calibration record or establish scan/connect. Bluetooth `hci0`
registered in Product 27 and Android 17's default HCI service has a Linux
HCI socket path. The packed product verifier checks radio VINTF fragments as
well as service binaries and feature declarations; runtime operation still
needs verification. Product 27's 12 fps boot logo comes from AOSP's
intentional CPU-saving fallback. Its later setup trace measured 59.81 Hz
median page-flip cadence; that is not a desktop benchmark. The SSD's secure
settings XML has no `icon_blacklist` entry; the source default should hide the
battery slot, but this does not explain the question-mark icon seen in
Product 27. Identify its source after the clean boot. Product 27's ADB worked
over Ethernet while SetupWizard reported a slow connection; its retained logs
do not include DHCP, routes, DNS or network validation. Use
`tools/capture_network_diagnostics.sh` during the next physical boot before
changing Ethernet settings. The completed image output also packages Ruby's
60 fps Googlebook animation, scaled proportionally for the 1920×1080 output.

### Ruby Googlebook boot animation

The source animation is `/system/media/bootanimation.zip` from the private
Ruby 17068098 recovery image. Its source SHA-256 is
`e76c29d47140fc3fa6bc38fe16a88693021c683f33ec110c4bfa18cdb3096a08`; the
recovery image stays outside Git. The adapted asset is
`device/sony/ps4/ruby/bootanimation.zip`, 16,511,720 bytes, SHA-256
`8c50039fdbfbc2ccfa0c63c50281ae751ea3329d3429c7fe07872ab55aa68954`.

`tools/adapt_ruby_bootanimation.py` checks that source pin, resizes all 242
frames with Lanczos from 1402×1800 to 841×1080, updates the trim metadata, and
writes a deterministic ZIP. The source composition is 16:10; centered on a
1920×1080 canvas it keeps its proportions with 96-pixel black margins at each
side. The 60 fps description is retained. Its one-frame Googlebook intro
pauses for two seconds; the main segment loops until Android signals boot
completion. Android 17 r1's `BootAnimation::findBootAnimationFile()` checks
`/product/media` before the OEM or system fallback. The product verifier checks
the packed bytes, ZIP CRCs, frame dimensions, 60 fps description, trim entries
and loop setting. Hardware playback and animation cadence still require a
physical boot.

To regenerate it from a locally held recovery image, unpack `system_a.img`
from its `super` partition with `lpunpack`, extract only
`/system/media/bootanimation.zip` from that EROFS image with `fsck.erofs`, and
pass the extracted ZIP and destination path to
`tools/adapt_ruby_bootanimation.py`. Keep the recovery image and extracted
source outside Git; only the adapted animation and its hash lock belong here.

## Previous product integration gate · 18 December

The first attempt stopped at first-stage fstab discovery. The next attempt
mounted EROFS, switched root to `/system` and reached second-stage init.
The log shows 140 seconds of continuous kernel uptime with repeated
`keystore2` aborts. It does not identify the abort reason or show a second
kernel reset. A later boot on Baikal mounted both data filesystems and
started SurfaceFlinger, Composer3 and AudioServer. It stayed in the same
kernel for over 210 seconds while Android services restarted.

| Finding | Correction and check |
| --- | --- |
| No device mount actions ran. The previous ramdisk-only rc fix disappears on the switch to system. | Keep the first-stage fstab in `first_stage_ramdisk/system/etc`. Android 17 `LoadBootScripts` reads the mount actions under `/system/etc/init`. Check the packed rc, its action order and the matching system fstab. |
| The read-only system root lacked `/metadata`. The SSD metadata slot contained only zeros. | Enable `BOARD_USES_METADATA_PARTITION`. Supply a checked 64 MiB ext4 filesystem for first-stage use. Preserve populated metadata when updating. |
| The kernel, servicemanager and vold were denied access to nested ODM context files. | Apply the platform ODM labels under `/system/vendor/odm/etc/selinux`. Check EROFS xattrs, including zero-byte files. |
| The previous image had no default KeyMint or Keymaster service. Keystore requires one before publishing the maintenance service. | Include AOSP software KeyMint and Gatekeeper for eng only. Treat all keys as software-protected. Confirm startup and Binder registration on the console. |

On 18 December the incremental build completed in 16m55s. The packed
product, AVB and LP checks passed, and two packaging runs yielded identical
SHA-256 digests. After updating the MX500, the host read back the complete
five changed partitions and confirmed that the separate boot partition
already matched. The 11:17 Pacific boot used that matching build.
See [the handoff](HANDOFF.md#current-checkpoint) for image identifiers.

**Product 13 was installed on 18 December at 12:18 Pacific.** Both
incremental passes completed. The Android compatibility and policy checks
passed. The private package reproduced from the same product outputs.
Readback verified the four changed partitions and the existing kernel slot.
The next test must establish runtime behavior. Use the
[current digest](HANDOFF.md#current-checkpoint) to distinguish this boot
from the 11:17 capture.

### Diagnosing the Baikal service restarts

The 11:17 boot mounted the MX500 metadata partition read-write at 6.19 s
and userdata at 9.82 s. A temporary copy of userdata yielded 39 crash
reports after journal replay. The corresponding product symbols identified
two recurring failures.

- All 20 SurfaceFlinger reports say `gralloc-mapper is missing`. The vendor
  copy of `libui` aborts in `GraphicBufferMapper.cpp:93` during Mesa EGL
  initialization. Android can find the allocator. The service manager denies
  the `mapper/minigbm` lookup under the generic service label. Give it the
  standard graphics mapper label. Label only the six AMD PCI identity files
  needed by libdrm on `0000:00:01.0` as `sysfs_gpu`.
- All 19 AudioServer crashes dereference a null factory when setting the HAL
  callback at `AudioFlinger.cpp:351`. Both AIDL factories were absent.
  The Android 17 audio APEX supplies the core and effects services. The
  primary policy uses a permanently attached logical speaker routed to
  HDA card 0, PCM 3, stereo 48 kHz PCM16. Confirm this PCM number, the HDMI
  sink and audible playback on each console.

Gatekeeper also failed to publish its shared-secret participant. Its service
label and Keystore client policy must both be present. The engineering
KeyMint implementation reads the serial property. Keep SELinux enforcing.
The standard Android PRNG seeder remains the platform path; the product has
no PS4-specific RNG init override.

### Product 27 included an unverified SAMU probe

The Product 27 kernel had `CONFIG_PS4_TRNG=y` and the custom
`ps4_samu_vm` AMDGPU hooks. Around 34 seconds, those hooks intentionally
generated VMID 15 protection faults while trying to discover a shared buffer.
The old checker matched that expected log pattern. This showed only that the
driver's probe code ran; it did not establish that SAMU works under Linux or
that the RNG, crypto or GPU clock controls are functional. The user has
explicitly prohibited SAMU.

The [no-SAMU patch](../patches/kernel/ack-6.18.21-ps4-no-samu.patch) removes
the PS4 SAMU Kconfig entries, RNG/CCP objects, AMDGPU VMID fault and mapping
hooks, and the SAMU-backed Liverpool/Gladius clock and SMU hooks. It retains
the normal CIK/AMDGPU initialization, PS4 bridge and AC-only power driver.
Patch application and Kbuild are verified against the current generated ACK
6.18.21 snapshot. Its resolved config and linked `vmlinux` contain no PS4
SAMU/TRNG/CCP or Liverpool SMU/clock symbols. Product 27's probe messages and
checker results are historical failure evidence only. The new kernel still
needs an image readback and physical boot.

### Packaging a private test image

Run after the incremental image targets finish. Use a fresh staging directory
outside Git. The packager checks Android payloads, AVB, all three LP metadata
slots, the system extent, FAT contents and every populated GPT slot.

```sh
python3 -B tools/package_ps4.py "$ANDROID_BUILD_TOP" "$NVME_OUT" "$PS4_KERNEL_SHA256" "$STAGE"
```

The compact image is 19,858,980,864 bytes on 512-byte sectors. It contains a
1.75 GiB ext4 seed at the last physical partition. A raw copy alone retains
that partition size. Before installation, prepare a local sparse regular file
for the exact disk capacity. By default this sets a 32 GiB userdata partition and
relocates the backup GPT. Android runs `resize2fs` before mounting `/data`.
The preparation tool accepts regular files only and never writes a device.

```sh
python3 -B tools/prepare_ps4_target.py "$STAGE/ps4-android17-cp2a-eng.raw" "$RAW_SHA256" "$DISK_BYTES" "$LOCAL_TARGET"
```

Append `--prompt` to choose a custom size interactively, or pass
`--data-gib 73` for a specific whole GiB value. The tool calculates
the maximum after fixed partitions and the secondary GPT. It caps the
size below 16 TiB for the seed's 32-bit ext4 block count. The smallest
accepted size, 2 GiB, only guarantees room for the seed. Allow additional
space for setup, app data and updates. Unallocated space remains free.
Host tests grew copies of the Product 34 seed to 2, 73 and 216 GiB and
verified block counts and ext4 consistency. Console initialization still
needs testing. This utility prepares a file and never flashes the SSD.

Obtain the digest from the verified packaging record. Keep the local target,
private Ruby payloads and any diagnostic volume off public distribution.
For a new installation, verify the expected SHA-256 against a trusted local
record before preparing the disk file. For updates to a populated disk, keep
the existing GPT and data partitions. The blank seed files belong only to
new installations.

The optional `--netconsole` argument creates a separate diagnostic FAT
volume. It never adds network settings to the compact image. Validate boot
arguments against the generated vbmeta digest and structure size, and check
that the FAT kernel and initramfs equal the verified Android payloads.

The product nests vendor, product and system_ext under system. The base
manifest targets FCM 202604. Its graphics HAL declarations come from
service fragments. The framework HIDL allocator supplies ashmem alongside
the separate AIDL graphics allocator. Validate the device shipping API
(`37`) and board API (`202604`) in the packed vendor properties; the product
verifier currently checks the packed system and vendor properties.

- Ruby recovery source: verified; the 17068098 archive matches its pinned SHA-256, all 11 partition files match the local source-input manifest and checksum file, and GBVENDOR matches its recorded hash. The verification record does not require retention of local image copies.
- Ruby product import: partial. The [desktop profile](RUBY-DESKTOP.md) defines four conditional APK imports. It does not establish a full Ruby service graph or runtime compatibility.
- The staged product kernel matches the ACK 6.18.21 Kbuild output. Its resolved configuration passed the project's ACK fragment check. Gate 1 still needs reproducible qualification of the local patches, toolchain and firmware. Keep 7.3.0 separate.
- Android may still log missing optional imports at `/init.android-desktop.rc` and `/vendor/etc/init/hw/init.android-desktop.rc`. Look for the parsed `/system/etc/init/init.android-desktop.rc` and both mount actions after the root switch.
- The 11:17 Pacific boot matched the installed vbmeta digest and reached writable storage. Match each later boot to its own digest before attributing a runtime result to a new image.

## Verification-only evidence (2026-12-15)

Historical format check only. This predates the decision to use actual product builds for verification and cannot satisfy Gate 2.

**ACK source reconciliation.** The pinned legacy ACK patch
`patches/kernel/boot28-ps4-ack-6.18.21.patch` (SHA-256
`c6b8ec2536637fa86877c2508db59ddc0f07c48e675ea7788d7ae75f3c0b0463`)
applies to base `3938c8d97142d5cf31543aa96f864a2cf832dda0` using an isolated
Git index and object directory. It produces tree
`014b67bc4765031561dee652e4acaa0eab022e6d`, not the clean G02 HEAD tree
`6ae1f5409221cde3d5b546ed64173abacf5a5893` at `297a045204af977da9ed0ac4a1241542fa3be9bc`.
The two trees differ in 29 paths, including Jaguar emulation, graphics and Wi-Fi.
Of those, 25 patch-tree files match the current dirty G02 worktree; four do not
(`isa_emu.c`, `jaguar_ext.h`, `jaguar_more.h` and `ps4_bridge.c`). Eight
additional modified or untracked source paths and an untracked historical
`bzImage-build13` are absent from that tree delta. Preserve and review them;
neither tree is a proven substitute for the other. Patch application also
reported 83 whitespace warnings. This comparison is provenance evidence, not
patch review, configuration validation or a kernel build.

The legacy Build 28 config (SHA-256
`401b4c2466400da8aeaaed53f3046aa4ea3f485ed89c757e41de243244a44a8f`)
sets built-in initramfs, gzip, ELF, tmpfs, proc, sysfs, EROFS, Binder,
dm-verity and SELinux options; these are only inputs until `olddefconfig` and
fragment checks pass. It requests embedded firmware from `firmware`, which is
absent in the inspected G02 source tree. The legacy Rust build notes select
Clang r563880c, available in the local AOSP checkout, while the ACK source lock
names r584948c, absent from that checkout. Qualify the compiler and verified
firmware separately rather than silently replacing either input.

**Firmware qualification.** The 39 filenames in the Build 28 config were
compared with the legacy BOOT24 firmware hash list and local G02 inputs. Both
`firmware-input-final` and `firmware-input-all-models` match their own manifests
for all 39 files but differ from the BOOT24 hashes for nine GPU files. The nine
BOOT24-matching files are present in `firmware-from-existing-vmlinux`. A local,
non-Git staging directory
`$HOME/Documents/Codex/2026-12-15/updated-and-pushed-to-the-canonical/work/ack-boot24-firmware`
contains all 39 files
checked against the BOOT24 list, with per-file origins in `provenance.json`.
This is a historical input set, not evidence that it was the Build 28 set or
that the GPU firmware is correct for every console. The legacy firmware
inventory explicitly leaves the Gladius A/B revision mapping unresolved.
Choose and validate firmware against the selected kernel and board before
compilation or use; do not substitute the separate 7.3 experiment's lock.

**Kernel input review.** The local G02 `build-source-clean` HEAD `297a045204af977da9ed0ac4a1241542fa3be9bc` has the pinned ACK parent above but 25 modified and 13 untracked entries. Preserve them. The Android manifest pins `kernel/configs` at `553fd8d034110b4a63834e676533f5cc4c5e0089`, where `c/android-6.18/android-base.config` is empty. The original comparison found that the Build 28 config enables `CONFIG_PS4_CCP` while the Android fragment requests it unset, but silently ignored the command-format `ps4-ack.cfg`; see the corrected trial below. The parity script treats `hardware-ccp` and `android` as alternatives. Reconcile the intended profile before compiling. Build 28 also records Clang r563880c, distinct from the source lock above.

**Native Kconfig trial.** An archive of patch tree `014b67bc4765031561dee652e4acaa0eab022e6d` was extracted to `/mnt/boot28/ps4-ack-config-014b67bc/source`; the legacy source and its changes were not altered. The Build 28 config and the four legacy files above were passed through that tree's `merge_config.sh -m` and `make O=... ARCH=x86_64 LLVM=... olddefconfig` using the locally available r563880c Clang. The first generated config is retained as `first-trial.config` with SHA-256 `248ef7506e73dfa6201100dd0a8317410f5d6987e4a460aa3aa7e1283edca1cd`; commands and logs are retained with the output. This was configuration generation, not kernel compilation.

The original checker incorrectly reported all four files passed: `ps4-ack.cfg` contains 26 `scripts/config`-style commands rather than Kconfig assignments, and the checker silently skipped them. Kconfig also reported 25 unexpected `enable` lines. After translating those commands solely for comparison, the mismatch is `CONFIG_PS4_ICCNODE=y` in that list versus unset in `ps4-ack-hardware.cfg` and the first resolved config. The Android fragment intentionally changes the base `CONFIG_PS4_CCP=y` to unset. The three genuine Kconfig fragments pass the corrected checker, which now rejects invalid or empty inputs instead of silently ignoring them.

**Candidate profile.** The canonical [ACK Android candidate](../device/sony/ps4/kernel/ps4-ack-android.config) combines the translated commands with the three legacy Kconfig fragments. It selects `CONFIG_PS4_ICCNODE=y`, following both the legacy command list and `sources.json` required-symbol list, while recording the historical hardware profile's opposite setting. The selected ACK source registers the ICC character device regardless of this option; the option controls class/device creation for userspace. Kernel ICC calls are separate. The current product has no identified `/dev/icc` consumer, and access control, actual Ruby dependencies and hardware behavior need review before product use. No new SELinux allowance is added. The candidate also requests kernel and memory randomization and IBT build support rather than carrying forward the historical profile's disabled values; it excludes `/dev/mem` and forced module unloading. IBT enforcement requires CPU support; PS4 compatibility of these settings and the loader still needs verification. The ACK hardware fragment was historically derived from a 7.3.3 reference; the candidate's settings were resolved against the pinned 6.18.21 patch tree and do not import the separate 7.3.0 experiment.

Merging the candidate into the Build 28 base and rerunning native `olddefconfig` completed without Kconfig warnings. The 173 candidate settings, including built-in HDA/HDMI audio requirements, pass the corrected fragment checker. The resolved config SHA-256 is `56c11c32ec34e695d68c6790594fb5c75ac90dee632847d49d5d3f7aea46fdd5`; the candidate file SHA-256 is `e0e1663bbe4af6e0ea9e81018ce1cdf041a76aeff31920cb9827cbb109a9a675`. The config, commands and logs are retained in `/mnt/boot28/ps4-ack-config-014b67bc`. This resolves the profile conflict for the candidate only; patch review, the Android base reference, compiler selection, firmware/board mapping and security review remain open. No kernel was compiled or booted.

**Audio handoff.** The historical Build 17 report recorded an HDA card and HDMI ELD on Baikal. The ACK config checks the built-in sound, PCM, HDA and ATI HDMI codec options. Product 13 supplies the Android 17 AIDL audio service. The [device policy](../device/sony/ps4/audio_policy_configuration.xml) specifies `CARD_0_DEV_3` to select the first HDA HDMI playback PCM instead of relying on TinyALSA's default device. Confirm device numbering, ELD and actual playback on hardware.

**IOMMU source review.** The recovered IRQ/IOMMU, SDHCI and decompressor `--check` utilities passed on the isolated patch tree; the legacy hardware-profile checker also accepted the resolved candidate when its explicit settings were supplied. These are focused source/config checks, not complete patch review or hardware validation. The candidate requests `CONFIG_IOMMU_DEFAULT_DMA_STRICT=y` in place of the legacy lazy default. The PS4 additions in `drivers/iommu/amd/iommu.c` otherwise return `IOMMU_DOMAIN_IDENTITY` for eligible non-Baikal devices and a range of Baikal Sony devices, after the untrusted-device check. Driver-selected domains can override the strict default.

The [candidate ACK patch](../patches/kernel/ack-6.18.21-ps4-iommu-force-isolation.patch) (SHA-256 `921678a78281a95456a6aeb22e0bcaa444920a26f0d4bd074348b966158d53fe`) retains that legacy behavior unless `amd_iommu=force_isolation` is requested; the candidate config requests it. For an identified PS4 device with IOMMU private data, the patched function explicitly requests a translated DMA domain before either legacy or PASID identity selection. A conflicting group request can fail rather than establish a usable mapping. This PS4-specific behavior is stronger than the upstream option's documented interaction with global passthrough. It does not protect devices when the IOMMU is disabled or fails to initialize. **Baikal caveat:** in the pinned tree, `amd_iommu_detect()` (`drivers/iommu/amd/init.c`) jumps past detection whenever `ps4_is_baikal()` is true, so no AMD IOMMU is detected or initialized on a Baikal southbridge and `amd_iommu_def_domain_type()` is never reached. On Baikal neither `CONFIG_IOMMU_DEFAULT_DMA_STRICT` nor this patch has any effect; translation Orbis left enabled stays unmanaged. The patch provides its policy only on Aeolia/Belize (see the [handoff](HANDOFF.md) open item). With a translated default, the upstream probe also suppresses PASID capability discovery under that option, which can affect PASID/SVA-dependent functionality. `CONFIG_CMDLINE_OVERRIDE` stays unset so loader arguments such as the root device are not dropped; x86 therefore appends the loader command line after the built-in one, and a later `amd_iommu=off`, `iommu=off`, `iommu=pt`, `iommu.passthrough=1`, `iommu.strict=0` or `acpi=off` (no ACPI tables, so no IVRS table and no AMD IOMMU detection) would cancel or weaken the requested policy. `tools/kernel/check_cmdline.py RESOLVED_CONFIG --loader BOOTARGS` composes the line as the pinned `setup_arch()` does, splits it as `next_arg()` does and rejects those arguments. The resolved config has `CONFIG_BOOT_CONFIG=y`: when `bootconfig` appears before `--` (or `CONFIG_BOOT_CONFIG_FORCE=y`), `setup_boot_config()` prepends the initrd bootconfig's `kernel.*` keys, which the composed loader line cannot show, so `--loader` rejects that case; `--proc-cmdline` checks a captured `/proc/cmdline`, which includes those keys. It is a host check of supplied files: the actual loader command line has not been captured, and the built kernel has no runtime guard (the unbuilt Baikal candidate below only logs when isolation was requested but no AMD IOMMU was detected; it does not catch `amd_iommu=off` or passthrough arguments). The loader contract and DMA initialization remain unverified.

The pinned Mesa RADV path maps buffer objects through `DRM_AMDGPU_GEM_VA`; the selected ACK source routes that ioctl into `amdgpu_gem_va_ioctl`. The GFX7 kernel path also contains GPU VM/PASID mappings. These source facts do not establish whether force isolation preserves PS4 graphics, GPU virtual memory, SVA or buffer sharing; validate them independently. A dry-run patch application passed against tree `014b67bc4765031561dee652e4acaa0eab022e6d`. The checked-in host test extracts the patched policy functions and uses mocked device states to check legacy, isolation, untrusted-device and PASID paths. It does not exercise the IOMMU core, kernel or hardware. The legacy IRQ `--check` passed against an isolated patched copy, but checks source anchors rather than domain behavior. That dry run left the retained `/mnt/boot28/ps4-ack-config-014b67bc` patch tree unpatched. Separately, the selected build worktree `$HOME/BOOT28-work/ack618-297a-build/source` (commit `297a045204af977da9ed0ac4a1241542fa3be9bc`) carries exactly this patch as an uncommitted change to `drivers/iommu/amd/iommu.c`, and the built `bzImage` (SHA-256 `8d7622db45e9c81b1c7362367f7b0f673661c42763e3b1043b5268e79eb9bd94`, resolved `.config` with `amd_iommu=force_isolation` in `CONFIG_CMDLINE`) was compiled from it; see the [GPU firmware evidence](PS4-GPU-FIRMWARE.md). Do not reapply it there.

**Baikal detection candidate (unbuilt).** The [Baikal detection candidate](../patches/kernel/ack-6.18.21-ps4-baikal-iommu-detect-candidate.patch) (SHA-256 `bf3eac94a72ffa7d942fc10139e141de67c2ad9a533f9c40c476044b61b8f584`) applies on top of the built patch to the same pinned `init.c` (SHA-256 `ccc8747c01b0a7b30172f5d9bf2b07aa6338c9a0f5d341ae0d6ef8bcf6b3ec18`, identical in the patch tree and the build worktree). When `amd_iommu=force_isolation` is requested it lets `amd_iommu_detect()` proceed on Baikal, disables translation left enabled by the previous OS instead of preserving it (in `init_iommu_one_late()` and `early_amd_iommu_init()`), and logs an error when isolation was requested on a PS4 but no AMD IOMMU was detected. Without the option the legacy Baikal bypass is unchanged; it does not substitute identity DMA. The `amd_iommu=` handler is parsed in `start_kernel()` before `mm_core_init()` reaches `pci_iommu_alloc()`, so the option is visible at detection time. The candidate is not applied to any worktree, not built and not validated on hardware. Whether Baikal firmware exposes a usable IVRS table, whether taking over the Orbis-enabled IOMMU is safe, and how the Baikal interrupt domain interacts with AMD IOMMU interrupt remapping are unknown and need read-only hardware evidence before it is built into a product kernel. The host test `tools/tests/test_kernel_iommu_policy.py` (run with `PS4_ACK_SOURCE` set to the pinned tree, `PS4_ACK_SOURCE_REQUIRED=1` to fail instead of skip) now extracts `amd_iommu_detect()` and `init_iommu_one_late()` as well and gates the domain policy on detection: the built patch alone fails the Baikal isolation checks, and the built patch plus the candidate passes them for Aeolia/Belize and Baikal. It remains a mocked model, not a kernel test. Review DMA, PASID/SVA and PS4 hardware behavior before acceptance; runtime domain assignment remains unverified.

**Older Android reference, diagnostic only.** The pinned Android 17 `kernel/configs` checkout has empty `c/android-6.18/android-base.config` and `d/android-6.18/android-base.config`; neither supplies 6.18 acceptance requirements. The legacy checker compared the candidate with the available `b/android-6.12/android-base.config` and historical BOOT24 built-in policy. Before excluding `/dev/mem` and forced module unloading it reported 13 mismatches; afterward it reports 11, plus two explained obsolete symbols. Four concern `FHANDLE`, `FW_CACHE`, `NFS_FS` and `SYSVIPC`; seven come from the historical policy's camera, pstore and dynamic-netconsole requirements. The policy's labels are historical, not established requirements for this product. Review each against the selected kernel and actual product; do not treat a 6.12 comparison as a 6.18 gate or silently change those options.

**Host-tested format only.** The historical G02 K27 Rust Binder `bzImage` (6.18.21-ps4-boot-test+, SHA-256 `1a1eda9401a871141b9ab98be3dae575e6792571cfdf8417996abfb88685b4f3`) matched the prior K27 build output. Its extracted config matched that build's `.config` (SHA-256 `6380ee47e65c16e2c79a36b2e494f0fe382bad842c35a19d2bf318e3e97de4b1`). This does not identify every historical source change.

Using `system/tools/mkbootimg` at `4a27dd13adf9846e12d585d6fe99a375ebb58396`, two runs of `python3 mkbootimg.py --header_version 4 --kernel "$K27" --output "$IMAGE"` produced identical 17,600,512-byte files (SHA-256 `01ee605041fa1698762612d738275b77f4cb48e67e47fbff7e59866ac747d733`). `unpack_bootimg.py --boot_img "$IMAGE" --out "$CHECK_DIR"` and `cmp` recovered the exact kernel. Header size 1584, page alignment 4096, zero ramdisk and signature sizes, empty command line and no AVB footer were checked. This deliberately isolated kernel container has no init, vendor or Ruby payload. Header v4 is a test assumption. Do not deploy it. Generated copies were discarded after verification. To reproduce, set `K27` to the hash-matched historical `G02-kernel-work-20261210/k27-artifacts/rust-binder/bzImage` and use fresh temporary output paths for each run.

## Verified Ruby source inputs

The official 17068098 recovery archive at the URL in the legacy source lock has SHA-256 080aebdb4a0e823b9d3735c7334046cc49cc292fcb73609c34ab4cf377d250f3. The local archive matched this value. All 11 extracted partition images matched both the local BOOT28 source-input manifest and its SHA256SUMS file. The separately extracted GBVENDOR image matched SHA-256 e401b0a860cef47ee8b95ed1b969798ece2f46452afcd17e9ff559c0ffe0abc3. Keep these files outside Git and reverify any reacquired copies.

Use this newer build as the preferred Ruby input. The legacy candidate016 image lock is from a different image set and must not be used to verify or assemble the 17068098 partitions.
