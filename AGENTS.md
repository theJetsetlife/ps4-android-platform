# PS4 Googlebook engineering rules

This repository is the PS4-specific layer for an Android 17 (API 37) x86-64 desktop product. Treat the full AOSP tree as a separate checkout. Use `ANDROID_BUILD_TOP` and named source/output variables instead of assuming the current directory is AOSP.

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
- The current repository has no PS4 kernel tree or kernel/boot integration. Do not claim the product boots, that Liverpool is correctly identified by amdgpu, or that peripherals and ARM64 apps work without source and test evidence.
- Hardware testing is suspended until the Android startup menu is reached. QEMU is authorized for focused verification only and is not the priority or evidence of PS4 hardware compatibility.

## Change and validation workflow

1. Identify the source owner and the affected cross-layer interfaces.
2. State a measurable acceptance check before changing code.
3. Make the smallest change that preserves known working behavior.
4. Run the focused build or test. Inspect its exit status and relevant logs.
5. Report status precisely as implemented, built, boot-tested, virtually validated or physically validated. State unresolved failures and blockers.

Do not disable AVB, SELinux, neverallow checks or other security controls to make a service start. Do not treat a test at one validation layer as proof of later layers.
