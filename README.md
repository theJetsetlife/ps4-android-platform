# PS4 Android Platform

Android 17 runs on a PlayStation 4 Slim with the Googlebook Ruby desktop.
The console boots from an external SSD and displays Android over HDMI.
The goal is a desktop you can use with a keyboard and mouse on the original
PS4, Slim and Pro. Only the Slim has evidence for this build.[^hardware]

[Documentation](docs/README.md) · [Rebuild from source](reproduce/README.md) · [Continue development](docs/HANDOFF.md) · [Test history](docs/HISTORY.md)

## What works today

**Product 36 reached the desktop in the Slim test.** Android reported boot
complete at about 99 seconds. The app drawer lists installed apps. Clicking
Settings in the drawer returned to the desktop, even though starting the
same activity directly over ADB opened a window.[^launch]

| Area | Observed | Still to verify |
| --- | --- | --- |
| Desktop | Ruby Home, taskbar and app drawer appeared. Android selected desktop mode. | Launching from the drawer, Recents, typing and resizing windows |
| Display | HDMI output at 1920 × 1080. The previous build's flicker cleared. | Centering from cold boot, wake and sustained frame pacing |
| Services | Android reported validated Ethernet and AC power. | Wi-Fi connectivity, Bluetooth pairing and HDMI audio |
| Apps | Native x86-64 product. ARM64 Binder experiments ran separately in a VM. | ARM-only applications on the console |

**Development only.** This is an engineering build with private inputs.
There is no qualified public download. The last packaged image and the
new SystemUI module are separate artifacts.[^images]

## Start here

- **Taking over the project?** Read the [current checkpoint](docs/HANDOFF.md#current-checkpoint).
  It identifies the running build, latest change and the next physical test.
- **Building on another machine?** Follow the [replay guide](reproduce/README.md)
  for pinned sources, required private files and verification commands.
- **Working on graphics?** Start with the [display guide](docs/DISPLAY-INTEGRATION.md).
  Vulkan uses RADV and OpenGL ES uses RadeonSI. Both share minigbm buffers
  with Android's compositor, which presents through Composer3 and DRM/KMS.
- **Changing the platform?** Read the [engineering requirements](requests.md)
  and [contributor workflow](AGENTS.md). Keep the checkout separate from AOSP.

## Quick check

From the repository root on Linux with Git and Python 3.11 or newer, run

```sh
python3 -B reproduce/check.py
python3 -B tools/check_docs.py
```

These checks need no console or signed Android apps. They check the manifest,
patch locks and documentation. The [full replay](reproduce/README.md)
also verifies source trees and packed images.

[^hardware]: See the [Slim test record](docs/HANDOFF.md) and [earlier hardware tests](docs/HISTORY.md). The hardware targets share a product definition.
[^launch]: The [launcher investigation](docs/RUBY-DESKTOP.md#app-drawer-on-product-36) explains the Binder mismatch and the scope of the candidate fix.
[^images]: [Product 36 hashes](reproduce/product36/reference-images.json) identify the private package. [Product 37](reproduce/product37/README.md) tracks the separate SystemUI change.
