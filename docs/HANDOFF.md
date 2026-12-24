# Engineering handoff

## Current checkpoint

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

### Physically validated on PS4 Slim (State B, SELinux Enforcing)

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
