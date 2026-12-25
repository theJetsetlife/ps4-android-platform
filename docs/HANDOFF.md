# Engineering handoff

## Current checkpoint

**December 25, 2026 · Android 17 · `ps4_android-cp2a-eng` · Product 38 · kernel `#20` · ps4-abl**

First full boots through ps4-abl on the original PS4 (CUH-1115A, Aeolia,
9.00): Android reaches the Ruby desktop ("PlayStation 4, Android 17" in About
device), recovery shows its menu on HDMI, and the payload's bootloader mode
answers fastboot. Rebooting from Linux is the open problem: a PS4 hardware
reset only returns to the PS4 system, so reboots go through ps4-abl on Linux
and kexec. See [Reboot: ps4-abl on Linux](BOOT-INTEGRATION.md#reboot-ps4-abl-on-linux).

| Status | What |
| --- | --- |
| Boot-tested on the original PS4 | ps4-abl in the payload (SSD found, `misc` written, AVB green, slot `_a`); Android with kernel `#20` (`sys.boot_completed=1` at 38.8 s); recovery UI and adbd; bootloader mode with fastboot `getvar all`, locked `flashing unlock` refused, `fastboot reboot` to Android; `ps4-abl-kexec` loading slot `_a` by hand in recovery; the restart executing the loaded kernel |
| Fixed, not yet boot-tested | The kexec jump powered the console off: kernel patch 11 (`#21`) hands the hardware over as the payload does. The rc used `${sys.powerctl}`, which init never stores, so nothing was loaded: it now passes `sys.shutdown.requested`. Recovery and fastbootd now carry `ps4-abl-kexec` too. The slot's tries ran down (3 of 7 left): Android now marks the slot successful at boot completion. Bootloader mode hung loading the controller library: it now uses fastboot alone |
| Host-tested | ps4-abl's five suites (conformance, host, e2e, fastboot client, Linux reboot path) against the product images |

| Artifact (development image with netconsole; not a public release) | SHA-256 |
| --- | --- |
| `ps4-android17-cp2a-eng.raw` (flashed December 25, kernel `#20`) | `19ac2468634fb9ab00d640f414ed142a897e73a89621e1e05ed88090ed3628b3` |
| `boot_a` | `a1c1aaffd2efb4e7b77e570d497d5ba7ef7639027d705365ba025f22c800c89e` |
| `init_boot_a` | `3342ddbd4dceee194bda450369db557549e98b824e14417b27263f5668f9ddbc` |
| `recovery_a` | `5e3ea1d19910e299ff7fb0bc2edbe0d58e1816fe294758e2f1f6dc9edde3292a` |
| `vbmeta_a` | `cf72bca2e7d0edc6c0854222cd083d6c5db26c66393ac0f9ac18589b71262703` |
| `super` | `03357492c953e7358c03ada1633b56424dd4c4c2b384c7db54f006983109deba` |
| Linux `7.3.0-ps4-boot-test+` `#20` `bzImage` (patches 1-10) | `1cdd2b1f4fe19d7f5e082dc90ea061658b6ddb9bda3be198e25edd470dc2253c` |

### Changes since the December 24 checkpoint

- **Boot loop fixed**: Ruby's `DisplayCaptureService` shares `android.uid.system`
  and must carry the platform signature;
  [stage_ruby_apps.py](../tools/stage_ruby_apps.py) re-signs apps in a platform
  shared user with the platform key.
- **Reboot path**: `ps4-abl-kexec` ([device/sony/ps4/ps4-abl](../device/sony/ps4/ps4-abl),
  synced by [sync_ps4_abl.py](../tools/sync_ps4_abl.py)), its SELinux domain
  [ps4_abl.te](../device/sony/ps4/sepolicy_private/ps4_abl.te), the
  `kexec_loader` platform patch, and kernel patches 10-11 with
  `CONFIG_KEXEC_FILE=y`.

### Next physical checks

1. Flash the kernel `#21` image (the SSD must be at the laptop: locked fastboot
   cannot flash).
2. `adb reboot`: the LED turns blue and white at the jump, then white, and
   Android boots again without the PS4 system.
3. `adb reboot recovery`, recovery's "Reboot to bootloader" (fastbootd) and
   fastbootd's `fastboot reboot`.
4. After a boot, `fastboot getvar slot-successful:a` in bootloader mode is `yes`.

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
