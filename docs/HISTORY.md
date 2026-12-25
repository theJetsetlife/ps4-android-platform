# Hardware and build history

[Current checkpoint](HANDOFF.md) · [Documentation](README.md)

The following entries describe earlier builds. Commands and deployment decisions apply only to the named run.

## Product 38 checkpoint · December 24, 2026

**December 24, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#19` · ps4-abl**

This build changes how the console boots. The nexHEN ELF payload now carries
**ps4-abl**, our own Android bootloader, instead of loading a loose `bzImage`
from `EFI-SYSTEM`. ps4-abl reads the SSD's GPT, `misc` and the A/B slot
metadata, verifies the slot with AVB (unmodified AOSP `libavb`), and boots
`boot` + `init_boot`, or `recovery`, through kexec. The image now includes a
recovery with `adbd` and `fastbootd` over TCP. See
[Boot integration: ps4-abl](BOOT-INTEGRATION.md#bootloader-ps4-abl).

| Status | What |
| --- | --- |
| Built, image-checked and flashed | Flashed to the development SSD with `tools/flash_ps4_ssd.py` (primary and backup GPT verified; `boot_a`, `init_boot_a`, `recovery_a` and `vbmeta_a` read back identical; `misc` empty). Android images below; `recovery.img` is a v4 image without a kernel, 32 MiB; its ramdisk has `recovery`, `fastbootd`, `adbd`, `init.recovery.android-desktop.rc` and a fstab with `misc`; 65/65 Ruby apps installed |
| Host-tested | ps4-abl against these images: AVB pass and tamper rejection, A/B tries and fallback, `bootonce-bootloader`, `boot-recovery`, `boot-recovery --fastboot`, lock change with wipe; stock `fastboot` client against the bootloader's fastboot TCP server |
| Not yet tested on a PS4 | ps4-abl raw SSD access and `misc` writes under Orbis, controller input in the bootloader menu, recovery networking, kernel patches 7-9 |

| Artifact (development image; not a public release) | SHA-256 |
| --- | --- |
| `ps4-android17-cp2a-eng.raw` | `d929455193637b872d913556b347ad6b9f473e1e1a1dc355dddf0fdaf5e80f67` |
| `boot_a` (`boot.img`) | `7d7843b4cfe6cdc32ef0e42d070d0b4f73273924298bbb92f34d84b1baa45ccf` |
| `init_boot_a` (`init_boot.img`) | `81540611672596d56a6a0acd8ef90ee86717f7040210abe1f0e7b0dadfa2c4a5` |
| `recovery_a` (`recovery.img`) | `232ba1a6e46ab083dcee98a38b7cfcaac0c4b1a6ebe0d388ed910c75597059e5` |
| `vbmeta_a` (8 MiB padded) | `569bb5c273182f66950cdbd8f593e1dba9a61167fac4b12fce1dbe3a01539514` |
| `super` | `a78fee59bb14c1d0ff35e50250eebb6cb7e87e897ef04df1d29b3ce6ffe7455f` |
| Linux `7.3.0-ps4-boot-test+` `#19` `bzImage` (patches 1-9) | `937269de30b1a3e5b37f277fa3d84c13944ee620720603962a2b9330d34c823e` |

### Changes since the December 23 checkpoint

- **Bootloader and recovery**: `PRODUCT_BUILD_RECOVERY_IMAGE := true` with the
  recovery module set, `BOARD_EXCLUDE_KERNEL_FROM_RECOVERY_IMAGE` (the 32 MiB
  `recovery_a/b` partitions cannot hold the 19 MB kernel),
  [init.recovery.ps4.rc](../device/sony/ps4/init.recovery.ps4.rc) (adbd on 5555,
  `fastbootd.protocol=tcp`), `misc` in `fstab.android-desktop` and
  `file_contexts`, and `recovery_a` (partition 27) in
  [package_ps4.py](../tools/package_ps4.py).
- **Kernel `#19`**: patches 7-9 (Aeolia sky2 PHY interrupt storm, xHCI debugfs
  names, early `ps4-trng` registration). See [kernel patches](../patches/kernel/README.md).
- **Setup low-battery warning**: the health HAL now answers `getCapacity()` the
  same way as `getHealthInfo()` on a console with no battery.
- **Browser video**: software AV1 decoders are disabled
  ([media_codecs.xml](../device/sony/ps4/media_codecs.xml)) and Chrome/WebView get
  a GPU memory budget ([init.ps4-browser-flags.rc](../device/sony/ps4/init.ps4-browser-flags.rc)),
  so YouTube serves VP9 that the Jaguar CPU decodes without dropping frames.
- **Ruby preinstalled apps**: [stage_ruby_apps.py](../tools/stage_ruby_apps.py)
  stages Ruby 17068098's preinstalled apps and features from a SHA-256 lock
  (`device/sony/ps4/ruby/apps/`); APKs are installed as prebuilt modules. AOSP
  builds `computercontrol` from source, so Ruby's copies are left out.
- **SELinux**: AOSP's `recovery` domain is exempt from the PS4 identity-partition
  guard in [ps4_vold.te](../device/sony/ps4/sepolicy/ps4_vold.te); the recovery
  policy grants it every block device, and the guard must not contradict it.

### Next physical checks

1. Fat (CUH-1115A, Aeolia) with the new payload: ps4-abl finds the SSD and proves
   `misc` writable, then boots slot `_a` with `verifiedbootstate=green`.
2. `adb reboot bootloader` → bootloader menu and `fastboot -s tcp:<console ip> getvar all`.
3. `adb reboot recovery` and `adb reboot fastboot` → recovery with adbd on 5555
   and fastbootd on 5554.
4. eth0 interrupt rate near zero on Aeolia; `ps4-trng` registered before
   `prng_seeder`; no xHCI debugfs collisions.

## Product 38 checkpoint · December 23, 2026

**December 23, 2026 · PS4 Slim (Baikal) · Android 17 · `ps4_android-cp2a-eng` · Product 38**

Product 38 is physically boot- and audio/BT/desktop-validated on PS4 Slim (`Baikal`)
with SELinux `Enforcing`, AVB `Flags: 0` (dm-verity active), all `sepolicy_neverallows` /
`apex_sepolicy_tests` passing, and a clean public pre-signed shareable disk image
(`ps4-android17-cp2a-eng.raw`) paired with the universal cross-platform SSD flasher
([tools/flash_ps4_ssd.py](../tools/flash_ps4_ssd.py)).

| Artifact | SHA-256 / Digest |
| --- | --- |
| Shareable `ps4-android17-cp2a-eng.raw` (`18.50 GiB` virtual, key-free) | `83f6e31404585850744e55116d289ad7ba54404d1af22c0e94ecebf8b7c52ecb` |
| Public `vbmeta_a` (`8 MiB` padded) SHA-256 | `848faa9aa645dcaa566f763867b17ce2129c834fcd990ef518d520230aaf613c` |
| Public `system.img` SHA-256 | `ba0b5af4b9394268efa3876410300cddfb5cdb2b3c1364d7c67028b1efdd1615` |
| Public `boot_a` (`boot.img`) SHA-256 | `60a170f007a75cacc2736cea94d664ce7d2dc604a45ee04f8ea4910c934123a6` |
| Public `init_boot_a` (`init_boot.img`) SHA-256 | `59d963fc526f321b301bf75c457a585cd7a33a3348f733fa9c27ed1a479ff0cf` |
| Linux `7.3.0-ps4-boot-test+` (`#17`) `bzImage` SHA-256 | `1dc52bdef43e91bd714b8dfa3368b5b531aa04d9ef34c7a62644c3aee7ce0d62` |
| Current prebuilt `#18` (`#17` + Aeolia extcon patch, not yet validated) SHA-256 | `04332607c5cdf3133fa295958e5c0fea76147773d79695329fc4d3baff4a06fb` |

#### Physically validated on PS4 Slim (State B, SELinux Enforcing)

- **Clean External HDMI Audio (`AUDIO_DEVICE_OUT_HDMI` @ `44100 Hz`)**: Kernel `ps4_bridge.c`
  registers `EXTCON_DISP_HDMI` (`sysfs_extcon` on `/devices/pci0000:00/0000:00:01.0/extcon`),
  exposing HDMI properly as `ROUTE_ID_HDMI` (`External Device`) rather than internal `"Phone"`.
  Using the `44100 Hz` base clock and calibrated Liverpool `DENTIST` effective VCO
  (`3,192,374 kHz` in `dce_v8_0.c`) eliminated MN864729 48 kHz-base dropouts and 36 s HAL
  ring-buffer drops, producing crystal-clear audio on both TV speakers and HDMI capture cards.
- **Bluetooth (`MT7668` / `btmtksdio`)**: `rfkill`/`hci*` permissions, `ps4_bluetooth.te`,
  full desktop BT profile properties, and GD `hci_layer.cc` `SNIFF_SUBRATING` `CommandStatus`
  handling verified live (`State: ON`, `Bluetooth crashed 0 times`).
- **Composer3 `INTERNAL` Display & Top-Line Fix**: `DisplayConnectionType::INTERNAL` with
  headless HDMI unplug standby, synthetic 60 Hz vsync while unplugged, and MN864729 VSYNC
  FIFO resync (`y=0` verified clean `(0,0,0)`).
- **Ruby Desktop, Stay-Awake & 32-bit Binder**: `DragEvent.getInputSource()`/`getMetaState()`,
  `ClipData.containsContentUri()`, `UserProperties.getShowInUserSwitcher()`, `IDesktopMode`
  13–20, `SettingsProvider` stay-awake timeout (`2147483647`), `ia32_emulation=true`, and
  ARM32 `libbinder_ndk` trampolines.
- **Digitalis ARM64 + Mesa3D GCN2 + AVF Linux Terminal**: Hardware-accelerated 3D (Minecraft
  Bedrock) and Ferrochrome `crosvm` Linux Terminal VM (with Codex running inside the VM).

## Product 38 · December 22, 2026

Product 38 merged `codex/openbook-kernel-7.3` (`5ba7054`) with all December 22
PS4 Slim fixes and moved the active kernel line to Linux `7.3.0`:

- **Linux `7.3.0` bring-up & SAMU**: Resolved the `drm_bridge_attach()` NULL
  Oops by adding `.atomic_create_state = drm_atomic_helper_bridge_create_state`
  to `ps4_bridge_funcs`. After the user lifted the historical no-SAMU policy,
  folded in `linux-ps4-7.3.4` GPU backports, HDMI HDA IEC958 unmute
  (`1002:9921`), and SAMU/JailStation CCP (`bzImage #13`, boot-validated on
  PS4 Slim Baikal).
- **Digitalis ARM64 native bridge**: Added `device/sony/ps4/native-bridge/`,
  `sepolicy/ps4_native_bridge.te`, and the 3 ABI/Binder patches. Physically
  validated on PS4 Slim by installing and running Play Store `arm64-v8a`
  Minecraft Bedrock with smooth hardware-accelerated 3D rendering.
- **Mesa3D Sea Islands / Liverpool GCN2 audit**: Fixed 128 KiB/TCC L2 cache
  sizing, 14-bit SDMA 2.0 limits, and 2-SE VGT workarounds
  (`mesa3d-ps4-liverpool-gcn2-fixes.patch`), physically validated on Slim.
- **Audio & media SELinux MLS (`sys.use_memfd=true`)**: Granted
  `mlstrustedobject` on `audioserver_tmpfs`, `mediaserver_tmpfs`,
  `mediaextractor_tmpfs`, `cameraserver_tmpfs`, `ps4_audio_fmq_tmpfs`, and
  `ps4_media_fmq_tmpfs`, plus `mediaswcodec` -> `system_server_tmpfs` and GPU
  `getattr`. App audio, codec, and GPU denials dropped to zero on Slim;
  subsequent Product 38 repack added `system_server` (`SoundPool`) and
  `crosvm_vu_snd` (AVF Linux Terminal VM audio) `audioserver_tmpfs` rules.
- **AVF Linux Terminal**: Confirmed `com.android.virtualization.terminal`
  downloaded Ferrochrome `x86_64` and booted `crosvm` on PS4 Slim; set
  `android:enabled="true"` in `VmTerminalApp` so it appears in the app drawer
  out of the box.
- **HDMI 1-pixel top white line (`bzImage #14`)**: Captured `/dev/video2` vs
  `adb screencap` across sleep/wake modesets and proved row `1079` wrapped onto
  `y=0` on ~1 in 4–5 modesets due to the redundant 3rd `dp_link_train()` in
  `dce_v8_0_encoder_dpms(ON)` and un-resynced MN864729 FIFO after
  `ps4_bridge_retrain_dp()`. Fixed in
  `android-mainline-7.3.0-ps4-bridge-hdmi-line0-resync.patch` (`bzImage #14`,
  SHA-256 `5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1`).
- **Setup Wizard & Ruby Desktop fixes**: Added `config_isMainUserPermanentAdmin=true`
  to `Ps4DesktopFrameworkOverlay` (fixes clean-boot `UserHandle cannot be null`),
  `DragEvent.getInputSource()` (fixes app-drawer -> desktop drag-and-drop crash),
  and full Ruby `IDesktopMode` transaction remapping `13..20` using
  `IBinder.FLAG_ONEWAY` (fixes `TF_ACCEPT_FDS` mismatch on dock/drawer clicks).
- **Verified & flashed to State A SSD**: `vbmeta.img` AVB digest
  `345229c69f7386a73a2a88bf160b360a76e26c8cfce18c202549cfe773bae98e`,
  `bzImage #14` (`5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1`),
  and clean ext4 `userdata`/`metadata` formatted for State B validation.

## Products 33 to 36

### Product 35 Slim test and Product 36 candidate · December 20

Product 35 booted in about 99 seconds. The operator confirmed the previous
flicker was gone. HDMI wrapped vertically while the Android capture was
correct. Cycling display power restored a centered picture, including
after wake. The desktop still resembled a tablet. The taskbar held keyboard
focus during setup and in Chrome. Disabling Quickstep TouchInteractionService
temporarily restored typing in both. Its default state was restored before
shutdown. No GPU reset or panic was recorded during the session.

Product 36 tests a one-time inherited CRTC reset before the first frame,
a narrow navigation-bar focus correction, desktop entry without a touchpad
on eligible PC products and ten Ruby launcher boolean ID mappings. Verify
initial HDMI placement, taskbar popups, typing, app drawer, freeform windows
and Recents with Quickstep enabled. The build passed on December 20, with 136 host tests and ten graphics
tests passing. The installed-image check verified all twenty private resource
IDs, the HDMI policy and the launcher overlay. AVB verified the boot and
init_boot hashes and system hashtree. See [the hashes](../reproduce/product36/reference-images.json).
Match the next boot to vbmeta digest
`63fadbd55ac7c9f44bb359a315e384a38e3b474e9410d4742a9a78e5575ad97d`.
The clean installation passed readback of all seven target partitions.
The data filesystem grew to 32 GiB. Both ext4 checks, the EFI filesystem,
the four loader files and the unchanged GPT passed verification. The
operator controls transfer to the Slim. Console testing is pending.

Play showed an unavailable-device message. The app was unnamed and its
catalog filters are unknown. ARM-only native apps cannot install on this
x86_64-only build. See the [ARM64 Binder tests](../tools/arm64_binder/README.md)
for VM results and remaining physical validation.

### Products 34 and 35 · December 20

Product 34 compiled the ACK flip latch candidate and Android framework.
It includes the freeform port 0 policy and Ruby remote animation field.
Its staged resources still disable the navigation surface that Quickstep
requires for taskbar creation. Keep Product 34 as a comparison build.

Product 35 adds the [desktop resource corrections](RUBY-DESKTOP.md#product-34-desktop-audit-and-product-35-corrections).
Product 34 passed 131 tests before the guarded overlay sync. Product 35
completed the incremental build and packaging. All 134 host tests and
10 graphics tests passed. The packed image passed AVB, GPT, EROFS payload,
release ART, HWUI, ADB key, Shell descriptor and HDMI policy checks.
AAPT2 and idmap2 verified the desktop resources in the actual image.
Product 35 was subsequently installed and tested as recorded above.

* [Private package hashes](../reproduce/product35/reference-images.json)
  cover seven payloads and the 19,858,980,864-byte disk image.
* Match the console's `ro.boot.vbmeta.digest` to
  `5e75058306c97dd02ee839cdf6934a2776c8aae187fe62548d670ba4a4dbebbc`.
* The [replay guide](../reproduce/product35/README.md) records the separate
  kernel rebuild, three differing build IDs and required private inputs.
  Preserve the original kernel and debug key for this physical test.
* Test taskbar, drawer, keyboard, mouse, freeform resizing and Recents.
  Watch HDMI during startup, setup transitions and wake. Capture crash
  evidence and flip timing. Check Wi-Fi association and Bluetooth pairing.
  Keep the development image private. Release preparation is pending
  physical testing and operator approval.

### Product 33 physical test · December 20

The Slim reached boot completion around 98 seconds. The operator completed
setup and both provisioning flags were set. Release ART, AC power without a
battery, validated Ethernet and both certificate module views were confirmed.
Wi-Fi became enabled with supplicant running. Association remains unverified.

Home resolved to the locked Ruby 17068098 NexusLauncher APK. The operator
saw a generic launcher with no app drawer. HDMI port 0 was fullscreen,
desktop support was false and the taskbar context was null. Ten launcher
crashes referenced the missing RemoteAnimationTarget.cornerRadius field.
The next source changes enable desktop support and freeform on port 0
and restore the Ruby animation field and parcel layout. Verify the packed
resources and retest the drawer, taskbar and Recents on hardware.

Setup still flickered. The last diagnostic sample counted 16,321 flips,
83 pending, 16,321 mismatches and zero underflow observations. Validate the
address comparison before drawing conclusions. The console shut down cleanly
at 702.335 seconds. Confirm the SSD location before further diagnostics.

## Prior installation record

### Product 33 · December 20, 2026

The incremental `ps4_android-cp2a-eng` build passed all 128 host tests.
The packed image includes the release ART APEX and libart.so selection,
both supplicant init files and the Ruby setup policy. AVB verified boot,
init_boot and system. The compact raw is 19,858,980,864 bytes with SHA-256
`eba4704904d3e6f5cba6cd560c8f224a911f9d45f08d1994ac46f4bde15eff78`.
Match the next test to vbmeta digest
`9802d7967acacc6adf94735ab702d261a6ae17218ec453ed0bb19b491a51619c`.

The MX500 is on the laptop with a verified clean Product 33 install.
All seven payloads matched readback, including the diagnostic EFI volume.
The GPT remained unchanged. Loader files and FAT checks passed. The clean
userdata seed expanded to 32 GiB and both ext4 filesystems passed read-only
checks. No physical boot was attempted. The operator requested a pause.

Keep the PS4 off until the operator moves the drive. The next test needs
a cold boot and a simultaneous display recording. Before trying Wi-Fi,
confirm the AIDL service mapping and vendor data directories exist, then
test scanning, association and connectivity separately. Check for repeated
SystemUI, launcher and Play services timeouts on release ART. Confirm that
SetupWizard can see the GMS certificate module and that Play Store can
start VpaService. Verify actual desktop usability with keyboard and mouse.
Keep credentials and raw target logs local.

The earlier boot also showed missing Restore and serviceability components.
The Ruby serviceability APKs require the system UID and have a different
signer from the PS4 platform. Do not treat a client JAR as a working service.
No native crash was recorded during the blackout interval. The earlier
StrictMode reports, DeviceConfig permission errors and postinstall mount
failure are distinct from the 11 Java crashes. Their impact remains open.

Product 32 passed 128 host tests and packaged successfully, but the final
runtime check found `libartd.so` and `com.android.art.debug.capex`. Do not
deploy that image. Product 33 adds the [Make fix](../patches/android17/README.md#ps4-release-art-selection)
and verifies both ART selection and the packed release APEX.

The diagnostic ACK image built from the same source and config as Product 31
with the [scanout instrumentation](DISPLAY-INTEGRATION.md#product-31-crash-evidence-and-next-measurement)
and the existing netconsole ordering patch. Its SHA-256 is
`c3f61e2b5e32f2044fac3b2cf32fa33c85477956938fa04062062c838a2f92ae`.
On the next boot align the first visible blackout with the PS4 DCE8 counters.
Check Welcome, Personal, Accept, Ruby Home, input and application launches
before reporting usability. The diagnostic does not correct scanout timing.

### Product 31 · 20 December 2026

The signed Google services candidate passed 127 host tests and packed
verification, including original Google payload hashes, the Shell class
descriptors, booted kernel comparison, AVB and partition readback in the raw.
The compact image is 19,858,980,864 bytes with SHA-256
`d40f743a219dc69a3110b4c0d0b307a196b394cf6712d93e43c239ef74362f67`.
The clean MX500 install passed readback for super, boot_a, init_boot_a,
vbmeta_a, EFI-SYSTEM, metadata and userdata. Ext4 expanded to 32 GiB and
the GPT and loader files passed verification. The Slim booted the verified Product 31 vbmeta digest.
Android reported boot completion at 236.8 s, AC power with no battery, and
validated Ethernet. Bluetooth was on and Wi-Fi off. The GMS APEX was active.
User 10 had Play services, Play Store and Google Services Framework.

The first Personal selection coincided with a blackout. SystemUI repeatedly
timed out and died. Keyguard held a sleep token from 264.796 s while the
device stayed awake. Welcome stopped without a surface. The launcher taskbar
and Play services also logged ANRs. The next account activity was never
observed in the captured transition.

At 375 s the operator authorized a framework restart. The test changed
`persist.sys.dalvik.vm.lib.2` from `libartd.so` to `libart.so` on the SSD.
Zygote maps confirmed the change. Welcome regained focus and launched in
2.428 s versus 15.436 s on first boot. Cache warmth and first-run work differ.
The next build selects release ART via PRODUCT_ART_TARGET_INCLUDE_DEBUG_BUILD.
Verify a clean cold boot before attributing the recovery to ART alone.
On retry, Personal advanced. SetupWizard logged check-in complete at
466.013 s and the GMS MinuteMaid sign-in activity took focus at 481.690 s.
This confirms entry into sign-in only. Account authentication, Play Store
operation and desktop stability remain open.

Intermittent black bars up to half the screen persisted on Welcome.
Eight spaced screencaps had similar mean luminance, which cannot exclude
transient corruption. Check HDMI and framebuffer presentation separately.

The final Product 31 shutdown unmounted data and metadata, synchronized
the drive and logged `reboot: Power down` at 988.730 s. Back on the laptop,
the SSD passed read-only identity, partition map and filesystem size checks.

### Product 32 source changes awaiting physical validation

Product 31 reached Google services, but Accept repeatedly returned there.
Desktop setup crashed loading GoogleCertificates.apk. The module existed
in GMS data but was absent from the setup process mount namespace. Play
Store VpaService also failed the foreground-service exemption check. See
[Ruby setup](RUBY-DESKTOP.md#product-31-accept-loop) for the donor policy.
On a fresh boot, verify both paths, check setup completion for the foreground
user and ensure HOME resolves to Ruby. Avoid logging account data.

Enabling Wi-Fi on Product 31 exposed a missing init mapping for
`ISupplicant/default` and absent vendor data directories. The vendor binary
and VINTF entry alone passed the old check. The new board flag selects AOSP's
own init script. The vendor post-fs-data action creates the Wi-Fi directories.
Check lazy service registration, scanning, association and DHCP separately.
Wi-Fi was returned to off in persistent settings. Bluetooth reached ON.
The [horizontal bands](DISPLAY-INTEGRATION.md#product-31-horizontal-bands)
also occur during boot animation. Their cause is open.

Test the app drawer, recent tasks, USB input, networking, audio and idle/wake.
The kernel has Binder IPC and binderfs. The ABI list is x86_64 only and the
native bridge property is 0. ARM64-only APKs remain unsupported.

### Product 29 baseline

19 December 2026. Product 29 built successfully in 1h19m25s. All 125
host tests passed, including the cleanroom-pinned ACK source check. The packed
system verifier, AVB checks, `check-vintf-all`, product packaging and raw
readback checks passed. The 19,858,980,864-byte release raw was created.
The `wificond` verifier path was corrected to its `system_ext/bin` install.
Product 29 then booted Android on the PS4 Slim and reported
`sys.boot_completed=1` at 143.65 seconds.

The operator-authorized Product 29 update was written to the identified MX500.
The installer checked all input digests, read back super, boot_a, init_boot_a,
vbmeta_a, EFI-SYSTEM, metadata and userdata, and retained the GPT. It recreated
userdata and grew ext4 to 32 GiB. The PS4 booted Android; after the launcher
investigation the operator requested `adb reboot` and confirmed that the
console returned to Orbis. Android is now off and ADB is unavailable by design.
Netconsole ended with `reboot: machine restart`; it has no later Android boot
records. Do not treat that as a new Android boot failure.

The offline review found a confirmed parcel-schema mismatch: Android 17 Shell's
`GroupedTaskInfo` writer omits the trailing `TaskIdToExtraInfo` object that the
locked Ruby launcher reads. The resulting null metadata crashes Ruby's recent
task preloader and leaves the Home surface black. A focused framework patch is
prepared at `patches/android17/ruby-grouped-taskinfo-extras.patch`. It passes
`git apply --check` against exact Android 17 r1 files fetched from the AOSP
source MCP in an isolated fixture. The patch is now applied in the build checkout.
WindowManager-Shell-shared and WMShellUnitTests built. Device tests remain
pending. The MX500 is on the laptop with fresh 32 GiB data and 64 MiB metadata.
Skip the first desktop image because it omitted the standard app layer.
Use the subsequent handheld_product.mk build only after packed verification.
The candidate keeps Product 29's booted kernel and selects the PlayStation 4
model, desktop resources, 160 dpi and batteryless AC mode. AAPT2 showed
“About device” in the newly linked Settings resources. Verify the displayed
title, model and default device name after installation. The packed verifier
checks the standard app APKs and the AOSP FULL user rules. Confirm Camera
and Calendar appear for the foreground owner and open from Ruby's drawer.
Check USB camera capture separately from app visibility.
Then retest Home, app drawer, input, idle/wake and the remaining hardware
checks on a clean Android boot.

### Product 29 desktop and radio evidence

The retained Product 29 crash buffer contains 34 Ruby launcher
`UiThreadHelper` exceptions during repeated recent-task loading. The earliest
signature is `NegativeArraySizeException: -1` in
`TaskIdToExtraInfo$Creator.createFromParcel`; later failures dereference a null
`TaskIdToExtraInfo.info`. The parcel reader then reaches
`IRecentTasks.getRecentTasks` and Ruby's task-thumbnail preloader. No
system_server, SurfaceFlinger or Watchdog failure is recorded in that buffer.
This directly supports the Shell parcel mismatch as the Home failure.
REA decompilation of the locked launcher confirms its expected payload is a
count followed by task IDs and `ExtraTaskInfo` values (`long lastFocusedTime`,
`float cornerRadius`). The proposed writer matches that byte order. Android 17
already parcels `TaskInfo.lastActiveTime`, which supplies the timestamp in the
patch. This verifies the schema against the shipped reader; it does not replace
the required compile, unit test or PS4 runtime check.

`eth0` had DHCP, routes and DNS, and Android recorded successful HTTP and HTTPS
204 validation. Setup's slow-network page therefore does not show an Ethernet
failure; the same session logged a failed Google check-in and missing Android
device ID. Wi-Fi remained disabled with no scan results, and the dump logged a
null framework `WifiHal`. Android 17's `WifiNative` explicitly supports a
fallback for devices without a supported vendor HAL: it takes the existing
interface from `wifi.interface`, then configures it through nl80211/wificond
and supplicant. Product 29 did not exercise this path because Wi-Fi was not
enabled. The kernel interface and board-calibration state were not captured in
Product 29; the MT7668 calibration file remains missing from checked inputs.
Bluetooth reported ON and had zero paired devices. These results do not
establish a hardware radio fault.

The embedded configuration extracted from Product 29's diagnostic bzImage
(`8c53c39a07df6e1c60f55c22ff41e2276f193d8fdf8b89fda97b9af676cd851a`)
has MT76X8, CFG80211, BT_MTK and BT_MTKSDIO built in. The firmware list
includes MT7668 SDIO code. Check what binds after boot. With Android running,
use `tools/capture_network_diagnostics.sh 10.0.0.21:5555 --enable-wifi`.
Compare the cached and post-scan results and their ages. A permission error
on the calibration file leaves its presence unknown. Verify association and
Bluetooth pairing separately. Keep network captures local.

One separate `scrcpy` attempt failed to create a `video/avc` encoder and then
aborted its own app process. This is a screen-streaming codec limitation, not
evidence of an Android framework or GPU crash. ADB screenshot capture was
available during that boot.

### Product 29 acceptance

1. Verify the packed system, AVB chain, boot arguments and kernel digest.
   Transfer the SSD only after orderly shutdown. Check its identity and mount
   state before the authorized clean install. No changes to the host drives.
2. Check `sys.boot_completed`, `init.svc.bootanim`, `service check search_ui`,
   the user 10 search provider and navigation mode. Confirm AC online,
   battery absent, level 100 and no question mark. Try Personal without
   a battery override. Check the offline path independently of Google check-in.
3. Run the [offline owner Home procedure](RUBY-DESKTOP.md#offline-development-home)
   on the verified development image. Product 29's launcher currently fails
   in recent-task parcel decoding, so do not treat this procedure as passed
   until the focused framework fix is built and verified.
   Confirm Home stays focused through repeated launches, mouse and keyboard
   input, local app search and idle/wake. Inspect crash and ANR buffers.
   Verify Wi-Fi scanning and association, Bluetooth pairing and Ethernet
   validation. Do not infer desktop FPS from boot flips.
   For a single network and radio capture after ADB is online, run
   `tools/capture_network_diagnostics.sh "$PS4_SERIAL" --enable-wifi`. It
   records the pre-toggle state, asks Android to enable Wi-Fi, waits eight
   seconds and captures Wi-Fi plus `wlan0` state again. Check scan results and
   association separately; the command itself does not prove either.

### Product 28 diagnostic result

The running vbmeta digest matched the diagnostic below. AMDGPU registration
returned zero around 6 s. Boot animation exited normally at 150.093 s
after 96.796 s. Android reported boot complete around 151 s and reached
Ruby welcome. A later black capture coincided with Android sleep. Wake
restored the welcome window and pixels. PowerManager recorded sleep after
121,006 ms of inactivity. With `svc power stayon ac`, the same welcome
window remained visible and focused 134 s after wake. No new crash or
sleep event appeared. Kernel DP clock-recovery errors
during modesets still warrant checking HDMI on physical wake.

After offline name and lock setup the console showed wallpaper alone.
SetupWizard's GoogleServicesWrapper requested
`com.google.android.gms.auth.GOOGLE_SERVICES`, which resolved to no
activity. Device provisioning and user 10 setup flags both remained zero.
Settings immediately finished. After the authorized ENG offline skip set
`device_provisioned` and user 10 `user_setup_complete` to 1, Settings drew
and retained focus. SetupWizard still held HOME. This proves access to a
normal Android application, not completion of the signed setup flow.

The taskbar crashed twice in the three-button controller and SystemUI had
two input ANRs. Neither repeated in the observed welcome-screen interval
after selecting gestures. Direct Home launch then produced six UiThreadHelper
crashes in `SearchUiManager.createSearchSession`. Returning to welcome stopped
those crashes. Product 29 adds a local provider and keeps the signed launcher.

Ethernet validated at 136.6 s and network time corrected the clock around
141.6 s. Check-in logged a missing device identifier. Google Play services,
Services Framework and Play Store were absent. Wi-Fi failed to initialize
the vendor function table. Bluetooth reached ON. The USB mouse generated
input events. Keyboard use and a usable desktop remain unverified.

### Product 28 diagnostic

Netconsole received no new bytes. Both Android ext4 filesystems had zero
mounts and the EFI partition digest matched the installed image. These
observations leave the precise failure point open. The original kernel
scheduled AMDGPU before the Ethernet driver and netconsole.

Products 27 and 28 used the same generated ACK 6.18.21 source path. The
embedded configuration differences were the removal of PS4_TRNG and the
unused PS4_CCP entry. The generated tree has local changes relative to
297a0452, so the path alone cannot establish identical source contents.

For the diagnostic build only, apply the [init order patch](../patches/kernel/diagnostic/ack-6.18.21-netconsole-before-amdgpu.patch)
on top of the no-SAMU PS4 kernel. The linked System.map places the MTS
driver at level 6, netconsole at 7 and AMDGPU at 7s. The registration
messages bracket pci_register_driver. A successful return alone does
not prove the GPU bound or that HDMI is working.

The diagnostic kernel SHA-256 is
`8c53c39a07df6e1c60f55c22ff41e2276f193d8fdf8b89fda97b9af676cd851a`.
Match the boot to vbmeta digest
`24470b9ca29fb3a1c719db92a0693d369aaf0f7a3acb3ef8f64621f584f322cf`.
AVB verified boot, init_boot and system. The updated boot_a, vbmeta_a and
EFI-SYSTEM partitions passed readback. The compact raw below still contains
the original Product 28 kernel.

### Original Product 28 image

The incremental `m -j6 droid` build completed successfully in 56m59s with
2,408 Ninja steps. The final image pass completed in 13m12s overall; its Ninja
phase took 3m01s and executed 31 incremental actions. It rebuilt `system.img`,
`vbmeta.img` and `super.img`, including the adapted Ruby animation at
`/product/media/bootanimation.zip`. The packed-product verifier passed, and all
121 host tests passed with the pinned kernel source and product output set.
The verifier reads the top-level VINTF manifest and its
`vendor/etc/vintf/manifest/*.xml` fragments; AOSP packages the Wi-Fi AIDL
declaration as a fragment, so checking only `manifest.xml` had produced a
false failure.

The first two image attempts omitted `OUT_DIR=out-ps4`, so AOSP used the
default `out` symlink to preserved BOOT28 `eng-out`; the first ran
`installclean` there and both failed at the missing staged-kernel dependency.
Neither changed the NVMe product output. A later pass used the correct NVMe
mapping and completed 10 incremental actions, but final inspection showed the
adapted animation had not been synced into the separate AOSP source tree. The
canonical product rule and 16 MB asset were synced before the successful final
pass. It explicitly used `OUT_DIR=out-ps4`, checked the output directory and
product path against NVMe, and bind-mounted both legacy outputs read-only. It
rebuilt `systemimage vbmetaimage superimage fastboot_info` only. The verified ACK
kernel remains staged with SHA-256
`367d0e578c03635b47ce08dde45d77c5c0154cbf0071cea6faf3bdc215dd9973`. The log is
`$HOME/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/product28-keys.log`.
The first animation build omitted PS4_ADB_KEYS. The generic verifier allowed
an unprovisioned image. The corrected Product 28 build restored that setting
and passed the explicit --expected-adb-key check against the laptop public key.
The private diagnostic loader keeps Product 27's netconsole parameters.
The compact raw image is 19,858,980,864 bytes with SHA-256
`02d90601aa6273213d13a9381eee4326234e44fcf5becb707b870f94eb5f8a43`.
The verified vbmeta digest is
`60e7dd1d8ca8d0c36c2289b2b311cc5b593bd5de647175775ac0e738d4a2f34e`.

Review the completed log with

```sh
tail -n 30 "$HOME/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/product28-keys.log"
```

The ACK 6.18.21 no-SAMU kernel compiled successfully and is packaged in the
new product output. Its `bzImage` hash is
`367d0e578c03635b47ce08dde45d77c5c0154cbf0071cea6faf3bdc215dd9973`; the
resolved config has no PS4 TRNG/CCP symbols and `nm vmlinux` has no PS4 SAMU
probe, Liverpool SMU/clock or PS4 TRNG/CCP symbols. `check_jni_registration.py`
and `git diff --check` pass.

Product 27 DropBox records identify two app crashes: SetupWizard dereferenced
a null `WifiManager`, and the Ruby taskbar read missing framework resource
`0x010501d5`. Product source now packages the Android Wi-Fi and Bluetooth
services and supplies the missing 2 dp resource. The packed verifier checks
the resource, radio binaries, features and VINTF declarations. The Wi-Fi
driver still lacks its board-specific MT7668 NVRAM record. Read-only
inspection of userdata confirmed `/nvram` is absent. The pinned driver
requires `/data/nvram/APCFG/APRDEB/WIFI`, a 512-byte
`WIFI_CFG_PARAM_STRUCT`; do not invent calibration values. Android service
packaging does not prove scan/connect or Bluetooth operation.

The early Personal/Work redraw had no concurrent GPU reset or HDMI retrain in
netconsole. Offline observations show `mCurrentFocus=null` at 182 seconds
alongside repeated taskbar crashes, followed by network/check-in around 231
seconds and SetupWizard's null-`WifiManager` crash at 247 seconds. The current
build fixes both app crash signatures; the next clean boot must verify that
the UI now stays visible.

### Startup and 60 fps evidence

Product 27 reached `sys.boot_completed=1` at 149.36 seconds. The stock AOSP
fallback logo ran at 12 fps from about 55 to 148 seconds; Android 17's
`BootAnimation::android()` explicitly sleeps to cap this fallback at 12 fps
to preserve CPU. This is separate from the desktop frame-rate target. From
180 to 1,450 seconds, the kernel recorded 58,336 post-boot page flips with a
16.72 ms median interval (59.81 Hz) and a 17.40 ms p90. This measures
scanout cadence rather than app-rendered FPS. It supports a 60 fps target but
does not establish desktop performance, and the trace includes occasional
missed frames.

The current source packages the Ruby Googlebook animation under
`/product/media/bootanimation.zip`. It retains the 60 fps source timing,
scales each frame proportionally from 1402×1800 to 841×1080, centers it on a
1920×1080 canvas, and loops the final segment until boot completion. The new
completed image output packages it; playback and actual animation cadence
still need a physical check.

DropBox has one SystemUI startup ANR at 171 seconds, after boot completion,
during a high-load interval. It did not recur in retained reports; collect
startup traces on the next boot rather than treating it as a confirmed code
defect. The old Boot 25 `libhwui` bitmap-copy crash is historical and fixed in
Product 26. The Product 27 AudioServer `SIGKILL` happened during orderly
shutdown, not as a crash. HDMI audio remains untested.

The completed `droid` log contains 1,269 AOSP `ErrorWhenNew` API documentation
diagnostics, all outside PS4-owned source, and no compiler failure. See the
[compiler diagnostics](BUILD-DEPRECATIONS.md) classification. The SSD's
settings contain no `icon_blacklist` entry, but the product's configured
battery-slot exclusion does not explain the earlier question-mark icon.
Identify its source after the clean boot before changing power reporting.

Product 28 was installed on the MX500. All seven partition payloads passed
readback. Fresh userdata was expanded to 32 GiB, metadata is 64 MiB, and
both filesystems passed checks. GPT was unchanged. The drive was flushed
and released for transfer. Confirm physical location with the operator
before selecting live or offline diagnostics. On the next boot check setup,
launcher stability, input, network validation and actual animation cadence.

## Product 27 physical checkpoint · 19 December 2026

Product 27 was previously installed on the MX500. Its five updated partitions passed
readback; package manifests and diagnostic EFI images matched. The compact
raw image is 19,858,980,864 bytes. Identify this image by vbmeta digest
`881e1b388e21a64bca61d8ae622fbf6b1abae9d66e642a1435831533329e9607`.
The MX500 was checked by model, serial, capacity and GPT. Its Android userdata
(32 GiB) and metadata (64 MiB) were freshly formatted as ext4 before the boot;
their filesystem labels and UUIDs matched, and fsck passed. The GPT and other
partitions were unchanged. This was the clean development-data policy in
effect, not a preserved user profile.

Product 27 reached `sys.boot_completed=1` at 149.36 seconds. ADB captured
Ruby's 1920×1080 “Hi there” screen and the later network/check-in setup page.
Selecting a setup path cleared and redrew the screen; setup later reported a
slow connection even while ADB worked over Ethernet. This was not an ADB
authorization failure. Local ADB reachability only proves the host can reach
the console; it does not prove a default route, DNS resolution or Android
Internet validation succeeded. Product 27's retained capture is primarily
netconsole and does not include Android DHCP lease, routes, DNS or
ConnectivityService state, so the cause remains open. The terms were not
accepted and setup did not reach a desktop.
During the early screen transition, SurfaceFlinger and system_server stayed
alive and netconsole showed no GPU reset or HDMI link retraining. This points
to an Android activity/surface transition, but does not yet explain the brief
black frame. A later bridge sequence at shutdown is not evidence about that
button transition.

On the next physical boot, while the slow-connection setup screen is visible,
run this read-only capture from the CachyOS laptop after the authenticated ADB
transport is online:

```sh
/home/majorxghost/ps4-android-platform/tools/capture_network_diagnostics.sh 10.0.0.21:5555
```

It records `eth0` link/address state, DHCP properties, routes, DNS-related
properties, neighbors, `dumpsys ethernet`, `dumpsys connectivity`, NetworkStack
state and recent Android logs. Output is stored outside Git under
`~/.local/state/ps4-android/network/`. Product 27's kernel log shows `eth0`
briefly at 10 Mbps half duplex, then down, then at 1 Gbps full duplex by 7.7
seconds. That settled before Android's later setup failure and does not
identify its cause. Check the DHCP gateway, DNS servers, validated network
state and captive-portal/reachability errors before changing Ethernet config.
Android 17's `EthernetTracker.getOrCreateIpConfiguration()` defaults an
unconfigured interface to DHCP, and `EthernetNetworkFactory` provisions it
through `IpClient`. That is the expected source path; the Product 27 capture
does not establish whether DHCP completed or produced a usable gateway/DNS
configuration.

The launcher separately crash-loops on `Resources$NotFoundException` for
resource ID `0x010501d5` in `TaskbarActivityContext`. Android 17 defines the
matching `indeterminate_progress_alpha_04` only in a round-watch resource
directory; the locked Ruby APK reads the same ID as a 2 dp desktop dimension.
A product framework overlay supplies 2 dp. The incremental
`m framework-res systemimage vbmetaimage superimage` build completed with exit
status 0. `aapt2 dump resources` confirmed `0x010501d5` resolves to
`dimen/indeterminate_progress_alpha_04` at 2 dp in the packed framework APK.
The updated image has not yet been booted on the console.

**SAMU correction.** The Product 27 kernel embedded `CONFIG_PS4_TRNG` and
ran the custom AMDGPU VMID 15 fault probe. The old checker only matched the
probe's expected log sequence; it did not prove SAMU hardware works on Linux.
That configuration violated the user's explicit no-SAMU direction. The
updated [no-SAMU patch](../patches/kernel/ack-6.18.21-ps4-no-samu.patch)
applies cleanly to the current generated ACK 6.18.21 source snapshot and
removes the TRNG/CCP Kconfig options, GPU VMID hooks, and SAMU-backed clock
and RNG objects while retaining the PS4 bridge and AC-only power driver.
Kbuild and the staged kernel completed successfully; the completed image pass
used its verified artifact. The obsolete probe checker and its test have been
removed from this repository.

The kernel reports `AC powered: true` and `present: false`, but the console
still showed a question-mark battery icon. The packed SystemUI APK contains
the battery slot in `config_statusBarIconsToExclude`. Offline settings review
found no `icon_blacklist` override, so the configured default should hide the
slot. The visible question mark may belong to a different component; verify
the clean boot and identify the view before changing power reporting.
Product 27 detected the MT7668 device, but `wlan0` remained down and the
Android Wi-Fi service was absent. The driver tried the missing
`/data/nvram/APCFG/APRDEB/WIFI` file; its firmware fallback expects a separate
board NVRAM record that is not present in the checked project inputs.
Bluetooth HCI firmware initialized, but Android's HCI service was absent. The
canonical product source now selects the AOSP Wi-Fi and Bluetooth services,
feature declarations and station-mode config; those changes still need an
incremental product build and hardware test. None of these observations prove
the radio hardware is faulty.

### Plan recorded at that checkpoint

1. Apply the no-SAMU patch to the selected ACK source and run `olddefconfig`.
   Confirm the removed config symbols and active SAMU call sites are absent,
   then compile the kernel and inspect its config and object symbols.
2. Finish the radio integration with a correctly sourced MT7668 board NVRAM
   record; do not substitute a raw EEPROM image for that driver structure.
   Build the Wi-Fi and Bluetooth services and verify their VINTF fragments.
3. Rebuild the affected boot and product image targets, check the framework
   resource, services, manifests, package and vbmeta, then update the
   authorized MX500 and verify its digest before booting.
4. On hardware, retest setup transitions, taskbar startup, screen stability,
   AC-only icon behavior, radio discovery and scans, audio, input and GPU
   queue/presentation logs. Do not treat one clean boot as desktop or
   sustained-graphics validation.

### Product 26 installed for console verification

The successful incremental pass took 13m19s. A later duplicate invocation
was interrupted. The boot, init_boot and system image hashes still matched
the successful pass. Independent packaging runs agreed on all slot hashes
and the diagnostic FAT. The SSD passed readback on super, boot_a,
init_boot_a, vbmeta_a and EFI-SYSTEM. GPT, metadata and userdata were
preserved. Identify this boot by the vbmeta digest
`4e3ce0394e9011499521c764533de1d2bf9e7ba0aeb91ddf4b911cf1c12e4063`.
Boot 26 was identified by this digest over ADB.

The diagnostic loader digest matches boot 25. Tombstones 29, 30 and 32
show Setup Wizard crashing in shared bitmap creation. Reports 30 and 32
also log a missing ashmem device. System UI independently aborted twice
(31 and 33) because HWUI required an internal panel to query wide color.
All five traces match the boot 25 libhwui build ID. A separate DropBox
report shows `system_server` exhausting its 16 MiB heap in AppOpsManager.
At 733.7 seconds init restarted the boot animation and killed Zygote.
System UI and MediaProvider also logged startup timeouts.

The PS4 product now selects memfd before Zygote starts and keeps the speed
compiler filters from the working build. The [HWUI patch](../patches/android17/hwui-shared-bitmap-hdmi.patch)
guards failed bitmap copies and selects the first physical display when
no internal panel exists. Composer continues to report HDMI as external.
The Android 4 GiB heap profile sets a 192 MiB growth limit and 512 MiB
maximum. The incremental image build passed. The packed image verifier
matched the rebuilt libhwui, authenticated ADB key, init actions and heap
properties. The host suite passed 117 tests with the two unmodified ACK files from
`297a0452`. The next console boot must verify that Setup Wizard draws,
System UI stays alive, and the keyboard and mouse work. Check the crash
buffer again after login, observe uptime beyond 15 minutes and measure
interactive frame timing.

## Historical checkpoints

**18 December 2026 · Android 17 · `ps4_android-cp2a-eng` · x86-64**

### Products 15 to 18: four zygote aborts, one cause

Every boot since product 13 reaches Android userspace and holds the kernel
indefinitely while `zygote` aborts about every 39 s. Four distinct
registration disagreements have been found, each read from a tombstone on the
console rather than inferred:

| # | Abort message | Fixed in |
| --- | --- | --- |
| 1 | `NoSuchMethodError ... Bitmap;.nativeSkipFromParcel` | product 14 |
| 2 | `Unable to find method <init>` in `register_android_graphics_ImageDecoder` | product 15 |
| 3 | `NoSuchMethodError ... ImageDecoder;.nDecodeBitmap` -- name matched, signature did not | product 16 |
| 4 | `Unable to find static method callPositionChanged2` | product 18 |

Product 16 was written to the drive and still looped; product 17 built no
partition images, so the boot recorded for it re-tested product 16. The fourth
abort was fixed in product 18, and that boot confirmed it: zygote survived
and `system_server` started for the first time. Product 17 did clear the
`RELEASE_17` annotation processor warning: zero warning lines across 61
recompiled framework shards, confirmed by `grep -c 'Supported source version'`
on the build log rather than by the processor source alone.

The checker that was meant to stop these reached the console with two of them
still in the tree. Its defects, the proof that it now reproduces the fourth
abort, and the 190-table sweep are recorded in
[Why the checker passed four aborts in a row](#why-the-checker-passed-four-aborts-in-a-row).

Live diagnosis is now possible: see
[A kernel-configured address for the diagnostic volume](#a-kernel-configured-address-for-the-diagnostic-volume).
Deferred, with reasons: the
[vold storage guard](#the-vold-ps4-storage-guard-rejects-every-disk), the
`zygote` `proc_pid_max` denial, and the `hal_audio_default`
`memfd:MessageQueue` denial, which crosses a Treble boundary.

### Product 14: the zygote abort on the 12:23 Pacific Baikal boot

The product 13 boot (`androidboot.vbmeta.digest`
`f706a483608f754e64dd905d786cd5d6fb6efe35c6c2cf25193c244e43411e5d`) confirmed
the product 13 service repairs and exposed one remaining blocker. In 305 s of
continuous kernel uptime, with no kernel restart:

- SurfaceFlinger started once and never aborted. `servicemanager` reported
  `Found mapper/minigbm in device VINTF manifest`. The 20 gralloc-mapper
  aborts of the 11:17 capture did not recur.
- Gatekeeper registered and stayed up.
- AudioServer no longer crashed on its own. Each of its 7 starts followed a
  zygote restart, which kills it by `onrestart`.
- `zygote` aborted 6 times with `SIGABRT`, about every 39 s, at 80.8, 119.7,
  158.9, 197.9, 236.9 and 275.6 s. `init` reported `process with updatable
  components 'zygote' exited 4 times before boot completed`.

The tombstones replayed from the SSD name the cause. `libhwui` aborts while
registering Bitmap's native methods:

```text
JNI DETECTED ERROR IN APPLICATION: JNI GetObjectClass called with pending
exception java.lang.NoSuchMethodError: no static or non-static method
"Landroid/graphics/Bitmap;.nativeSkipFromParcel(Landroid/os/Parcel;)V"
  #12 register_android_graphics_Bitmap(_JNIEnv*)+174 /system/lib64/libhwui.so
```

`frameworks/base/libs/hwui/jni/Bitmap.cpp` is locally modified and
uncommitted; `graphics/java/android/graphics/Bitmap.java` was not. The JNI
table registered `nativeSkipFromParcel`, changed `nativeCreateFromParcel` to
`(Landroid/os/Parcel;J)` and the constructor to `(JJJIIIZ[B…)`, and dropped
`nativeCopyAshmemConfig`, `nativeGetSourceId` and `nativeSetSourceId`.
Upstream Android 17 `r1` has `nativeSkipFromParcel` on neither side, so this
is a local adaptation, not a tree-sync skew. The Java half was completed
rather than reverting the native work:

- `Bitmap.java`: the constructor takes the native `sourceId` instead of
  calling the no-longer-registered `nativeGetSourceId`, which would otherwise
  throw `UnsatisfiedLinkError` for every bitmap; `nativeCreateFromParcel`
  gains its `long`; `nativeSkipFromParcel` is declared; `UNDEFINED_BITMAP_ID`
  matches `libs/hwui/hwui/Bitmap.h`.
- `HardwareRenderer.java`: the same diff also registered `nEnableOopr` and
  `nIsOoprEnabled` under `android/graphics/HardwareRenderer` with no Java
  declaration. `RegisterMethodsOrDie` aborts on the first missing method, so
  this would have reproduced the identical abort once Bitmap was fixed. Both
  are declared package-private, since error-prone rejects unused private
  methods.

`frameworks/native`, `frameworks/av` and `system/core` have no registration
changes, so the defect class is confined to hwui. `Paint.cpp`'s added
`nGetRunCharacterAdvance` matches the existing Robolectric overload.

**Built**, not yet boot-tested. `framework-minus-apex` and `libhwui`
returned 0; the rebuilt `framework.jar` dex contains `nativeSkipFromParcel`,
`nEnableOopr` and `nIsOoprEnabled`, and `libhwui.so` registers the same
three. No compiler diagnostic names either changed file.

To keep this class of defect out of a boot, `tools/check_jni_registration.py`
compares every `JNINativeMethod` table with its Java class and now runs in
`tools/build_product.sh` before Soong. It reports the exact file and line,
and reproduces this failure when the declaration is removed. 86 host tests
pass.

Two denials remain open and were deliberately not changed. `zygote` reading
`proc_pid_max` is denied upstream too (only `dumpstate`, `shell` and
`incidentd` are granted it), so it is benign. `hal_audio_default` writing
`memfd:MessageQueue` on generic `tmpfs` is real: `vendor/hal_audio_default.te`
never calls `tmpfs_domain()`, so the HAL cannot write its own FMQ. That
breaks the audio data path, not the startup menu. The narrow fix follows
`device/sony/ps4/sepolicy/ps4_composer.te`, but the client is a platform
domain while the type would be vendor-defined, so it needs its own review.

`CONFIG_NET_KEY=y` and `CONFIG_SUSPEND=y` are set in the built kernel, so the
earlier `synchronizeKernelRCU failed: -97` system_server failure does not
apply. The `/sys/power/state` write failure in the log is an `onrestart`
command and is harmless. SAMU remains one kernel event per boot with no
established link to the Android aborts.

### Product 13 repair

Both incremental builds passed on the preserved NVMe output. The first
pass built the vendor audio APEX and SELinux policy in 33m19s. The final
pass took 14m12s and included the seeder override and the
[audio bounds patch](../patches/android17/README.md#audio-range-checks).
The [image and policy targets](../BUILDING.md#incremental-image-build)
completed at 12:14 Pacific with exit code 0. VINTF reported `COMPATIBLE`
after reading the extracted audio manifest. The local log covers both runs.

```sh
tail -n 30 -F "$HOME/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/product13.log"
```

All 77 host checks passed with the pinned ACK sources required, as did
the nine graphics tests and the Mesa provenance check. Android 17's
generated XML parser read the primary, remote submix and Bluetooth modules
and the 48 kHz stereo route. That host test cannot establish PCM playback.

The compiled policy passed 11 access checks for the graphics, audio and
key services. All six PCI identity labels are present in vendor CIL.
The final `system.img` is 1,270,591,488 bytes. Identify a new boot by
`androidboot.vbmeta.digest`
`f706a483608f754e64dd905d786cd5d6fb6efe35c6c2cf25193c244e43411e5d`.

### Product 13 storage and retest

Both packaging runs produced the same 19,858,980,864-byte compact image,
SHA-256 `9ab659b9891256ac19528e730dee89e651b92431a4c96d337894d6cf10e2e204`.
The private diagnostic FAT matched on both runs. The verifier checked
both loader configurations, the AVB signatures and system hashtree,
the EROFS payload, all three LP copies and the system extent. On a scratch
file the host prepared a target-sized GPT, expanded the seed to 32 GiB,
checked ext4 and confirmed that a second resize made no change.

At 12:18 Pacific the designated external MX500 passed full readback of
`super`, `init_boot_a`, `vbmeta_a` and `EFI-SYSTEM`. The original `boot_a`
already matched. Both the FAT command line and the first 3,328 bytes of
`vbmeta_a` matched the new digest. GPT, metadata and userdata were left
in place. The updater checked their identities and sizes, flushed writes
and confirmed all partitions were unmounted. See `work/product13-ssd.log`
and `work/boot13/revisions.json` on the build host. The next step is one
controlled PS4 boot. No product 13 startup-menu result has been recorded.

### 11:17 Pacific physical test on Baikal

The matching product 12 boot reached writable `/metadata` and `/data`.
The resize action exited successfully on the existing 32 GiB filesystem.
That exercises the already-sized path. First-boot expansion of a compact
seed still needs its own console test. The capture shows at least 210 seconds
of continuous kernel uptime. Android services restarted repeatedly. The
startup menu was not confirmed.

Journal replay on a temporary copy of userdata recovered 20 SurfaceFlinger
aborts from a missing gralloc mapper and 19 AudioServer crashes at the
missing HAL callback. The [diagnosis](BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts)
covers the PS4 service and PCI labels, audio APEX, software Gatekeeper,
KeyMint and delayed RNG startup. The two VMID 15 faults in this boot occurred during the then-present, now-
prohibited SAMU probe. Those messages did not prove SAMU worked under Linux
and must not be treated as current hardware-RNG evidence. Product 27 also
carried that unsupported path; the pending no-SAMU kernel correction is
described above.

Product 13 needs a fresh capture with its own vbmeta digest. Check
the mapper lookup, stable SurfaceFlinger and AudioServer, Gatekeeper,
standard Android PRNG startup, HDMI output and the startup menu. An early attempt at DP
clock recovery failed before the bridge reported success. UprobeStats
rejected three optional tracing objects. Storage telemetry and discard
tuning encountered sysfs denials. These remain separate observations.
Keep the PS4 storage guard in place.

### Earlier product 12 build and installation

The first boot failed to locate the first-stage fstab. With that corrected,
the next boot mounted the verified system image and switched root. Second-stage
init found neither device import. Android reached post-fs-data without a
writable `/data`. The 140-second capture shows repeated `keystore2` aborts
and no second kernel start. Missing KeyMint and failed mounts are separate
findings. The abort reason still needs a fresh trace.

**Superseded repair.** The ramdisk-only rc was lost on the root switch.
The earlier three-slot update also left a stale loader ramdisk and vbmeta
digest on FAT. Do not boot or distribute that mixed set. The updated product
puts the mount actions in `/system/etc/init`, creates `/metadata`, labels
nested ODM context files, and includes AOSP software KeyMint and Gatekeeper
in eng. The software services offer no hardware-backed key protection.
See the [packaging and boot checks](BOOT-INTEGRATION.md#current-gate-status).

The incremental `ps4_android-cp2a-eng` build passed in 16m55s on the
preserved NVMe output with the same ACK 6.18.21 kernel. The command in
`work/product12.sh` ran `m -j6 bootimage initbootimage systemimage vbmetaimage
superimage userdataimage fastboot_info`. Logs are in `work/product12.log` and
`work/product12-package.log`. Input revisions and hashes are recorded in
`work/ps4-build12/revisions.json`. The host suite passed all 71 tests with
the two pinned ACK files from `297a0452`.

- Both packed fstabs and both init files match source. Verified the EROFS
  mount points, nested policy labels, software HALs, Ruby locks, Mesa
  payloads, v4 containers, development AVB signatures and hashtree. All
  three LP copies locate the same 1,213,849,600-byte system at sector 2048.
- Both packaging runs reproduced the same 19,858,980,864-byte private raw
  image, SHA-256 `cb3bb41b338120610a119a0d7aa3d0170a44dcbd3702a530be1090fb6ba48975`.
  This checks packaging reproducibility from fixed product inputs. It does
  not demonstrate a reproducible clean build. A scratch target prepared
  from that image passed GPT checks. Its 1.75 GiB filesystem grew to
  32 GiB offline, passed e2fsck and remained unchanged on a repeat resize.
  A plain copy of the compact file does not extend the GPT.
- The 11:17 capture matched `androidboot.vbmeta.digest`
  `32ca619309787dc4cd3d5e267b168c2d57eb4811f0ed735f93d2f53086b66653`.
  The diagnostic FAT includes the private netconsole route. The compact
  release image omits it.

**Initial repair, 18 December at 11:14 Pacific.** On the authorized MX500, readback matched all of `super`, `init_boot_a`, `vbmeta_a`,
`EFI-SYSTEM` and the previously blank `metadata`. The existing `boot_a`
matched. GPT and userdata were preserved. The host verified the FAT files,
the digest of the first 3,328 bytes on `vbmeta_a`, the partition table and
both ext4 filesystems. Writes were flushed and no partitions were mounted.
See `work/product12-ssd.log`. The test above used this installation.

Watch the next boot on the development host with

```sh
tail -n 0 -F ~/Documents/Codex/2026-12-17/files-pasted-by-the-user-the/work/ps4-netconsole-20261218.log
```

The [warning report](BUILD-DEPRECATIONS.md) separates graphics diagnostics,
upstream warnings and Java checks. Continue with the [next steps](#immediate-next-work).

## Product10 pre-flight

- Recreated both [overlays](../hardware/ps4/graphics/mesa/patches/README.md)
  from the pinned sources. Reapplication reproduced all 36 Mesa and 8
  minigbm files. Synced hardware and device trees passed source checks.
  The isolated-UID Gralloc4 lookup in frameworks/native now checks once
  instead of polling. Test service timing separately.
- Replayed saved commands in scratch storage. All 34 Mesa and 15 minigbm
  object commands passed without diagnostics. All 51 graphics steps
  (including checks on the old Mesa ELFs), 38 APEX policy tests, the
  vendor context check and host SELinux tests passed. The old graph's
  Treble labeling stamp only records a skip for the nested vendor layout.
- Reproduced missing vendor manifest and frozen framework allocator errors.
  With the Android 17 device manifest, compatibility matrix and allocator
  fragment assembled in scratch, all four VINTF checks passed. Android's
  zstd extracted 2098 settings and kernel release 6.18.21-ps4-boot-test+.
  Added vendor and ODM policy packages after finding the old image file
  list omitted them despite staged files being present.
- Replayed all 51 missing host zstd compilations, nine other native host
  links, 26 Go links, both Metalava stub generations, six current API
  comparisons, boot JAR package validation, release configuration and
  provenance generation. The merged module index parsed with 88,828
  entries. Three Gralloc4 variants were warning-free. The existing
  Android host init verifier from the preserved eng-out tree accepted
  both graphics service files individually. The combined scratch check
  below also covered framework and system init files.
- The relative product graph had 208,429 leaf inputs. Only the five
  Mesa files awaiting staging were absent. All 141 Mesa C++ commands
  passed the platform-header check (140 syntax checks and one object).
  All eight mapper imports matched the retained vendor libui.
- Replayed the new graph in scratch. Both framework services compiled,
  linked and installed. All four VINTF checks passed. The 2,720-entry
  system image passed the expanded payload checks including shipping
  API 37, board API 202604, both service labels and policy files. The
  preserved host init verifier accepted all 77 packed init files with
  their passwd and property contexts. This rehearsal used retained Mesa
  binaries. The earlier v4 boot and init_boot rehearsal also used retained
  inputs. Verify fresh images and the completed Mesa record separately.
  No physical test was run at that checkpoint.

Read [`requests.md`](../requests.md), [`AGENTS.md`](../AGENTS.md), the relevant skill, and the subsystem notes before continuing. This handoff records verified state; it is not evidence that an unbuilt feature works.

## Current engineering state

- The canonical product target is `ps4_android-cp2a-eng`, based on Android 17 / API 37. The PS4 repository is the platform integration layer; the full AOSP checkout and build outputs are separate.
- The active graphics design retains Composer3, DRM/KMS and minigbm/Android allocation. RADV/Vulkan is the preferred hardware-accelerated rendering path; RadeonSI/OpenGL ES remains the compatibility path. No parallel Vulkan display or allocation architecture is wanted.
- The product packages RADV, but product files reviewed so far do not select Vulkan for HWUI or SurfaceFlinger and do not declare Vulkan feature/version XML. Keep that state until the target GPU identity, Android-required API/extensions, buffer/fence interoperability and conformance are verified.
- The AOSP manifest pins Mesa `external/mesa3d` at `875160ed32cc5bc32777fa04870a0a57ed38c987` (`android17-release`). At that source snapshot, GFX6/GFX7 RADV documents Vulkan 1.3 outside Android strict mode; strict mode caps at 1.1. The build script pins strict mode and checks effective Meson options and mapper 5 source selection. Inspect the actual configuration record for each build. Source capability is not proof of PS4 execution.
- Android 17 loader gates for FIFO-latest-ready, present-id2 and present-wait2 were identified as `gpu.present_mode_fifo_latest_ready_ext2`, `gpu.present_id2_khr` and `gpu.vk_khr_present_wait2_gpu`. The staged cp2a system flag cache reports all three enabled and read-only. The product verifier now checks the packed cache and driver properties. PS4 runtime exposure, kernel support and buffer interoperability remain unverified.
- Vulkan/GLES rendering, dEQP and stable Android presentation still need hardware verification. Do not infer frame pacing, zero-copy behavior or hardware acceleration from source presence.
- Kernel and Android boot packaging remain independent gates. The active product build is now given the compiled ACK 6.18.21 artifact through the verified kernel handoff; the Baikal boot reached Android userspace and startup-menu acceptance remains open. Linux 7.3 is a separate experiment and must not be merged into that line by assumption. Ruby Desktop does not gate Kbuild or graphics work. Under [requests.md §7](../requests.md#7-kernel-boot-and-cpu-compatibility), Gate 2 uses actual product image builds for verification during integration.

- [Verification-only evidence](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records a historical byte-identical Android v4 pack/unpack test using a K27 kernel. It is not a product image or hardware test and does not supersede the current Gate 2 verification build.
- The legacy ACK patch applies to its pinned 6.18.21 base but produces a tree different from both the clean G02 commit and its dirty working tree. The historical [source reconciliation](BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15) records those differences. The current selected source, untracked firmware and built artifact are recorded in [GPU firmware evidence](PS4-GPU-FIRMWARE.md); preserve them and do not infer equivalence to either historical tree.
- Current ACK 6.18.21 `bzImage` is built with AMDGPU, the firmware loader and 39 embedded files. A read-only `.builtin_fw` comparison matched all payloads against the selected local inputs; 25 are PS4 GPU files. Nine blobs in an alternate local set differ from the embedded input hashes; provenance and applicability are unresolved. Do not replace or combine the sets. [GPU firmware and initialization evidence](PS4-GPU-FIRMWARE.md) records source revisions, paths, artifact checks and remaining hardware work.
- The isolated ACK patch-tree `olddefconfig` trial and corrected fragment checker pass for the candidate only. The external ACK 6.18.21 worktree has since been built as `6.18.21-ps4-boot-test+`; it contains local IOMMU changes and an untracked firmware directory, all of which must be preserved. See the [GPU firmware evidence](PS4-GPU-FIRMWARE.md) for source/output paths and artifact hash. Compilation does not validate IOMMU initialization, DMA isolation, GPU execution or boot compatibility. Product 13 selects Android's AIDL audio APEX and a PS4 output policy. Actual HDMI playback remains unverified. An older Android 6.12 reference comparison has 11 diagnostic mismatches; the pinned 6.18 references are empty. ICC access and SELinux still need review.
- Baikal source review exposed an additional isolation gate: in the selected ACK patch tree, `amd_iommu_detect()` bypasses normal detection when `ps4_is_baikal()` is true. If the loader selects `X86_SUBARCH_PS4`, early setup sets that flag before the later IOMMU allocation path. The 11:17 capture confirms PS4 early setup and the Baikal flag. The inherited IOMMU state remains unverified. Strict DMA settings and the candidate default-domain patch therefore do not establish IOMMU initialization or translated DMA on Baikal. Trace initialization and resolve this before making a Baikal security or boot compatibility claim; do not substitute identity DMA as a workaround.

The [Ruby compatibility review](RUBY-DESKTOP.md) identifies the four desktop entry APKs, Quickstep callbacks, distinct EC and serviceability parcel layouts and the native bridge profiles. The conditional desktop imports passed host selection and signature checks. Check the staged product graph, permission dependencies and installed bytes before claiming integration.

Android 17 requires serialized `onHotplugEvent` delivery and supports
callback reentry. Product10 compiled the Composer fix. Registration and
the event loop use `hotplugMutex_` to serialize notifications, release
the state lock before Binder calls and use `reportedSeq_` to avoid a
duplicate report. A callback that synchronously calls `registerCallback`
again can deadlock on the delivery lock. SurfaceFlinger was not observed
to use that pattern in the reviewed source. Test concurrent registration,
disconnect, reentry and shutdown. No link to a historical callback storm
has been established.

The PS4 EC hardware backing was adapted from legacy BOOT28 commit `729daaf76023b60efe95031fb653ee682917b84e` into `device/sony/ps4/ec`. Its fake-sysfs host test passes, including rejection of out-of-range temperatures and a missing LED brightness node without creating a file. It is a standalone library, not a registered or product-selected service. The legacy Binder server still needs review of VINTF stability, method and parcel behavior, service registration, narrowly scoped SELinux policy, and hardware/units before integration; the Java serviceability parcel is a distinct type. Android 17's stability header warns against manually claiming VINTF stability without equivalent versioned interface checks. No hardware behavior or Ruby runtime is validated by the host test.

## Product build checkpoint

The following sections record earlier builds. Use the [current checkpoint](HANDOFF.md#current-checkpoint) for active work.

### Earlier builds and migration

The four staged Ruby 17068098 APKs matched their input lock. The product
also selects the serviceability client JAR and shared-library declaration.
Verify the JAR and all four APKs in the final image. Desktop setup dexpreopt
remains disabled pending an accurate build-time class loader context.
The service implementation and runtime binding remain open.

The [product7 log](BUILD-DEPRECATIONS.md) ended with 18 unresolved imports
in RADV and EGL. Product8 linked against the vendor native-window ABI.
All five staged Mesa binaries passed direct Android ELF checks using the
product graph's inputs. Static export inspection confirmed RADV's `HMI`,
EGL's `eglGetProcAddress` and both GLES entry sets. The integrated Soong
graphics preflight succeeded in 31m11.75s. Product checks remain open.

The product8 predecessor of the [minigbm overlay](../hardware/ps4/graphics/mesa/patches/README.md#minigbm)
reproduces all five files used by product8. The new source check
passed against that checkout separately. The product8 invocation predates the
automatic check. The product10 overlay preserves those five files and
includes three further gralloc fixes.
Expect linear allocation without `libgbm_mesa.so`. No tiled path is claimed.

Product8 passed prerequisites and selected strict Android mode and mapper 5.
The user stopped the HDD `droid` run at 22:14 PST on December 16 to move
outputs to NVMe. Preserve `work/product8.log` and the HDD tree. The first
copy ended before the target directory and kernel arrived. Product9 resumed
the transfer. Check its mirror verification before trusting any copied file.
See the [warning patch history](../patches/android17/README.md) for subsequent edits.

The regenerated Kati graph selects Soong's x86-64 `init_first_stage` for
`ramdisk/init`, one of 12 ramdisk inputs. Check the packed archive after
`droid`. The AOSP checkout's local `system/core/init/first_stage_init.cpp`
change adds diagnostics conditional on `/boot28-debug-enable`. That marker
is absent from the inspected rule. The staged kernel matches the [ACK 6.18.21 artifact](PS4-GPU-FIRMWARE.md)
and its resolved configuration passed the PS4 ACK fragment check.

During product8 the PS4 product makefile was updated for the queued build.
Its historical SHA-256 was
`c78b7f2637c2fdc113296ddfd075c1f39b5c1999be7d962c4f1c1f750d266c48`.
Isolated Soong product queries kept all 693 package entries and added only
`ro.adb.secure=1` to the queried properties. Android 17's host property
tools and the product8 Soong extra variables confirmed the change.
Verify packed properties and runtime [ADB authentication](BOOT-INTEGRATION.md) separately.

The verification targets are v4 `boot.img`, `init_boot.img` and EROFS
`system.img`. The inspected graph had no PS4 first-stage fstab or enabled
board AVB configuration. Determine the real loader, mount and trust chain
before acceptance. Do not reuse legacy boot arguments.

### Product9 failure and resume (2026-12-17)

- **Command:** `ps4-product9-nvme.service` ran `work/droid-nvme.sh`.
- **Result:** `NVMe job exit 1` at 11:29:48 PST after 8h59m, with 127367
  steps done, 1 failed and 3010 remaining. No images were written.
- **Failed action:** `check_vintf_all_intermediates/kernel_configs.txt`.
  `extract_kernel.py` reported that it could not extract the kernel configs
  or release.
- **Cause:** the ACK 6.18.21 bzImage uses `CONFIG_KERNEL_ZSTD=y`. Android 17's
  `extract_kernel.py` only decompresses gzip, xz, bzip2 and lz4. The
  embedded configuration is present (`CONFIG_IKCONFIG=y`).
- **Fix in the AOSP checkout `build/make`** (local and uncommitted; the
  originals are saved outside the tree). The [replayable patch](../patches/android17/kernel-zstd.patch) covers both changes.
  - `tools/extract_kernel.py` adds a `zstd -d -c` entry for magic `28 b5 2f fd`.
  - `core/Makefile` passes `zstd:$(HOST_OUT_EXECUTABLES)/zstd` next to `lz4`.
    That is AOSP's own `external/zstd` host binary; it is not on the build
    `PATH` allowlist.
  - The pre-existing local `core/config.mk` change is untouched.
  - Run against the staged kernel, the patched script extracts 2098 config
    lines and release `6.18.21-ps4-boot-test+`. The config shows
    `CONFIG_IOMMU_DEFAULT_DMA_STRICT=y`.
- **Sync:** the repository's `hardware/ps4/composer`, `hardware/ps4/graphics`
  and `device/sony/ps4/sepolicy` were synced into the AOSP checkout. A
  backup of the previous copies is at
  `~/ps4-sync-backups/aosp-ps4-before-sync-2026-12-17.tgz`.
  `ps4_android.mk` was unchanged and matched.
- **Resume:** started at 11:32 PST as `ps4-product9-nvme-resume.service`,
  running the same script against the same NVMe output. Nothing was cleaned
  or reset.
- **Stopped:** the resume was stopped at 11:54:51 PST on the user's request,
  at 1405/137105 steps, after it began recompiling everything.

### Every build recompiles from zero: root cause (2026-12-17)

- **Symptom:** the earlier absolute-path Siso builds started with
  `deps_log ... paths=0, deps=0` and recompiled C/C++ steps. The log
  shows `need failed to load deps: missing deps in depfile/depslog`.
  `.siso_deps` stays at 16 bytes, an empty legacy header, for the whole run.
- **Cause:** `OUT_DIR=/mnt/boot28/ps4-native-06a5fc8/out` is absolute and
  outside the source tree, so every ninja output path is absolute. Siso
  v1.5.8 (`prebuilts/siso`) records no header dependencies for absolute
  output paths.
- **Reproduction:** [`tools/siso/deps_abs_vs_rel.sh`](../tools/siso/deps_abs_vs_rel.sh) is a two-file toy build, run under the
  exact nsjail flags soong_ui uses.
  - With absolute output paths, every rebuild recompiles 2 of 2 files and
    the deps log stays at 16 bytes.
  - With relative paths, a no-change build runs 0 steps, a header edit
    rebuilds 2, and the deps log grows.
- **Ruled out:** nsjail, bwrap, the separate output mount, `remote: true`
  in the siso step config, failed runs, the recompact path, and the local
  Soong `--config_repo_dir` change.
- **Fix:** build with a relative `OUT_DIR` inside the checkout. Do not use
  the default `out`, which is the legacy BOOT28 symlink. Bind the NVMe tree
  at `out-ps4`. The switch invalidated earlier absolute-path commands.
  The [current checkpoint](HANDOFF.md#current-checkpoint) records dependency reuse
  across invocations. A first run of a new target can still report missing
  dependency records for objects that have never used the relative path.

## Repository review and fixes (2026-12-17)

A whole-repository review covered seven areas. Each finding was then
checked by a separate reviewer: 19 were confirmed, 16 judged plausible
and 4 refuted. All 35 confirmed and plausible findings were addressed in
the working tree. A separate reviewer then checked each group's diff.
None of this is in the product9 build, which compiles the AOSP tree's
own copy of `hardware/ps4` and `device/sony/ps4`.

- **SELinux:** `file_contexts` entries now match `/(vendor|system/vendor)`,
  because vendor is nested in `system.img`. The vendor DT_NEEDED closure of
  Mesa EGL/GLES/Vulkan and `mapper.minigbm.so` is labeled
  `same_process_hal_file`. The minigbm allocator service is labeled
  `hal_graphics_allocator_default_exec`. `checkfc` accepted the file against
  the product's `precompiled_sepolicy`. `verify_product.py` now reads the
  packed labels from `system.img` and fails closed.
- **Composer:** `onrestart restart surfaceflinger`; bounded reprobe after
  transient HDMI discovery errors; startup without a display; a retained
  present when no client target is staged; a fatal restart after sticky
  DRM event errors; createClient waits for the previous client's DRM
  release; per-display state is cleared on disconnect; the allocator
  lookup waits for registration. Hotplug delivery stays serialized
  through `hotplugMutex_`.
- **KMS:** an `-EINVAL` page flip falls back for one frame only;
  `ps4_disable_hdmi` always disables; ADDFB2 drops the modifier flag only
  for LINEAR when `DRM_CAP_ADDFB2_MODIFIERS` reports 0; `edid_test` runs.
- **Mesa/minigbm:** `build.sh` always checks the minigbm overlay, uses
  the platform libc++ headers, removes stale output and writes the build
  record last. `provenance.py` sees hidden index flags, ignored files and
  global attributes. At review time the Mesa and minigbm overlay patches and their pins
  were unchanged. Dormant GBM and plane-order defects are guarded and
  documented instead. The archived product8 record predates the minigbm fields.
  Both overlays were refreshed after review. The new product10 record
  passed `provenance.py --verify` for all five compiled libraries.
- **Kernel:** `check_fragments.py` rejects absent not-set symbols;
  `tools/kernel/check_cmdline.py` checks loader lines for arguments that
  disable isolation, including bootconfig. The Baikal
  `amd_iommu_detect()` bypass is addressed by the separate, unbuilt
  candidate `patches/kernel/ack-6.18.21-ps4-baikal-iommu-detect-candidate.patch`.
  The built patch and the kernel artifact are unchanged.
- **Product tools:** the kernel release comes from the packaged bzImage
  header, and `ro.*` overrides are checked across all loaded build.prop
  files.

Checks after the review fixes: `python3 -B -m unittest discover -s tools/tests -t .`
ran 67 tests OK (2 skipped; the IOMMU model needs `PS4_ACK_SOURCE` and
passes 22 tests with it). The CMake host graphics suite
(`-DPS4_GRAPHICS_HOST_TESTS=ON -DLIBDRM_SOURCE=<AOSP>/external/libdrm`)
passed 9 of 9. `composer_target_test` and `client_target_test` passed, also
under ASan and UBSan. The six changed Composer and graphics C++ sources pass
`-fsyntax-only` with the product's expanded Soong flags (`-Wall -Wextra
-Werror`). Reviewers mutation-checked the new tests against the old code.
See the [verification scope](#verification-scope) for the later run with the ACK source required.

Open items from the review:
- `adb_debug.prop` and the ramdisk property sources are not checked.
- Derived `ro.product.*` identity properties are not checked.
- The implicit-layout ADDFB2 fallback has not been confirmed on hardware.
- No host harness exists for `ComposerClient` or the service. Reprobe
  timing, fatal restart and createClient teardown need runtime tests.
  The service compiled and linked in the product10 prerequisite stage.
- The Baikal IOMMU candidate patch is unbuilt and needs Baikal evidence
  before it enters a product kernel. Capture the real loader command line
  and run `check_cmdline.py` against it.
- The product 12 checks subsequently verified the packed SELinux labels. The Baikal test exposed two additional service-manager labels.
- In-process KMS reopen is not implemented; the service restarts instead.
- The Baikal candidate needs IVRS and firmware evidence before it is built.

## Immediate next work

1. **Test the repair on Baikal.** Capture a single boot, check its vbmeta
   digest and confirm that Gatekeeper publishes its shared secret, the RNG
   comes online, and AudioServer and SurfaceFlinger stop restarting.
   Record the first visible Android frame and whether the startup menu
   appears. Review any later GPU fault separately.
2. **Resolve firmware qualification.** Preserve the compiled kernel and both
   local firmware sets. Trace provenance and Gladius A/B selection for all
   three target families before selecting or replacing blobs. Record physical
   PCI identity and AMDGPU firmware/IP-block probe evidence.
3. **Validate graphics per hardware family.** Keep RADV prioritized and
   RadeonSI/GLES available. Obtain truthful driver-reported Vulkan
   API/extensions and run targeted rendering, memory, synchronization,
   presentation and Android conformance checks on Aeolia, Belize and Baikal.
   Do not force HWUI/SurfaceFlinger Vulkan or publish feature XML before those
   checks pass.

## Authorization and validation boundaries

Check space before and after builds and take corrective action if low. Preserve the active outputs, images, caches and verification records. Keep binaries and proprietary inputs out of Git. See `requests.md` §6.

- QEMU is authorized for focused, secondary verification; it cannot establish PS4 GPU, HDMI, southbridge or physical display behavior.
- The user authorized the designated external SSD and the PS4 startup-menu test.
  Reidentify the target by its stable serial and GPT before any write.
  Keep that identifier in the private local record. Device names can change.
- The current physical-test scope remains the Android startup-menu milestone.
  The flash itself is not evidence of a successful boot. Do not expand this
  test into unrelated storage, full desktop or performance testing.
- Label each result as implemented, built, host-tested, virtually validated, boot-tested, physically validated or measured, with its exact scope. See [`docs/ARCHITECTURE.md`](ARCHITECTURE.md), [`docs/BOOT-INTEGRATION.md`](BOOT-INTEGRATION.md) and [`BUILDING.md`](../BUILDING.md).

## Verification scope

The [current checkpoint](HANDOFF.md#current-checkpoint) lists host and physical evidence
separately. IOMMU unit tests use mocked devices. No desktop session,
accelerated Android rendering or HDMI playback has been confirmed on the
current product.

### The vold PS4 storage guard rejects every disk

`system/vold/Ps4StorageGuard.h`'s `AllowDisk` establishes disk identity by
requiring that `/oem` is the `GBRUNCH` partition and `/vendor` is the
`GBVENDOR` partition:

```c
if (stat("/oem", &oem) != 0 || stat("/vendor", &vendor) != 0 ||
    ... || oem.st_dev != oemDev || vendor.st_dev != vendorDev || ...) {
    *reason = "BOOT28 disk identity unavailable or inconsistent";
    return false;
}
```

Both partitions exist in the 33-partition layout, but this product does not
mount either one. `device/sony/ps4/fstab.android-desktop` mounts `/system`,
`/boot`, `/init_boot`, `/vbmeta`, `/data` and `/metadata`, and nests
`vendor`, `product` and `system_ext` inside `/system`, so `stat("/vendor")`
reports the system image's device and the comparison can never hold.

The first condition therefore always fails and the guard denies every disk:

```
vold: PS4 storage guard: rejected /devices/.../block/sdb: BOOT28 disk identity
unavailable or inconsistent
```

The boot disk stays protected, but through the identity check failing rather
than through the `"protected BOOT28 disk"` branch written for it, and no
external USB disk can ever be admitted either.

This does not block boot: `/data` and `/metadata` come from the first-stage
fstab, not from vold. It is left unfixed on purpose while the zygote abort is
being bisected, because the guard decides which disks vold will admit and a
change to it belongs in its own reviewed step, not folded into a boot fix.

The fix is to identify the boot disk from the partitions this product actually
uses -- `super`, `userdata` and `metadata` sharing one parent disk -- instead
of from `/oem` and `/vendor` mount identity, keeping the deny-by-default
behaviour and the whole-disk USB test that follow it.

### The fourth zygote abort: callPositionChanged2

`register_android_view_RenderNode` aborted the runtime with

```
Abort message: 'Unable to find static method callPositionChanged2'
```

`android_graphics_RenderNode.cpp` looks the method up with fourteen
parameters, passing `isRotated90or270(transform)` after `shouldDisableClip`:

```c
gPositionListener.callPositionChanged2 = GetStaticMethodIDOrDie(
        env, clazz, "callPositionChanged2",
        "(Ljava/lang/ref/WeakReference;JIIIIIIIIIIZZ)Z");
```

`RenderNode.java` declared thirteen. AOSP `android-17.0.0_r1` has thirteen on
both sides, so the extra argument is this tree's deviation and the Java
declaration was adapted to it, as for `ImageDecoder`. Nothing on the Java side
consumes a rotation flag -- `PositionUpdateListener.positionChanged`,
`RenderNode` and `SurfaceView` all stop at `shouldDisableClip` -- so the
parameter is accepted and not forwarded, leaving positioning behaviour
unchanged.

### Why the checker passed four aborts in a row

`check_jni_registration.py` reported no problem for this file while the tree
was in the state that aborted. Five defects in the tool, found by following
each false result back to its cause:

1. `_java_class_of` matched only a string literal in `RegisterMethodsOrDie`.
   Forty-four files in `libs/hwui/jni` and `core/jni` name their class through
   a constant (`RegisterMethodsOrDie(env, kClassPathName, ...)`), so none of
   their constructor or method-ID lookups were ever checked. RenderNode is one
   of them.
2. A lookup whose name existed was accepted without comparing its signature,
   so a registration taking fourteen arguments matched a thirteen-argument
   declaration. This is the defect that let the fourth abort through.
3. Nested classes such as `RenderNode$PositionUpdateListener` resolved to no
   file and were skipped silently.
4. Constructor arity was taken from the registered class rather than the
   variable's own class, reporting `ImageDecoder$DecodeException`'s
   constructor against `ImageDecoder`'s.
5. `_NATIVE_DECL` required annotations to follow `native` immediately, so
   `private native final @NonNull PlaybackParams native_get_playback_params()`
   read as undeclared.

With those fixed, reverting the Java change reproduces the hardware abort:

```
android_graphics_RenderNode.cpp:909: looks up 'callPositionChanged2' taking 14
argument(s) "(Ljava/lang/ref/WeakReference;JIIIIIIIIIIZZ)Z" but
RenderNode.java declares it with [13]
```

A sweep then covered every table in `libs/hwui/jni`, `core/jni` and
`media/jni` against the Java class each table registers against: 190 tables,
no problems, plus the three `MessageQueue` variants checked individually. The
sweep reads each `JNINativeMethod` array separately, because a file may hold
one table per class -- `ColorFilter.cpp` holds six -- and comparing a whole
file's registrations against one class reports every other class's methods as
missing.

### A kernel-configured address for the diagnostic volume

adbd runs from about 14s into every boot and listens on `tcp:5555` and
`vsock:5555`: with no USB gadget, `main.cpp`'s `else if (!is_usb)` branch
takes `DEFAULT_ADB_LOCAL_TRANSPORT_PORT`. It was still unreachable, for two
reasons. `/data/misc/adb/adb_keys` was empty, and with `ro.adb.secure=1` and
no UI to approve the prompt every connection was rejected; the host key is now
installed there, labelled `adb_keys_file`. Second, the interface had no
address at all: Android assigns addresses from `ConnectivityService` inside
`system_server`, which never starts while zygote is crash looping. netconsole
works regardless because it is raw one-way UDP from the kernel.

`package_ps4.py --static-ip` now appends a kernel `ip=` argument to the
diagnostic volume only, so the kernel configures the interface before Android
runs. autoconf is restricted to `off` or `none`: `dhcp`, `bootp`, `rarp` and
`on` make the kernel wait for a reply before continuing to boot. `ip=` is also
rejected in the product boot header, where it would collide.

## Boots 18 to 22: from the restart loop to a display and a surviving system_server

Each step below was found from a console log, a crash report or a dropbox
entry read off the drive, not inferred.

| Product | Boot result | Cause found | Fix |
| --- | --- | --- | --- |
| 18 | zygote survived all four JNI aborts. `system_server` died at about 125 s. | No health HAL, and `BatteryService` rethrows `NoSuchElementException`. | `android.hardware.health-service.example` added to the product. |
| 20 | SurfaceFlinger aborted about every 5 s from 18 s into boot. | The composer advertised a `BGRA_8888` client target. Skia's GL backend maps no BGRA `AHardwareBuffer` format (`AHardwareBufferGL.cpp`), so texture creation fails with `format:5`. | Reverted to `RGBA_8888`. The suggestion had been taken from an audit without checking Skia. |
| 21 | Boot logo on the TV. `system_server` died at 133 s on every cycle. | `HintManagerService.<init>` reads `mSupportInfo.headroom` without a null check, and `mSupportInfo` is only set when an IPower service exists. | `android.hardware.power-service.example` added. |
| 22 | `system_server` survived to about 296 s, then the framework Watchdog killed it. | The image held no precompiled code at all. The eng default `OVERRIDE_DISABLE_DEXOPT_ALL ?= true` in `runtime_libart.mk` disables every build-time dexpreopt and on-device dexopt, so `system_server`, the framework and the apps ran in the interpreter. The Watchdog's "blocked in handler on main thread for 15s" report showed the main thread runnable and busy inside `startOtherServices`. | `OVERRIDE_DISABLE_DEXOPT_ALL := false` in `ps4_android.mk`. The image now carries 20 boot images and 304 odex/vdex files. |

### Scanout of an RGBA client target

The legacy DCE8 display path (`dce_v8_0`, selected because `amdgpu_dc`
returns false for Liverpool and `amdgpu_dm` has no `CHIP_LIVERPOOL` case)
scans out only `ARGB8888` and `XRGB8888`. minigbm maps the HAL's
`RGBA_8888` to `DRM_FORMAT_ABGR8888`, and Skia accepts no BGRA target, so a
channel swap is unavoidable. `scanout.c` now routes `ABGR8888` and `XBGR8888`
client targets through a converter: a dumb buffer is created and registered
as `ARGB8888`/`XRGB8888`, and each frame is copied from the dma-buf with the
red and blue channels exchanged (SSE4.1 streaming loads and stores, with a
scalar fallback for unaligned rows) between `DMA_BUF_IOCTL_SYNC` calls. The
converter is released with the client target, after `RMFB`. Host tests cover
the byte-level swap for both formats, the sync calls, teardown order and
rejection of a layout that does not fit. Page flips ran at about four per
second in boot 21; the cost of the copy has not been measured separately.

### Other changes in these products

- `mem=5G` was removed from the kernel command line. It is an address cap, not
  a size, and on this memory map it dropped the 3 GiB of RAM above 4 GiB. Boot
  22 showed about 2 GB free in the DMA32 zone and 561 MB in the Normal zone.
  `boot_a` is now written by the flasher, because the loader reads the command
  line from the `boot.img` header.
- `service.adb.tcp.port=5555` is set in the product so adbd listens on TCP.
  The console answered ping and ARP but dropped TCP while `system_server` was
  not yet registering the ethernet network.
- The audio FMQ memfd is labelled with a device-owned type
  (`ps4_audio_fmq_tmpfs`, via `type_transition ... tmpfs:file`).
  `policycap memfd_class` is not declared in AOSP policy, so `memfd_file`
  rules would be inert, and `se_freeze_test` freezes the public policy at
  202604, so a new public type fails the build.
- bootanimation may `getattr` the graphics device node. This removed 92
  denials per boot.
- Feature permission XMLs for ethernet, USB host, gamepad and the core
  hardware set are installed in the vendor partition.
- The host key is staged inside the tree for Soong's `adb_keys` module, which
  rejects paths outside the source directory.

### Historical ART selection issue through Product 32

`PRODUCT_ART_TARGET_INCLUDE_DEBUG_BUILD := false` has no effect from the
product makefile. `_import-node` clears every product variable before it
includes each node, so `runtime_libart.mk` reads its own empty value and the
`eng` rule selects `com.android.art.debug` (`libartd`). The Soong variable
reads `false` while the make side still installs the debug apex. Compiled
application code is unaffected, but the runtime's own work (class loading,
GC) is slower. If boot 23 is still too slow, the upstream-native remedy is a
`userdebug` build, which uses the release runtime.

### Process notes

- A flash was reported as complete when the chain had refused it: the staleness
  check had stopped on an unchanged `boot.img`, and the monitor printed the
  previous flash's log. The check now covers `super`, `vbmeta` and the system
  image only, and every flash is verified by comparing each written partition
  against the fresh package, whose timestamp must be newer than the images.
- A file-watch filter that de-duplicated with `awk` buffered its output until
  the stream ended, so a `system_server` death produced no alert.
- Audit findings are checked against source before they are applied. Three
  were wrong: no HAL beyond health was fatal (the power HAL was), a missing
  init rc, and the BGRA client target.

### Next

Boot 23 carries the compiled image. Check that `system_server` passes
`RebootReadinessManagerService` and reaches `boot_completed`, that adb answers
on TCP once the ethernet network registers, and what the framework Watchdog
reports if it fires again. Remaining items: measure and tune the converter,
review the vold storage-guard denial, and decide on the `userdebug` variant.

## The 4 fps: measured, and why the copy was never necessary

Boots 21, 22 and 23 all flipped at the same rate. Measured from the
`amdgpu_display_crtc_page_flip_target` timestamps in the netconsole capture:

| Boot | Flips | Window | Median interval | p10 / p90 | Rate |
| --- | --- | --- | --- | --- | --- |
| 21 | 1449 | 20-406 s | 267.2 ms | 261.0 / 269.2 | 3.7 fps |
| 22 | 1195 | 19-334 s | 267.1 ms | 250.7 / 268.8 | 3.7 fps |
| 23 | 822 | 20-238 s | 267.3 ms | 260.3 / 269.1 | 3.7 fps |

Three independent boots agree to within 0.2 ms, and 266.7 ms is exactly
sixteen vsync periods at 60 Hz. The flips are therefore vsync-quantised: each
frame's conversion finishes somewhere between the fifteenth and sixteenth
vsync, so the flip always lands on the sixteenth. The watchdog report's CPU
table shows the composer at 93% of a core throughout, and a 1920x1080 client
target is 8.29 MB, so a read and a write per frame inside 267 ms is about
62 MB/s -- the order one expects from the uncached USWC memory minigbm
allocates for a scanout buffer. The three figures corroborate each other: the
per-frame copy is the limit, and nothing else is.

The copy should never have existed. `dce_v8_0_crtc_do_set_base` already
programs `DRM_FORMAT_ABGR8888` and `DRM_FORMAT_XBGR8888` by setting the GRPH
red and blue crossbars, so the display engine exchanges the two channels
during scanout for free. What rejected the format was the plane's advertised
format list. `drm_any_plane_has_format()` walks the planes on every ADDFB2,
found no BGR entry and returned `-EINVAL`. That is the `AB24` rejection
recorded against boot 19; the hardware had refused nothing.

### The kernel fix already existed and had never been built

The kernel tree already carried `ps4_crtc_init()` with `ps4_primary_formats`
advertising `XRGB8888`, `ARGB8888`, `XBGR8888` and `ABGR8888` on the primary
plane for `CHIP_LIVERPOOL` and `CHIP_GLADIUS`. It had never been compiled into
a shipped kernel. This was established by searching both images for the packed
four-fourcc array: present in a kernel built from that tree, absent from the
kernel the console had been running. Same method, opposite results.

Userspace was the other half. `ps4_import_framebuffer` routed every BGR target
straight to the converter without ever calling ADDFB2, so the kernel's plane
support would not have been exercised even once it existed. It now attempts the
direct import first and falls back to the converter only when ADDFB2 refuses.
ADDFB2 is the authoritative test of what the plane accepts, so the right path is
chosen at run time and an older kernel keeps working. Host tests cover both.

Neither half could have worked alone.

### Boot 24: a failed handoff, caused by building the wrong tree

Boot 24 never reached netconsole: white LED, zero bytes captured. The kernel had
been built from a source tree that is not the one this product uses -- it lacks
`PS4_TRNG` and `PS4_CCP` and has no PS4 crtc init -- and with GCC and GNU ld
instead of the Android clang and LLD the working kernel uses. The image grew
610 KB and silently lost PS4 drivers. Version banner, patch symbol and checksum
all passed on a kernel that could not boot, because none of those checks
compared the build against the kernel known to work.

The lesson is recorded as a rule: verify a kernel by diffing its extracted
config and its toolchain identity against the last kernel that booted, not by
confirming the change you intended is present.

### Rebuilding required recovering the built-in firmware

The working config builds 39 blobs into the kernel through
`CONFIG_EXTRA_FIRMWARE`, and no tree on disk still had them, so the rebuild
failed outright. They were recovered byte-identical from the working kernel's
own `.builtin_fw` section by parsing its name/data/size triples and resolving
each virtual address through the ELF program headers. They include the Liverpool
microcode the display path needs. Keep them: without them that tree cannot
rebuild its kernel.

### Boot 25: Android boots, and the frame rate improves 3.2x

The corrected kernel carries the plane formats, with a config that differs from
the booting kernel's extracted config by zero lines.

| Boot | Flips | Window | Median interval | Rate |
| --- | --- | --- | --- | --- |
| 21-23 | 822-1449 | varies | 267.2 ms | 3.7 fps |
| 25 | 1231 | 21-122 s, boot animation | 83.5 ms | 12.0 fps |
| 25 | 26 | after boot_completed | 16.42 ms | 60.9 fps |

Measure the window deliberately. The boot animation runs from 18.7 s to 122 s,
so a measurement taken across that span reports the animation's own render
cost, not the display pipeline's. The 83.5 ms figure is bootanim. After
boot_completed the intervals are 16.2, 17.1, 16.2, 16.4 ms and so on for 26
samples, against a 16.67 ms vsync: one flip per refresh. The per-frame copy is
gone.

That sample is bursts of flips against a static screen, so it establishes that
the pipeline flips at one vsync when there is content, not that a busy desktop
sustains 60 fps. A desktop measurement needs the black screen fixed first.

`sys.boot_completed=1` at 143.65 s, the first time the system has reached it.
`system_server` survived `PermissionPolicyService`, which had killed boot 23 at
about 160 s. The later Android runtime restart at 733.7 seconds is
documented in the current checkpoint. App crashes appear in the SSD reports below. ADB answers over TCP. The format
rejection is gone: no `could not create framebuffer`, no `unsupported pixel
format`, no `AB24`.

### Boot 25 defect: failed shared-bitmap creation crashed SetupWizard

After the boot animation exits the display is black.
`com.google.android.setupwizard` is the focused activity but `mCurrentFocus` is
null, because the process is crash-looping on SIGSEGV, `SEGV_MAPERR`, fault
address 0x88 on a read, in `android::bitmap::createBitmap` in `libhwui.so`,
reached from `Bitmap.asShared` through `Bitmap.createAshmemBitmap` and
`Bitmap_copyAshmem`.

The null was produced in `frameworks/base/libs/hwui/jni/Bitmap.cpp`:
`Bitmap_copyAshmemImpl` returns `NULL` when `bitmapCopyTo` fails, and
`Bitmap_copyAshmem` passes that result straight into `createBitmap`, which
dereferences it in `assert_premultiplied(bitmap->info(), ...)`. The SSD reports and the proposed fix are in the [current checkpoint](HANDOFF.md#current-checkpoint).
The PS4 HWUI patch guards the failed copy and selects the first physical
display when no internal panel exists; the matching image was built for
Product 26. Product 27 reached Ruby setup and retained no native tombstone.
Its separate SetupWizard and taskbar Java exceptions are recorded in the
current checkpoint and are addressed by the active product build.
