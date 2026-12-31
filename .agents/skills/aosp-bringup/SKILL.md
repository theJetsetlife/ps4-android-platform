---
name: aosp-bringup
description: AOSP 17 cross-layer bring-up for the native PS4 Googlebook desktop platform.
---

# PS4 Googlebook AOSP bring-up

Use this workflow for Android framework, HAL, graphics, kernel, security and device integration changes. Keep the scope to the relevant source owner and validate each boundary independently.

## 1. Orient to the project

**Hard rule:** start every investigation with the AOSP MCP server (`aosp-rag`) and the Android CLI (`android`), before any local search, device shell or log. Follow [the steps in AGENTS.md](../../../AGENTS.md#hard-rule-start-with-the-aosp-mcp-server-and-the-android-cli).

Check [the existing build job](../../../BUILDING.md#nvme-resume) before starting a module target. Confirm which filesystem backs the build process’s output directory. Run every `lunch` and `m` command with `OUT_DIR` set as in [the output mapping](../../../BUILDING.md#output-directory-for-every-build), and only after the NVMe job has ended and no build process runs. The checkout's default `out` links to legacy BOOT28 output. Never build there.

- Confirm the device tree, product and Android version from `device/sony/ps4/AndroidProducts.mk`, `BoardConfig.mk` and `ps4_android.mk`.
- Confirm the Soong module and its dependencies from the local `Android.bp` files. Inspect unfamiliar properties in the relevant `build/soong` source.
- The AOSP MCP endpoint is `https://aosp-rag.lightrion.com/mcp/` and its bearer token is read from `AOSP_RAG_TOKEN`. Never put the token in the repository. Check the returned source revision and compare it to the local AOSP checkout. If the server fails twice, state that and continue locally.
- Limit AOSP source searches to the exact target subtree. Never search from the AOSP root. Use `device/google/cuttlefish` as a reference, then adapt it to PS4 requirements.
- Check current implementation, tests and history before editing. Record the expected behavior and a focused acceptance test.

## 2. Debug a boot loop

Ask the MCP server how Android 17 starts the failing service before reading the logs line by line.

Run only after the specific runtime test is authorized. Physical deployment/testing requires separate explicit authorization; this standing workflow does not authorize flashing, repartitioning, erasing storage or running a PS4 test. After authorization, initial bring-up should stop at the startup menu unless broader desktop testing is separately authorized. Analyze already-collected logs without starting a new hardware run.

1. Identify whether the failure is bootloader, kernel, first-stage init, vendor service, SurfaceFlinger or desktop-shell startup. Record the product build ID and kernel revision.
2. Capture the serial console from reset through failure. Use the configured serial device and baud rate, for example `picocom -b 115200 "$PS4_SERIAL"`, or the project's existing serial capture tool.
3. Preserve kernel output with `adb shell dmesg -w` when ADB is available, or collect the serial kernel log before Android starts.
4. Capture Android logs with `adb logcat -b all -v threadtime -d`. For a live authorized run use `adb logcat -b all -v threadtime` and stop after reproducing once.
5. Align events by timestamp. Find the first fatal error, failed init service, watchdog or repeated crash. Do not treat the last visible error as the cause without tracing earlier events.
6. Map the failing service to its `Android.bp`, init `.rc`, VINTF declaration, file labels, SELinux domain and required kernel device. Check whether the same dependency also blocks SurfaceFlinger or the desktop shell.
7. Change the narrowest failing layer, build only the affected module and repeat the same test. Keep the before and after logs.

If ADB never starts, correlate the netconsole timestamps and vbmeta digest
with the [Baikal diagnostics](../../../docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts).
Replay a dirty ext4 journal only on a disposable offline copy when collecting
evidence. Use matching unstripped binaries to resolve tombstone addresses.
The [Product 27 probe](../../../docs/BOOT-INTEGRATION.md#product-27-included-an-unverified-samu-probe)
was retired. On 2026-12-22 the user lifted the historical no-SAMU prohibition for
Linux `7.3.0` SAMU/JailStation CCP validation; keep kernel configs and patches
recorded in [patches/kernel/README.md](../../../patches/kernel/README.md).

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
8. Run a targeted service module build, then `m check-vintf-all` and `m selinux_policy`. `check-vintf-all` runs the manifest and compatibility-matrix checks from `build/make/core/Makefile`. `m vintf` only builds the `vintf` debug binary and validates nothing. Resolve validation errors without suppressing policy or compatibility checks.

## 5. Validate graphics in layers

Use the [display integration guide](../../../docs/DISPLAY-INTEGRATION.md)
for buffer retirement and flip ownership. The [staged library record](../../../hardware/ps4/graphics/mesa/patches/README.md#product10-libraries)
documents the five driver hashes. Record final image verification and
runtime observations independently.

- **Kernel** — prove DRM registration, the intended GPU family, memory setup, connector and mode state, atomic/legacy modesetting and flip/fence behavior from source and logs.
- **Native graphics** — prioritize RADV/Vulkan for hardware acceleration and retain RadeonSI/GLES compatibility. Build Mesa, then verify actual target identity, driver API/version/extension reports, Android sharing/presentation requirements, allocator compatibility, formats/modifiers, import/export and fence semantics. Android 17 permits `skiavk` HWUI and a capability-tested Vulkan SurfaceFlinger RenderEngine path; do not force either before validating the driver. Check Android loader aconfig settings as well as RADV when reviewing WSI extensions: `present_mode_fifo_latest_ready_ext2`, `present_id2_khr` and `vk_khr_present_wait2_gpu` gate Android 17 presentation features. Do not add Vulkan feature XML until its reported version, required extensions and dEQP level are verified. Preserve Composer3, DRM/KMS and the Android allocator.
- **Android graphics** — verify allocator and mapper, Composer service registration, SurfaceFlinger startup, BufferQueue and frame presentation.
- **Desktop** — verify desktop shell, windowing, input, application rendering and sustained use.

Mark each test as host, virtual, or physical PS4. A compile, unit mock, QEMU boot or GPU initialization does not prove HDMI output or a later layer. QEMU is a secondary verification tool. Physical tests require explicit authorization.

For an authorized Vulkan/GLES performance comparison, hold the PS4, image, mode, resolution and workload constant. Use `android profiler systemtrace` with CPU scheduling/slices, GPU frame lifecycle/counters/memory, Vulkan CPU timing and process/system memory. Record repeated frame-time distributions, missed frames, CPU time and measured buffer/fence behavior. Do not infer zero-copy or physical performance from renderer selection, host tests or QEMU.

## 6. Integrate the kernel and boot images

Apply [requests.md §7](../../../requests.md#7-kernel-boot-and-cpu-compatibility) and [the integration workflow](../../../docs/BOOT-INTEGRATION.md). Preserve local changes and record the revisions used for each gate.

- **Gate 1.** Qualify the active Linux `7.3.0` series separately from historical ACK `6.18.21` replays. Run Kbuild `olddefconfig` and the fragment checker before compilation. Check kernel and module outputs independently of Ruby and image packaging.
- **Gate 2.** Build the canonical product images for verification. Record inputs and limitations, unpack and compare payloads, and check repeatability. For acceptance, verify Ruby inputs and service compatibility, Android 17 product/vendor wiring, kernel handoff and the actual PS4 loader, partition and AVB contract. Define artifact checks for both scopes before generation. Use Cuttlefish only as an AOSP reference. Keep proprietary images and signing material local.

QEMU is an optional secondary check. Physical boot/deployment requires separate explicit authorization; once authorized, keep initial diagnostics scoped to the startup-menu milestone.

## 7. Build and close the loop

- Use `android info` and `android sdk list` to inspect the installed Android CLI and SDK. This project is Soong-based, so use `lunch ps4_android-cp2a-eng` and focused `m <module>` targets rather than inventing a Gradle build path.
- Verify SELinux with `m selinux_policy` and VINTF with `m check-vintf-all` after changes that affect those systems. Building `vintf` validates nothing. Use the same explicit `OUT_DIR` for both.
- Let Soong, Kbuild and Meson own their output directories. Never hand-edit generated files in `out/`.
- Check exit status, module output, relevant logs and `git diff --check`. Record exact commands and whether the result was implemented, built, boot-tested, virtually validated, physically validated or measured.
- Update `docs/ARCHITECTURE.md` when a source boundary, status or hardware assumption changes. Call out blockers and unresolved upstream/AOSP mismatches explicitly.
