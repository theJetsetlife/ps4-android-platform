# Engineering handoff

## Current checkpoint

**December 25, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#22` · ps4-abl**

The original PS4 (CUH-1115A, Aeolia, 9.00) boots through ps4-abl: Android
reaches the Ruby desktop, recovery shows its menu, and the payload's
bootloader mode answers fastboot. The development SSD holds kernel `#22`
with the `ps4_abl` by-name link rule (flashed 3:02 PM, image
`ec1e785abeb9d2fd12658945d55894b189d171f8cb5e93450470e36dc2ad96c0`); that
image is **not yet booted**.

Rebooting is the open problem. A PS4 hardware reset only returns to the PS4
system, so every Android reboot must be a kexec hand-off through
`ps4-abl-kexec` ([reboot path](BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux)).
No reboot has reached the kexec jump with the hand-off yet: twice the reboot
hook loaded nothing and the kernel fell back to a hardware reset. Kernel
`#22` removes that fallback, and on hardware it stopped instead of resetting
(run 19). That run's load failed because `ps4_abl` could not follow the
`tmpfs`-labeled `/dev/block/by-name` links; the flashed image allows it.

| Status | What |
| --- | --- |
| Boot-tested on the original PS4 | ps4-abl in the payload (SSD found, `misc` written, AVB green, slot `_a`); Android with kernels `#20` (38.8 s) and `#21` (135 s on fresh `userdata`); `ps4-abl: slot _a marked successful` at boot completion; recovery UI and adbd; bootloader mode (`getvar all`, locked `flashing unlock` refused, `fastboot reboot` to Android); `ps4-abl-kexec` loading slot `_a` by hand in recovery |
| Failed on hardware, fixed, not yet tested | Kexec jump with `#20`: the console powered off (patch 11 hand-off in `#21`). `adb reboot` on `#20` and `#21`: the rc's `${sys.powerctl}`, then `${sys.shutdown.requested:-}`, did not expand, so nothing was loaded and the kernel reset into the PS4 system (rc default `:-1`; patch 12 stops instead of resetting) |
| Boot-tested | Kernel `#22`: Android boots, `slot _a marked successful`; `adb reboot` with nothing loaded stops with `ps4: restart: STOP: ...` (no reset, the console stays halted until powered off) |
| Flashed, not yet booted | `allow ps4_abl tmpfs:lnk_file read` (by-name links) |
| Host-tested | ps4-abl's five suites against the product images |

| Artifact (development image with netconsole; not a public release) | SHA-256 |
| --- | --- |
| `ps4-android17-cp2a-eng.raw.zst` (kernel `#22`, first build; superseded) | `3b7eff99cde3d7a48ac3b7653bc2611cbc93b5fe76b08b34394e2e8efbb5d6fe` |
| `ps4-android17-cp2a-eng.raw.zst` (kernel `#22` + by-name link rule; on the SSD) | `ec1e785abeb9d2fd12658945d55894b189d171f8cb5e93450470e36dc2ad96c0` |
| Linux `7.3.0-ps4-boot-test+` `#22` `bzImage` (patches 1-12) | `8992af3932073716e8b7f3c7c5c6a9d16e5202a1c586befe5c10485306390579` |
| `#21` `bzImage` (patches 1-11; booted Android) | `9b1d1310e9aabbb622a14dcd06e3bf46498c222f48168ba151dfbe525c968552` |
| `#20` `bzImage` (patches 1-10; booted Android and recovery) | `1cdd2b1f4fe19d7f5e082dc90ea061658b6ddb9bda3be198e25edd470dc2253c` |

### Changes since the December 24 checkpoint

- **Boot loop fixed**: Ruby's `DisplayCaptureService` shares `android.uid.system`
  and must carry the platform signature;
  [stage_ruby_apps.py](../tools/stage_ruby_apps.py) re-signs apps in a platform
  shared user with the platform key.
- **Reboot path**: `ps4-abl-kexec` ([device/sony/ps4/ps4-abl](../device/sony/ps4/ps4-abl),
  synced by [sync_ps4_abl.py](../tools/sync_ps4_abl.py)) in Android and
  recovery, its SELinux domain
  [ps4_abl.te](../device/sony/ps4/sepolicy_private/ps4_abl.te), the
  `kexec_loader` platform patch, kernel patches 10-12 with
  `CONFIG_KEXEC_FILE=y`, and slot marking at boot completion.
- **Bootloader mode** uses fastboot only: loading the controller library from
  the payload never returns on 9.00.

### Next physical checks

1. Boot `#22` with the development payload; confirm `uname -v` shows `#22`.
2. Before any reboot, prove the load **in the `ps4_abl` domain**: running
   `ps4-abl-kexec 1` from an adb root shell runs as `su` and proves nothing
   about the rc (run 19 loaded by hand, then failed in the rc). Check for no
   `avc: denied ... ps4_abl` in the kernel log after boot, and that
   netconsole shows `ps4-abl: ... loaded` from the shutdown trigger. The
   tool unloads any earlier image before it loads. Never send a reboot
   unless the load can succeed.
3. `adb reboot`: LED blue and white at the jump, then white, then Android
   again without the PS4 system. A stop prints `ps4: restart: STOP: ...`.
4. `adb reboot recovery`, recovery's "Reboot to bootloader" (fastbootd), and
   fastbootd's `fastboot reboot`.

## Universal SSD flashing

End users can flash the precompiled, pre-signed `ps4-android17-cp2a-eng.raw` (or `.raw.zst`)
to any external USB 3.0 SSD (`>= 24 GB`, 512B sectors) on Linux, macOS, or Windows using
[tools/flash_ps4_ssd.py](../tools/flash_ps4_ssd.py), which detects physical drives (hiding OS
and image-host drives), prompts for custom `userdata` capacity (`2 GiB` up to full SSD), and
rewrites CRC32-verified Primary and Backup GPT tables in pure Python.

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
