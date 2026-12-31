# PS4 Googlebook engineering rules

For an existing build, check the [current checkpoint](docs/HANDOFF.md#current-checkpoint) and [job ownership and output mapping](BUILDING.md#nvme-resume) before invoking Soong. Use the [stage recovery guide](BUILDING.md#watch-the-active-build) to resume the affected target. [CLAUDE.md](CLAUDE.md) is the session entry point for Claude.

This repository is the PS4-specific layer for an Android 17 (API 37) x86-64 desktop product. Treat the full AOSP tree as a separate checkout. Use `ANDROID_BUILD_TOP` and named source/output variables instead of assuming the current directory is AOSP.

## Hard rule: start with the AOSP MCP server and the Android CLI

Every investigation starts with these two tools: every bug, measurement,
design question, audit and review. This is a requirement, not a preference.
Use both **before** the first `grep`, `adb shell`, `logcat`, source file or
theory.

1. **AOSP MCP server (`aosp-rag`).** Ask it how Android 17 does the thing in
   question.
   - `binder_edges` answers who implements an interface, HAL or service.
   - `search_code` answers everything else. Read the hits in full with
     `get_chunk` or `get_file`; a preview is not evidence.
   - `diff_versions` shows what changed between releases, and `security_*`
     covers security bulletins.
2. **Android CLI (`android`).**
   - `android docs search "<topic>"`, then `android docs fetch <kb-url>`, for
     documented behavior.
   - `android layout --device=<serial> --flat --no-idle` and
     `android screen capture --device=<serial> -o <file>` for what the console
     shows. Without `--no-idle`, `layout` fails on a screen that keeps moving,
     such as a call or a game.
   - `android profiler systemtrace` for performance, and `android analyze` for
     an APK.

Then continue with local source, logs and measurements. Confirm each MCP
finding in the checked-out tree, because this project patches it.

- **Kernel, firmware and hardware questions start here too.** Ask how Android
  uses the part first. If neither tool covers it, write that down and go on.
- **If a tool fails,** retry once, say so in the report, and only then continue
  without it. Never skip it silently.
- **Report it.** The handoff or the final report names what both tools
  answered. An investigation without that is incomplete.

## Mandatory project baseline

Before planning, researching, modifying, building, testing or committing, read `requests.md` in full. It is the authoritative user-maintained statement of product direction, standing requirements, repository rules and validation policy. Also read the relevant specialist skill, current architecture/build documentation, and [`docs/HANDOFF.md`](docs/HANDOFF.md) for the latest verified state and next concrete action. Do not rely on memory from another chat or agent.

If a new explicit user instruction changes the baseline, follow the latest instruction and update `requests.md` when appropriate. If requirements conflict and the user's intent is unclear, stop and ask rather than silently weakening or reinterpreting them. A read-only audit must remain read-only.

## Source discovery

- Never run `grep`, `rg` or `find` from the AOSP root. Scope AOSP searches to the relevant `device/<vendor>/<board>`, `hardware/interfaces`, `system/sepolicy`, `build/soong` or `device/google/cuttlefish` subtree. For GPU work, limit Mesa and libdrm searches to the exact `external/mesa3d` or `external/libdrm` subtree and target symbols.
- Start with the AOSP MCP server and the Android CLI, as the [hard rule](#hard-rule-start-with-the-aosp-mcp-server-and-the-android-cli) requires. The server is `https://aosp-rag.lightrion.com/mcp/` and reads its token from the `AOSP_RAG_TOKEN` environment variable. Never store the credential in this repository. Verify every finding against the checked-out Android 17 source and this repository.
- Inspect existing code, build definitions, tests and history before proposing a change. Keep upstream Android, PS4-specific logic, kernel behavior and shared interfaces distinct.

## Android integration

- Prefer Soong `Android.bp`. Verify unfamiliar module properties in the relevant `build/soong` source. Keep `Android.mk` only where an existing Make-only integration requires it.
- Model board, init, VINTF and AIDL HAL integration on the matching Android 17 implementation in `device/google/cuttlefish` and `hardware/interfaces`. Adapt contracts to PS4 hardware rather than copying another device's behavior.
- Keep Treble boundaries and SELinux enforcing. Never grant broad `sysfs` or `proc` access. Label only required device paths, using specific `/sys/devices/...` entries in `genfs_contexts`.
- Do not edit generated files in `out/`. Use Soong, Kbuild, Meson or the installed Android CLI for the artifact it owns. Prefer targeted module builds such as `m <module>` over full-tree builds.
- Set `OUT_DIR` explicitly before `lunch`, as in [the output mapping](BUILDING.md#output-directory-for-every-build). The AOSP checkout's default `out` links to the legacy BOOT28 `eng-out` tree. Never build there. Start `m` only after the NVMe job has ended and no `soong_ui`, `siso` or `ninja` process runs.

## PS4 platform boundaries

- Preserve the Android desktop direction and established Ruby Desktop behavior. Do not substitute Android TV components.
- Treat `device/sony/ps4/BoardConfig.mk`, product definitions, Composer3, minigbm, DRM/KMS, RadeonSI and RADV as connected layers. A compiled driver does not prove kernel support, HDMI output, SurfaceFlinger composition or hardware operation.
- Prioritize native RADV/Vulkan acceleration for low CPU overhead, direct command submission, minimal copies, explicit synchronization and stable frame pacing. Keep RadeonSI/GLES complete for framework and application compatibility. Preserve Composer3, DRM/KMS and the Android allocator; do not create parallel Vulkan-only buffer or display abstractions. Verify Android 17 source contracts and PS4 GFX6/GFX7 support before enabling a Vulkan path. Do not force HWUI/SurfaceFlinger Vulkan or declare Vulkan feature XML until the driver API, required Android 17 extensions and conformance results are verified; never advertise unsupported versions/extensions.
- PS4 SAMU policy updated (2026-12-22): the user explicitly lifted the prior no-SAMU prohibition for `linux-ps4-7.3.4`'s SAMU VMID, GCK clock/SMU, TRNG, and CCP drivers. Validate SAMU behavior on physical PS4 hardware rather than relying on the historical Product 27 fault-probe log.
- Verify whether kernel and boot integration actually exist in the active source tree before making claims. Product configuration alone does not prove that kernel, boot, init-boot, vendor-boot or recovery images are built or used.
- Before implementing a capability, inspect the legacy Googlebook repository for prior code, tools, tests and evidence; review provenance, dependencies and Android 17 compatibility before adapting anything. Keep all development and pushes in this canonical repository.
- Physical deployment and testing require separate explicit authorization. Do not flash, repartition, erase storage or run a physical PS4 test without it. QEMU is authorized for focused secondary verification and cannot prove PS4 hardware compatibility.

## Change and validation workflow

1. Verify the canonical repository, branch and working-tree state before changing Git state. Preserve uncommitted user work.
2. Identify the source owner, exact upstream/API revision and affected cross-layer interfaces.
3. State a measurable acceptance check before changing code.
4. Make the smallest change that preserves known working behavior.
5. Run the focused build or test. Inspect exit status, artifacts and relevant logs.
6. Review the final diff and report evidence, limitations and next blockers.

Use the precise status vocabulary in `requests.md` (specified, implemented, built, host-tested, virtually validated, boot-tested, physically validated and measured). Never present mocked, host or QEMU results as physical PS4 validation.

Do not disable AVB, SELinux, verity, `neverallow` checks or other security controls to make a service start. Do not treat a test at one validation layer as proof of a later layer.

Keep `docs/HANDOFF.md` as a concise, evidence-based continuation note: update it when the verified baseline or next executable milestone changes. Distinguish present implementation from intended behavior and record source revisions, exact validation, blockers and authorization boundaries. Do not use it as a substitute for `requests.md` or subsystem documentation.

## Kernel builds and boot packaging

Follow the authoritative gates in [requests.md §7](requests.md#7-kernel-boot-and-cpu-compatibility) and the [integration workflow](docs/BOOT-INTEGRATION.md).

- Gate 1 covers independent native Kbuild. Validate the resolved configuration with the existing fragment checker before compiling. Ruby Desktop and the PS4 boot contract do not gate kernel work.
- Gate 2 uses actual Android product builds for verification during integration. Verify Ruby integration, kernel handoff and the PS4 packaging contract before accepting the product. Physical deployment requires separate explicit authorization.

## PS4 reboots and ELF loader (`googlebook-loader.elf`)

A PS4 hardware reset only returns to the PS4 system software. Every Android
reboot must be a kexec hand-off through `ps4-abl-kexec`; never cause a
hardware reset. Before sending any reboot to a console, prove the kernel is
loaded (`/sys/kernel/kexec_loaded` is `1`, and netconsole shows ps4-abl's
load line). The current state and next checks are in
[docs/HANDOFF.md](docs/HANDOFF.md).

Always account for `googlebook-loader.elf` (`payload/googlebook-loader-elf`)
when planning or shipping updates:
- **Whole-SSD releases:** Rebuild `googlebook-loader.elf` whenever `ps4-abl`,
  `abl_orbis.c`, boot arguments, AVB keys, or kexec handoff code change, and
  ship the matching ELF and checksum with the release. Never pair a new release
  with an older loader binary.
- **OTA updates:** An OTA updates Android partitions on the SSD, not the
  `googlebook-loader.elf` installed on the PS4. Every OTA must stay cold-boot
  compatible with previously shipped loaders; if an update adds cold-boot
  changes in `googlebook-loader.elf`, rebuild it, update the test console's
  copy before testing cold boots, and tell users when they need to update the
  ELF loader.

## Boot evidence & public upload policy

This repository is **public**. Ruby apps/assets and proprietary blobs are permitted.
The **only** upload restrictions are **personal data** (local network IPs/MACs,
operator ADB/SSH keys, credentials/tokens, raw logs/tombstones, drive identifiers,
or userdata dumps) and **private signing keys** (AVB, OTA, and platform release
keys) — never commit or upload those.

For a [physical capture](docs/BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts),
match the loader's vbmeta digest and the crashed binaries' build IDs before
symbolizing addresses. Separate kernel reboots from Android service restarts.
Treat the Product 27 SAMU VMID probe as a configuration mistake
and remove it from future kernels.
