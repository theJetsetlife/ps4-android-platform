# Engineering handoff

## Current checkpoint

**December 21, 2026 · PS4 Slim · Android 17 · `ps4_android-cp2a-eng`**

The last installed image is [Product 36](../reproduce/product36/README.md)
at platform commit `cf1878abf3a3f74d0882b149183814ab73665582`.
The loader initially showed a white light without a kernel capture. A retry
reached Android. The cause of the first failure remains unknown.

| Identify the test | Value |
| --- | --- |
| Booted vbmeta digest | `63fadbd55ac7c9f44bb359a315e384a38e3b474e9410d4742a9a78e5575ad97d` |
| ACK 6.18.21 bzImage SHA-256 | `eadceea70c3b86e1c2e2b99dd6f7eac92a66913dfaabcc52c0b0604772ce7885` |
| Product 36 SystemUI SHA-256 | `e682e428a43a06d3c75fd0e8c6a9787ec08a87c93b3bf6f947944c842bed9174` |
| Candidate SystemUI SHA-256 | `bcdb9fa35c30d274f26b8f2603066364730cb9d82294ec1c097d04cb6392cd66` |

Product 36 passed 136 host tests, ten graphics tests and seven partition
readbacks. Boot completed at 98.999 seconds. Setup was marked complete for
the active user. Desktop mode, the taskbar and the drawer were visible.
See the [launcher investigation](RUBY-DESKTOP.md#app-drawer-on-product-36).

The incremental SystemUI build succeeded in 16 minutes 5 seconds.
Android rejected a normal ADB update with INSTALL_FAILED_INVALID_APK
because SystemUI is persistent. The console kept its stock Product 36 APK.
Keep the verified no-SAMU kernel.

## Linux 7.3.0 mainline boot-test checkpoint (December 22, 2026)

An isolated Linux `7.3.0-ps4-boot-test+` kernel (base `d43da64c7`,
no-SAMU preserved with `CONFIG_PS4_CCP` and `CONFIG_PS4_TRNG` disabled,
existing Baikal display work preserved) is now **boot-tested** on the PS4
Slim (Baikal):

| Item | Value |
| --- | --- |
| Candidate 7.3.0 bzImage SHA-256 | `426f3c4feb7d71b186b82857ca00904e7c732fd2cb988c4ac4ce12cd1a0a05f3` |
| Proven boot-blocking fix | [android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch](../patches/kernel/android-mainline-7.3.0-ps4-bridge-atomic-create-state.patch) |
| Boot result | `amdgpu` + `HDMI-A-1` 1920x1080 modeset, active `crtc:0` page flips, `sys.boot_completed=1` at `95.4 s` |

Findings from the 7.3.0 bring-up audit:
- The initial 64-line capture ending at `ACPI: Reserving FACP table memory`
  was a `netconsole` `CON_PRINTBUFFER` burst cutoff (shifted 3 lines earlier
  than 6.18.21 by 7.3's extra `BIOS-e820: [gap ...]` lines), not an early
  ACPI/memblock hang.
- With the burst skipped for diagnostics, `netconsole` captured a kernel
  NULL instruction-fetch Oops (`RIP: 0x0`) at `5.418 s` in
  `drm_bridge_attach()` -> `drm_atomic_private_obj_init()` because
  `ps4_bridge_funcs` omitted `.atomic_create_state`. Setting
  `.atomic_create_state = drm_atomic_helper_bridge_create_state` fixed it.
- Because no Rust toolchain was available during `olddefconfig`, C Binder
  (`CONFIG_ANDROID_BINDER_IPC=y`,
  `CONFIG_ANDROID_BINDER_DEVICES="binder,hwbinder,vndbinder"`) was enabled
  so Android userspace could boot.
- This 7.3.0 build remains an isolated experimental kernel (not yet
  integrated into the Android product build; ACK 6.18.21 remains the staged
  product kernel). Clean up the two temporary diagnostic edits
  (`CON_PRINTBUFFER` skip in `netconsole.c` and `amdgpu_init()` `pr_info`
  markers in `amdgpu_drv.c`) before any formal 7.3.0 product integration.

## Build ownership

The incremental image job started December 21 under `ps4-image37.service`.
Check the live service before running Soong. Run the following from the
operator's external workspace, the directory containing `work/`.

```bash
systemctl --user show ps4-image37 -p ActiveState -p Result -p ExecMainStatus
tail -n 20 work/product37-image.log work/product37-verify.log
```

The verification log appears after compilation. Check for a successful
exit, the final verification message, a packed SystemUI match and a new
`work/product37-package/sha256.json` before treating the candidate as
ready for a hardware test. An earlier APK build alone is insufficient.

## Replay audit

On December 21 a clean platform clone passed 136 host tests. The offline
checker verified 1,084 existing AOSP Git revisions, 21 patched project
trees, both desktop patch stages and both kernel trees. Ruby staging
and the 39 firmware checks passed. The packed desktop check passed
against Product 36 and the raw SHA-256 matched the reference. The new
launcher source matched the module build input byte for byte. A fresh
Android build from downloaded sources remains unverified.

## Resume in Antigravity or another editor

1. Open the private `theJetsetlife/ps4-android-platform` repository on
   `main`. Read [AGENTS.md](../AGENTS.md) and [requests.md](../requests.md).
   Check `git status -sb` and the [active build](../BUILDING.md#nvme-resume).
   No chat transcript or editor plugin is required.
2. For a new client, use the [replay guide](../reproduce/README.md).
   On the development host preserve the existing output mapping and check
   the staged SystemUI hash. The module job used `ps4-ui37.service` and
   `work/product37-ui.log` in the operator's external workspace.
3. Confirm where the single external SSD is connected. On the laptop use
   offline evidence only. With the SSD in the console use authorized ADB
   and netconsole diagnostics. The operator moves the SSD.
4. Run the [drawer test](../reproduce/product37/README.md#console-test).
   Record the actual APK hash, active user, focused window and result.
   Also test cold HDMI placement, sleep and wake, keyboard input in setup
   and Chrome, Recents, Ethernet, Wi-Fi, Bluetooth and audio. Investigate
   the PRNG seeder timeout separately. Leave the ARM64 translator disabled
   until the [ABI checks](../tools/arm64_binder/README.md) pass on hardware.
5. Keep keys, addresses, captures and local paths in private operator notes.
   Follow the [storage policy](../requests.md#8-validation-and-hardware-authorization-stages)
   before any install. No upload or release is part of the replay.

[Full history](HISTORY.md) · [Documentation index](README.md)
