# Android 17 warning-fix candidates

The changes below are candidates for review against Android 17. The [NVMe resume](../../BUILDING.md#nvme-resume)
retains the product8 overlay. These candidates are not staged. Do not edit the live
source during a build. Mesa provenance requires an exact patch match, so
review and integrate accepted changes into the canonical overlay before
staging them for a subsequent build. Preserve the same output tree.

| Patch | AOSP project and base revision | Warning and change | Verification still required |
| --- | --- | --- | --- |
| `minigbm-handle-data-size.patch` | `external/minigbm` `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` | Replaces `offsetof` on the non-standard-layout `cros_gralloc_handle` with the same `sizeof(handle) - sizeof(native_handle_t)` size calculation already used by `cros_gralloc_driver.cc`. | Link the mapper and allocator and check Android buffer imports. |
| `frameworks-gralloc4-check-service.patch` | `frameworks/native` `ae266dcb706d083868578cfedce381ef44488a07` | Uses `AServiceManager_checkService` in Gralloc4's isolated-UID branch. Android 17 r1 Binder docs define this as immediate/nonblocking; regular callers retain `waitForService`. | Check service startup with both caller types, especially absent or late services. The isolated path no longer polls for five seconds. |
| `mesa-radeonsi-cxx-primitive-map.patch` | `external/mesa3d` `875160ed32cc5bc32777fa04870a0a57ed38c987` | Replaces the C99-indexed array in C++ with an explicit switch preserving all 16 primitive-to-register mappings and the bounds assertion. This location is outside the PS4 overlay hunk in the dirty source file. | Link RadeonSI and test draws and invalid input handling. |
| `mesa-android-diagnostics.patch` | `external/mesa3d` at the same revision with the PS4 overlay | Uses explicit component and field masks, removes duplicate SDMA initializers, bounds formatting, uses owned strings for variable lengths and gives tokenizers local state. | Link RADV and Gallium. Exercise SDMA, shader strings, OpenCL mangling, ACO diagnostics, HUD labels and extension parsing. |

Both Mesa patches passed `git apply --check` together. In an isolated tree
they reproduced all 26 tested source files byte for byte. The retained Meson
`compile_commands.json` supplied the Android API 37 x86-64 commands. With
outputs redirected and the live tree read-only, 34 objects compiled, including
nine RadeonSI generation variants. The checks promoted the relevant
`c99-designator`, `initializer-overrides`, `constant-conversion` and
`deprecated-declarations` warnings to errors. A source comparison matched
all 16 primitive mappings against the enum and generated register names.
The five mask and SDMA objects matched the previous release objects byte
for byte. Link, product inclusion and runtime tests remain open.

Minigbm and Gralloc4 were tested in isolation using the product8 Android
Clang commands from the prerequisite phase, with the live source and
outputs mounted read-only. For minigbm, `git apply --unidiff-zero` requires
the pinned base with the [current AMDGPU overlay](../../hardware/ps4/graphics/mesa/patches/README.md#minigbm).
Fifteen minigbm and two Gralloc4 objects compiled with
`-Werror=invalid-offsetof` and `-Werror=deprecated-declarations`.
Android Clang r584948b's `llvm-dis` showed identical non-metadata IR for
all fifteen minigbm objects. For each Gralloc4 object the only non-metadata
differences were the isolated lookup call and its declaration. The regular
`waitForService` path remained intact. Keep that candidate separate pending
Binder startup tests. No candidate is in the running build.

Host ASan/UBSan checks passed for the PS4 minigbm and client-target tests
with mocked DRM calls. A separate host exercise of Android 17's
`libcutils/native_handle.cpp` verified the descriptor offset, data size,
clone, independent close and integer payload for one through five real
file descriptors. This does not exercise an Android allocator process.

The build log also has a large set of AOSP Kotlin/Java deprecation and API
surface warnings. Use the completed log and
[`docs/BUILD-DEPRECATIONS.md`](../../docs/BUILD-DEPRECATIONS.md) to sort those
by source owner and verify proposed replacements against the same Android 17
revision. Do not bulk-edit upstream framework APIs without checking their
behavior and compatibility.
