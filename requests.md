# User Requests and Standing Guidelines

This file records the user's project direction and engineering preferences for the PS4 Googlebook platform. Keep it current as the user adds or changes guidance. Never store credentials or tokens here.

## Mission

- Build a maintainable Android 17 / API 37 desktop platform for PS4 Fat, Slim and Pro hardware. This is a native PS4 platform effort, not Android TV, a conventional ROM port or a QEMU-only project.
- Preserve the established Android desktop and Ruby Desktop direction, including window management, keyboard and mouse input, launcher behavior, terminal use and Linux VM functionality. Do not replace desktop components without evidence.
- Prioritize blockers to reaching the Android startup menu and a functional physical PS4 desktop.

## Repository identity and legacy work

- The active repository is [`theJetsetlife/ps4-android-platform`](https://github.com/theJetsetlife/ps4-android-platform), normally on `main`. Confirm the checkout path, `origin`, branch and status before work that changes Git state.
- The older [`theJetsetlife/googlebook-android-ps4`](https://github.com/theJetsetlife/googlebook-android-ps4) repository is the legacy BOOT28 project. Never push commits, branches, tags or releases there, and never open pull requests there.
- Before implementing a feature, inspect whether its implementation, tests, patches, logs or other supporting evidence exists in the legacy repository. Review the actual source, dependencies, provenance, target revision and compatibility before reuse or migration. Preserve history and identify unmigrated work. The newer repository's smaller scope does not show that earlier platform work is obsolete.
- Do not assume the repositories are synchronized. Do not copy legacy files into the active repository without source-level review and a compatibility reason.
- Before every push or pull request, reconfirm the canonical GitHub remote, target branch and commit SHA. Push only to `theJetsetlife/ps4-android-platform`. The user is comfortable with pushing authorized, reviewed work.

## Architecture and source research

- Map the boundaries among Android framework and product configuration, PS4 device tree, kernel and boot flow, Linux DRM/KMS, Mesa, minigbm, EGL/GLES/Vulkan, Composer, SurfaceFlinger, services and physical hardware before changing code.
- Treat Liverpool APU, PS4 Southbridge revisions, Radeon Southern Islands, RadeonSI and RADV as first-class requirements. Investigate GPU submission, memory, display controller, HDMI setup, mode setting, fences and Android buffer integration as separate stages.
- Use the configured AOSP RAG MCP as the preferred upstream research source for Android interfaces, init, SELinux, graphics, build behavior and Android 17 changes. Retrieve the relevant source, compare it with the checked-out AOSP revision and active implementation, then adapt only what fits PS4. Never claim an MCP lookup that did not happen. Keep its credentials out of this repository.
- Use `device/google/cuttlefish` and Android 17 `hardware/interfaces` as references for product, init, VINTF and AIDL patterns. Do not transplant code blindly.
- Keep AOSP searches scoped to the relevant `device/<vendor>/<board>`, `hardware/interfaces`, `system/sepolicy`, `build/soong`, `device/google/cuttlefish`, or exact Mesa/libdrm subtree. Never run `grep`, `rg` or `find` from the full AOSP root.
- Preserve supplied PS4 GPU documents, Radeon SI register and ISA references, and the `orbis-ports/ps4-mesa-docs` material as research inputs. Orbis VideoOut and winsys interfaces are not Linux DRM implementations.
- Retain `ddr3_ps4.c` as a reference for possible later implementation. Do not discard or implement it prematurely.

## Engineering workflow

- Before changing code, inspect the actual implementation, build definitions, tests, history, dependencies and prior decisions. Identify the source owner, cross-layer effects, regression risks and a measurable acceptance check.
- Boot integration work is authorized to proceed alongside other platform work. When the user requests a read-only audit, complete that audit before making source, remote or push changes.
- Make the smallest supported change. Prefer Soong `Android.bp` over `Android.mk`, and verify unfamiliar module properties against `build/soong`.
- Use the installed Android CLI for environment, SDK, dependency, build, diagnostic and integration tasks wherever it supports them. Inspect its available commands first. Combine it with native AOSP tools such as Soong/`m`, Kbuild and Meson instead of recreating their capabilities.
- Never modify generated `out/` files. Prefer targeted builds such as `m <module>` over full-tree builds. Inspect command exit status, artifacts and relevant logs.
- Keep working through authorized outstanding tasks instead of ending with a status-only report. Give concise progress updates and explain what a build or test actually proves.

## Kernel, boot and CPU compatibility

- Treat PS4 kernel support and boot integration as platform infrastructure. Verify kernel source and revision, configuration, patches, boot image wiring, initramfs, partition layout, boot arguments and Android init against the real implementation and evidence.
- Preserve functioning hardware-specific code and CPU translation layers unless measurements show a correctness or performance problem. Do not add unnecessary emulation where native execution or existing static translation suffices.
- Do not infer ARM64 application compatibility from APK installation. Verify native bridge execution, JNI behavior, instruction coverage, correctness and performance.
- Keep physical runtime testing suspended until full integration reaches the Android startup menu. Hardware tests are suspended until that same milestone.
- QEMU is authorized as a secondary verification mechanism for framework, userspace, service and API behavior. It is not the priority and cannot prove PS4 HDMI, GPU synchronization, memory behavior, peripherals or performance.

## Graphics and validation

- Validate in layers. Kernel checks cover DRM registration, GPU identity, VRAM/GTT, connector and mode state, interrupts, page flips and synchronization. Native checks cover Mesa loading, EGL/GLES/Vulkan, GBM allocation, formats/modifiers, DMA-BUF import/export and fences. Android checks cover gralloc, Composer, SurfaceFlinger, BufferQueue and presentation. Desktop checks cover launcher, windows, input, applications and sustained use.
- Distinguish initialization from functional rendering and sustained hardware output. Passing one layer does not prove the next.
- Label each result as host, virtualized or physical PS4. Report features as implemented, built, boot-tested, virtually validated, physically validated or measured. Never mark a feature complete because code exists or an APK installs.

## Security and reliability

- Preserve Android Treble, SELinux enforcement, AVB, verified boot, ADB authentication, service isolation, file ownership, storage integrity and recovery/update behavior wherever hardware permits.
- Never grant broad `sysfs` or `proc` access. Label only required stable `/sys/devices/...` entries in `genfs_contexts`, use narrow permissions and preserve `neverallow` rules.
- Never disable SELinux, AVB, verity or other security checks just to start a service. Identify the precise conflict and consequences when hardware requirements prevent a control.

## Documentation and resources

- Keep root `AGENTS.md`, the PS4 development skill, architecture notes, hardware compatibility, build/deployment instructions, test procedures, known limitations and regression evidence concise and accurate.
- Record source revisions, upstream references, build commands and test results. State what remains unverified.
- The host has 64 GB RAM, and the HDD can bottleneck builds. Use available memory effectively, inspect disk and memory I/O before calling a build stalled, and avoid unnecessary full-tree scans or repeated binary processing.
