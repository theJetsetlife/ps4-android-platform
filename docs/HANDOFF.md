# Engineering handoff

## Current checkpoint

**December 22, 2026 · PS4 Slim (Baikal) · Android 17 · `ps4_android-cp2a-eng` · Product 38**

Product 38 unifies `codex/openbook-kernel-7.3` (`5ba7054`) with all physically
validated PS4 Slim fixes on `main` and builds cleanly with SELinux `Enforcing`,
AVB `Flags: 0` (dm-verity active), and all `sepolicy_neverallows` /
`apex_sepolicy_tests` passing.

| Artifact | SHA-256 / Digest |
| --- | --- |
| `vbmeta.img` AVB digest (`bootargs.txt`) | `345229c69f7386a73a2a88bf160b360a76e26c8cfce18c202549cfe773bae98e` |
| `vbmeta.img` file SHA-256 | `1847c1e157037aa43461a05a2ba44db66b805846e8d58a4f4d9df6e8c6890892` |
| `system` AVB Root Digest | `4da1252aa83325d04b143c3a11d5849ee857c392e95d5118a95bb53a4fb8a1b6` |
| Linux `7.3.0-ps4-boot-test+` (`#14`) `bzImage` SHA-256 | `5e80ee941da60450875a1b8d83c7dfa6fd939269100c954bf1ac9a52f90fb4a1` |
| `SystemUI.apk` SHA-256 | `96897bfca7119b00f20a0877af54b9a331c3aa7351a7f5c46f14dd95b737a862` |
| `VmTerminalApp.apk` SHA-256 | `8c0b427c19500163a405a0b22dd6f0daa097e1df5aac7aeac444f456e79abcc8` |

### Physically validated on PS4 Slim (prior Product 38 boot, SELinux Enforcing)

- **Linux 7.3.0 kernel**: SAMU + JailStation CCP (`CONFIG_PS4_CCP`, `CONFIG_PS4_TRNG`),
  `linux-ps4-7.3.4` GPU backports, HDMI HDA IEC958 unmute (`1002:9921`), and KVM/vsock.
- **Digitalis ARM64 native bridge**: Play Store `arm64-v8a` Minecraft Bedrock installed
  and ran with smooth hardware-accelerated 3D rendering on PS4 Slim.
- **Mesa3D Sea Islands / Liverpool GCN2 fixes**: 128 KiB/TCC L2 cache, 14-bit SDMA 2.0
  limits, and 2-SE VGT workarounds.
- **Audio & Media SELinux MLS (`sys.use_memfd=true`)**: Zero denials for app audio
  (`audioserver_tmpfs`), `mediaswcodec` (`system_server_tmpfs`), `platform_app`
  (`ps4_media_fmq_tmpfs`), and GPU `getattr`.
- **Ruby Login `knownSigner`**: Zero `LoginLauncherActivity` crash-loops.
- **AVF Linux Terminal**: Downloaded Ferrochrome `x86_64` image and booted `crosvm` on PS4 Slim.

### Newly built in this checkpoint (ready for State B console validation)

1. **HDMI 1-pixel top white line fix (`bzImage #14`)**: Eliminates redundant 3rd
   `amdgpu_atombios_dp_link_train()` in `dce_v8_0_encoder_dpms()` and adds
   `ps4_bridge_resync_mn864729_video()` (`TSRST_FIFOSRST | TSRST_VIFSRST` + `UPDCTRL`
   on VSYNC) so row `1079` cannot latch onto `y=0`.
2. **Clean-boot Setup Wizard fix**: `config_isMainUserPermanentAdmin=true` in
   `Ps4DesktopFrameworkOverlay` so `User 10` gets `FLAG_MAIN` (fixes `UserHandle cannot be null`).
3. **Ruby Desktop interaction fixes**: `DragEvent.getInputSource()` (fixes app-drawer ->
   desktop drag-and-drop crash) + full `IDesktopMode` transaction table (`13..20`,
   checking `IBinder.FLAG_ONEWAY` instead of `flags == 0`) for dock/drawer launches and Recents.
4. **System & VM audio SELinux**: Added `allow system_server audioserver_tmpfs:file`
   (`SoundPool`) and `allow crosvm_vu_snd audioserver_tmpfs:file` (Linux Terminal VM audio).
5. **Default-enabled Linux Terminal**: `VmTerminalApp` sets `android:enabled="true"` so
   Terminal appears in the app drawer immediately after clean wipes.

## Next console verification (State B)

1. Confirm clean-boot Setup Wizard completes without crashing (`User 10` has `FLAG_MAIN`).
2. Confirm HDMI output has no 1-pixel white line at `y=0` across cold boot and 5+ sleep/wake modesets.
3. Confirm Dock clicks, App Drawer clicks, App Drawer -> Desktop drag-and-drop, Recents,
   and Quick Settings all work cleanly with zero crashes.
4. Confirm HDMI audio works for both system `SoundPool` and apps, and zero `audioserver_tmpfs`
   denials appear in `logcat`/`dmesg`.
5. Confirm Linux Terminal (`com.android.virtualization.terminal`) is visible in the app drawer
   by default and boots `crosvm` with zero `crosvm_vu_snd` denials.

## Reproducibility & verification

Run from the repository root:

```bash
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
python3 -B -m unittest discover -s tools/tests
```

See [reproduce/README.md](../reproduce/README.md) and
[reproduce/product38/README.md](../reproduce/product38/README.md) for the full
source replay instructions and pinned patch checksums.

[Full history](HISTORY.md) · [Documentation index](README.md)
