# Android 17 warning-fix candidates

These source patches address warning sites found in the active Android 17
product build. They are **prepared but not applied or compiled** because the
`droid` build is still running against the source checkout. Preserve its input
tree until Ninja exits; then apply each patch to its own pinned AOSP project,
build the affected targets, and resume `droid` incrementally.

| Patch | AOSP project and base revision | Warning and change | Verification still required |
| --- | --- | --- | --- |
| `minigbm-handle-data-size.patch` | `external/minigbm` `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` | Replaces `offsetof` on the non-standard-layout `cros_gralloc_handle` with the same `sizeof(handle) - sizeof(native_handle_t)` size calculation already used by `cros_gralloc_driver.cc`. | Build minigbm mapper/gralloc targets; run handle import/clone/close tests and verify descriptor and integer counts/layout are unchanged. |
| `frameworks-gralloc4-check-service.patch` | `frameworks/native` `ae266dcb706d083868578cfedce381ef44488a07` | Uses `AServiceManager_checkService` in Gralloc4's isolated-UID branch. Android 17 r1 Binder docs define this as immediate/nonblocking; regular callers retain `waitForService`. | Build `libui`; verify isolated and regular allocator service startup paths, including service absent and late-start cases. |
| `mesa-radeonsi-cxx-primitive-map.patch` | `external/mesa3d` `875160ed32cc5bc32777fa04870a0a57ed38c987` | Replaces the C99-indexed array in C++ with an explicit switch preserving all 16 primitive-to-register mappings and the bounds assertion. This location is outside the PS4 overlay hunk in the dirty source file. | Build RadeonSI and compare mapping for every valid primitive, bounds and default behavior; check the existing PS4 overlay still applies and is unchanged. |

Each patch passed `git apply --unidiff-zero --check` against the corresponding
current Android 17 source project. The minigbm hunk is intentionally
zero-context because the source contains whitespace-only blank lines around
the single-line change; pin and verify the project revision before applying
it. The `external/mesa3d` source file has a separate
local PS4 overlay modification; the patch hunk was checked against that
working file without changing it. These application checks do not prove
behavior, compilation, or final product inclusion. Do not suppress the
diagnostics if a patch fails its focused checks.

The build log also has a large set of AOSP Kotlin/Java deprecation and API
surface warnings. Use the completed log and
[`docs/BUILD-DEPRECATIONS.md`](../../docs/BUILD-DEPRECATIONS.md) to sort those
by source owner and verify proposed replacements against the same Android 17
revision. Do not bulk-edit upstream framework APIs without checking their
behavior and compatibility.
