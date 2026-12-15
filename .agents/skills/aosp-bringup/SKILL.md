---
name: aosp-bringup
description: AOSP 17 cross-layer bring-up for the native PS4 Googlebook desktop platform.
---

# PS4 Googlebook AOSP bring-up

Use this workflow for Android framework, HAL, graphics, kernel, security and device integration changes. Keep the scope to the relevant source owner and validate each boundary independently.

## 1. Orient to the project

- Confirm the device tree, product and Android version from `device/sony/ps4/AndroidProducts.mk`, `BoardConfig.mk` and `ps4_android.mk`.
- Confirm the Soong module and its dependencies from the local `Android.bp` files. Inspect unfamiliar properties in the relevant `build/soong` source.
- Use AOSP MCP for upstream Android 17 source discovery when available. The configured endpoint is `https://aosp-rag.lightrion.com/mcp/` and its bearer token is read from `AOSP_RAG_TOKEN`. Never put the token in the repository. Check the returned source revision and compare it to the local AOSP checkout. If the MCP tool is unavailable, state that and continue locally.
- Limit AOSP source searches to the exact target subtree. Never search from the AOSP root. Use `device/google/cuttlefish` as a reference, then adapt it to PS4 requirements.
- Check current implementation, tests and history before editing. Record the expected behavior and a focused acceptance test.

## 2. Debug a boot loop

Run only after runtime testing is authorized. Hardware testing is currently suspended until the Android startup menu is reached. Analyze already-collected logs without starting a new hardware run.

1. Identify whether the failure is bootloader, kernel, first-stage init, vendor service, SurfaceFlinger or desktop-shell startup. Record the product build ID and kernel revision.
2. Capture the serial console from reset through failure. Use the configured serial device and baud rate, for example `picocom -b 115200 "$PS4_SERIAL"`, or the project's existing serial capture tool.
3. Preserve kernel output with `adb shell dmesg -w` when ADB is available, or collect the serial kernel log before Android starts.
4. Capture Android logs with `adb logcat -b all -v threadtime -d`. For a live authorized run use `adb logcat -b all -v threadtime` and stop after reproducing once.
5. Align events by timestamp. Find the first fatal error, failed init service, watchdog or repeated crash. Do not treat the last visible error as the cause without tracing earlier events.
6. Map the failing service to its `Android.bp`, init `.rc`, VINTF declaration, file labels, SELinux domain and required kernel device. Check whether the same dependency also blocks SurfaceFlinger or the desktop shell.
7. Change the narrowest failing layer, build only the affected module and repeat the same test. Keep the before and after logs.

## 3. Resolve an SELinux denial safely

1. Capture the exact `avc: denied` record and note `scontext`, `tcontext`, `tclass`, permission, path and operation. Use `adb logcat -b all -v threadtime -d` or the kernel audit log.
2. Confirm the process is in the intended domain and that the path has the intended type. Check `file_contexts`, `service_contexts` and `genfs_contexts` as appropriate.
3. Inspect the relevant policy in `system/sepolicy` and compare a matching Android 17 Cuttlefish or HAL implementation. Verify that the access is part of the service contract.
4. If a sysfs object is required, add the narrowest stable `/sys/devices/...` entry to `genfs_contexts` and grant only the needed class and permissions. Never grant blanket `sysfs` or `proc` access.
5. Add the smallest domain rule. Preserve `neverallow` constraints. Do not paste `audit2allow` output without checking ownership, direction and necessity.
6. Build `m selinux_policy`. Inspect the resulting policy and denial resolution. Do not set SELinux permissive or disable neverallow checks.
7. After runtime testing resumes, confirm `getenforce` remains `Enforcing`, repeat the operation and check for new denials and regressions.

## 4. Scaffold or change a vendor AIDL HAL

1. Identify the exact Android 17 AIDL interface and version under `hardware/interfaces`. Check server method requirements, stability, parcelable ownership and minimum SDK.
2. Compare the matching `device/google/cuttlefish` service and product wiring. Reuse only patterns that fit the PS4 HAL contract.
3. Add a vendor `cc_binary` or library in `Android.bp` with explicit `vendor`, dependencies, include libraries and architecture flags. Prefer Soong. Keep an existing Make-only prebuilt integration only when required and document why.
4. Add the service init `.rc` with a unique service name, appropriate class, user and minimum device groups. Avoid unneeded capabilities.
5. Add a device VINTF fragment declaring the exact AIDL HAL version and instance implemented by the service.
6. Add a dedicated SELinux executable type, domain, HAL server/client attributes and service context. Label only files the service owns. Preserve Treble separation.
7. Add the module to the product and verify dependency installation. Check the generated VINTF and service registration inputs.
8. Run a targeted service module build, then `m vintf` and `m selinux_policy`. Resolve validation errors without suppressing policy or compatibility checks.

## 5. Validate graphics in layers

- **Kernel** — prove DRM registration, the intended GPU family, memory setup, connector and mode state, atomic/legacy modesetting and flip/fence behavior from source and logs.
- **Native graphics** — build Mesa, then separately verify driver loading, allocator compatibility, supported formats/modifiers, import/export and fence semantics.
- **Android graphics** — verify allocator and mapper, Composer service registration, SurfaceFlinger startup, BufferQueue and frame presentation.
- **Desktop** — verify desktop shell, windowing, input, application rendering and sustained use.

Mark each test as host, virtual, or physical PS4. A compile, unit mock, QEMU boot or GPU initialization does not prove HDMI output or a later layer. QEMU is a secondary verification tool. Hardware testing is suspended until the Android startup menu is reached.

## 6. Integrate the kernel and boot images

1. Confirm the canonical repository, branch, product and exact Android 17 manifest revision. Keep local AOSP edits and prior output provenance visible.
2. Review the pinned legacy project before implementing boot integration. Compare the Android common 6.18.21 ACK track with the separate 7.3.0 experiment. Record each base revision, patch set, configuration, firmware manifest and toolchain. Preserve dirty worktrees; do not build from an unreviewed or dirty source tree.
3. Treat Googlebook Ruby Desktop as required compatibility input. Prefer the documented recovery build 17068098 when its archive and partition hashes verify. Review donor packages, GMS/Chrome, desktop services, CPU baseline, native bridge, init, VINTF and SELinux contracts. Keep proprietary images and signing material local; publish only non-secret source and provenance. Do not silently omit Ruby packages or services, and do not combine hashes or assets from different Ruby builds.
4. Trace the selected kernel artifact into the actual PS4 Android product and boot chain. Check Android 17 boot-image behavior against the local AOSP source; use Cuttlefish only as a reference. Do not copy its kernel path, header version, partition layout or AVB settings without PS4 evidence.
5. Define the kernel, boot-image and downstream loader artifacts and their hash/configuration checks before generation. Stop if Ruby import is unresolved, the kernel source is not pinned and clean, or the PS4 boot packaging contract is unknown.
6. After all gates pass, use the native Kbuild and Android build targets to compile the selected kernel and boot artifacts in their owning output directories. Inspect kernel version/config, firmware hashes, embedded boot components, AVB metadata and image partition sizes. Do not deploy during artifact validation.
7. Keep runtime validation separate. QEMU is an optional secondary check; hardware testing remains suspended until the Android startup menu.

## 7. Build and close the loop

- Use `android info` and `android sdk list` to inspect the installed Android CLI and SDK. This project is Soong-based, so use `lunch ps4_android-cp2a-eng` and focused `m <module>` targets rather than inventing a Gradle build path.
- Verify SELinux with `m selinux_policy` and VINTF with `m vintf` after changes that affect those systems.
- Let Soong, Kbuild and Meson own their output directories. Never hand-edit generated files in `out/`.
- Check exit status, module output, relevant logs and `git diff --check`. Record exact commands and whether the result was implemented, built, boot-tested, virtually validated, physically validated or measured.
- Update `docs/ARCHITECTURE.md` when a source boundary, status or hardware assumption changes. Call out blockers and unresolved upstream/AOSP mismatches explicitly.
