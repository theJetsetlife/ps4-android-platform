# PS4 Googlebook engineering rules

This repository is the PS4-specific layer for an Android 17 (API 37) x86-64 desktop product. Treat the full AOSP tree as a separate checkout. Use `ANDROID_BUILD_TOP` and named source/output variables instead of assuming the current directory is AOSP.

## Mandatory project baseline

Before planning, researching, modifying, building, testing or committing, read `requests.md` in full. It is the authoritative user-maintained statement of product direction, standing requirements, repository rules and validation policy. Also read the relevant specialist skill and current architecture/build documentation. Do not rely on memory from another chat or agent.

If a new explicit user instruction changes the baseline, follow the latest instruction and update `requests.md` when appropriate. If requirements conflict and the user's intent is unclear, stop and ask rather than silently weakening or reinterpreting them. A read-only audit must remain read-only.

## Source discovery

- Never run `grep`, `rg` or `find` from the AOSP root. Scope AOSP searches to the relevant `device/<vendor>/<board>`, `hardware/interfaces`, `system/sepolicy`, `build/soong` or `device/google/cuttlefish` subtree. For GPU work, limit Mesa and libdrm searches to the exact `external/mesa3d` or `external/libdrm` subtree and target symbols.
- Use the configured AOSP MCP service for upstream discovery when its tools are available. It uses `https://aosp-rag.lightrion.com/mcp/` and the `AOSP_RAG_TOKEN` environment variable. Never store its credential in this repository. Verify every finding against the checked-out Android 17 source and this repository. If MCP is unavailable, say so and continue from local evidence.
- Inspect existing code, build definitions, tests and history before proposing a change. Keep upstream Android, PS4-specific logic, kernel behavior and shared interfaces distinct.

## Android integration

- Prefer Soong `Android.bp`. Verify unfamiliar module properties in the relevant `build/soong` source. Keep `Android.mk` only where an existing Make-only integration requires it.
- Model board, init, VINTF and AIDL HAL integration on the matching Android 17 implementation in `device/google/cuttlefish` and `hardware/interfaces`. Adapt contracts to PS4 hardware rather than copying another device's behavior.
- Keep Treble boundaries and SELinux enforcing. Never grant broad `sysfs` or `proc` access. Label only required device paths, using specific `/sys/devices/...` entries in `genfs_contexts`.
- Do not edit generated files in `out/`. Use Soong, Kbuild, Meson or the installed Android CLI for the artifact it owns. Prefer targeted module builds such as `m <module>` over full-tree builds.

## PS4 platform boundaries

- Preserve the Android desktop direction and established Ruby Desktop behavior. Do not substitute Android TV components.
- Treat `device/sony/ps4/BoardConfig.mk`, product definitions, Composer3, minigbm, DRM/KMS, RadeonSI and RADV as connected layers. A compiled driver does not prove kernel support, HDMI output, SurfaceFlinger composition or hardware operation.
- Verify whether kernel and boot integration actually exist in the active source tree before making claims. Product configuration alone does not prove that kernel, boot, init-boot, vendor-boot or recovery images are built or used.
- Before implementing a capability, inspect the legacy Googlebook repository for prior code, tools, tests and evidence; review provenance, dependencies and Android 17 compatibility before adapting anything. Keep all development and pushes in this canonical repository.
- Physical PS4 hardware testing is suspended until the integrated system reaches the Android startup menu. QEMU is authorized only as secondary verification and cannot prove PS4 hardware compatibility.

## Change and validation workflow

1. Verify the canonical repository, branch and working-tree state before changing Git state. Preserve uncommitted user work.
2. Identify the source owner, exact upstream/API revision and affected cross-layer interfaces.
3. State a measurable acceptance check before changing code.
4. Make the smallest change that preserves known working behavior.
5. Run the focused build or test. Inspect exit status, artifacts and relevant logs.
6. Review the final diff and report evidence, limitations and next blockers.

Use the precise status vocabulary in `requests.md` (specified, implemented, built, host-tested, virtually validated, boot-tested, physically validated and measured). Never present mocked, host or QEMU results as physical PS4 validation.

Do not disable AVB, SELinux, verity, `neverallow` checks or other security controls to make a service start. Do not treat a test at one validation layer as proof of a later layer.

## Kernel and boot image generation gate

Before compiling a PS4 kernel or invoking Android boot-image targets, follow `docs/BOOT-INTEGRATION.md`. Do not generate either artifact until Ruby compatibility input, kernel provenance, Android 17 product handoff, PS4 packaging contract and artifact checks are recorded as passed. Preserve Ruby Desktop as a required platform input.
