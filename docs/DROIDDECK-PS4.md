# DroidDeck on the PS4: native x86-64 Steam as a system component

Source: [Droid-Deck/DroidDeck](https://github.com/Droid-Deck/DroidDeck) (GPL-3.0), read at
`dedf4f1a6e300f4dfc8d727c04ed50d4703ee67b` (2026-12-25).

## What DroidDeck is, and what changes on a PS4

DroidDeck is an Android app (Kotlin UI, native code in `app/src/main/cpp`) that starts a Linux
userland and shows Steam's Gaming Mode in it. Upstream targets arm64 phones and handhelds, so most
of its runtime exists to make x86 software run on ARM without root:

| Upstream layer | Why upstream needs it | PS4 |
| --- | --- | --- |
| Arch Linux ARM rootfs in **proot** (ptrace) | an app may not chroot, mount or create namespaces | real container started by init: mount namespace + chroot, no ptrace cost |
| **FEX** for every x86 binary, ARM64EC Proton | the CPU is ARM | **removed**: Jaguar runs x86-64 and i386 natively (`CONFIG_IA32_EMULATION=y`) |
| arm64 Steam client by default, x86-64 client under FEX opt-in | VAC and most clients are x86 | **Valve's x86-64 client** (`steamrt64`), started by `steam.sh` unchanged |
| `steamrt-shim` faking the user-namespace probe | apps cannot create user namespaces | pressure-vessel works for real (`CONFIG_USER_NS=y`, container domain only) |
| session preloads for System V IPC, tracer hiding | Android kernels lack SysV IPC; proot is a tracer | not needed: SysV IPC is built in; no tracer |
| Turnip on KGSL, Adreno tools, NPU/Hexagon, VITURE/XR SDKs | Qualcomm hardware | Mesa **RADV / radeonsi for Liverpool (GFX7)** on `/dev/dri/renderD128`; the Qualcomm-only parts are dropped |
| gamescope 3.16.29 (Arch ARM build) + app patches, nested on the app's Wayland compositor | Android owns the display | same design, x86-64 build of gamescope; buffers are amdgpu dma-bufs on both sides |
| Proton ARM64EC + DXVK/VKD3D builds with FEX | ARM | stock x86-64 Proton from Steam (Experimental, 9/10) and its DXVK/VKD3D-Proton |

The Android side of DroidDeck (Library, stores, settings, the in-game drawer, controllers, the
Wayland compositor that presents gamescope on an Android surface) carries over. The Linux side becomes
much simpler, because the PS4 runs the same instruction set as the games.

## Target architecture

```
Android (SELinux enforcing)
 ├─ DroidDeck app, x86_64, priv-app in system_ext (platform-signed)
 │    └─ waylandcomp: Wayland server presenting into a SurfaceView (AHardwareBuffer, minigbm amdgpu)
 └─ ps4-linuxd (init service, own SELinux domain)
      └─ container: Arch Linux x86-64 rootfs on /data, mount namespace, chroot
           ├─ gamescope (nested Wayland backend → the app's compositor socket)
           ├─ Xwayland → Steam client (steamrt64) → pressure-vessel → games / Proton
           ├─ Mesa RADV + radeonsi (Liverpool patches) on /dev/dri/renderD128
           └─ PipeWire → the app's AAudio sink (DroidDeck's `tools/aaudio-sink`)
```

The app keeps its role as the session's UI and compositor; it asks `ps4-linuxd` (Binder or a Unix
socket labeled for it) to start, stop and query the session instead of spawning proot.

## Phases

Each phase ends with a hardware gate on the original PS4 (Aeolia) and then the PS4 Slim (Baikal).

1. **Kernel #21.** `CONFIG_USER_NS=y` (the container domain is the only one allowed `cap_userns`),
   `CONFIG_NTSYNC=y` (Proton's ntsync), `CONFIG_CHECKPOINT_RESTORE` only if pressure-vessel needs it
   (check first). SysV IPC, IA32, overlayfs, FUSE, seccomp and udmabuf are already on.
2. **Container service.** `ps4-linuxd`: verified rootfs image (sha256-pinned Arch Linux x86-64
   bootstrap plus a pinned package set: gamescope, Xwayland, Mesa, PipeWire, Steam's
   dependencies, 32-bit multilib), unpacked to `/data/ps4-linux`, started in its own mount namespace.
   SELinux: a `ps4_linux` domain with the device access it needs (render node, input, audio through
   the app), and no access to the rest of `/data`. No `setenforce`, no permissive domain.
3. **Mesa for the container.** The same Liverpool/GFX7 fixes as
   [mesa3d-ps4-liverpool-gcn2-fixes.patch](../patches/android17/mesa3d-ps4-liverpool-gcn2-fixes.patch),
   built for the rootfs (glibc), 64- and 32-bit. Gate: `vulkaninfo`, `vkcube` and `glxgears` in
   the container on the render node.
4. **DroidDeck x86_64 build.** Fork into the private tree, `abiFilters 'x86_64'`, compile the
   compositor, input, audio and session code for x86_64; drop FEX, proot, Adreno tools, Hexagon/NPU,
   VITURE/XR. Replace the proot launcher with the `ps4-linuxd` client. Install as a priv-app.
5. **Steam.** Valve's x86-64 client through its normal bootstrap in the container, gamescope
   `-e` Gaming Mode on the app's compositor. Gate: sign in, Big Picture, controller navigation, one
   native Linux game and one Proton game.
6. **Polish.** Suspend/resume with the session, audio latency, the in-game drawer's performance
   readouts (amdgpu sensors instead of KGSL), storage on the PS4 SSD, an OTA-safe layout
   (rootfs on `/data`, not in `super`).

## Rules carried from this project

- SELinux stays enforcing. New domains get narrow rules; no neverallow is weakened without an explicit
  decision recorded here.
- Valve's Steam client, Proton and game files are downloaded by the client from Valve at run time,
  never shipped in an image.
- GPL-3.0: the fork and every binary built from it keep their source available with the image that
  carries them.
