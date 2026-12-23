# Compiler diagnostics: PS4 product builds

See the [current hardware checkpoint](HANDOFF.md) for the tested image and
[replay guide](../reproduce/README.md) for the active build procedure.
The investigations below retain their original build context.

## Product 38 · 22 December

The full `m -j2 selinux_policy systemimage vbmetaimage superimage` pass and
subsequent `m -j4 selinux_policy VmTerminalApp systemimage vbmetaimage superimage`
repack both succeeded with zero errors, passing `sepolicy_neverallows` and
`apex_sepolicy_tests`. Running `m -j4` when `frameworks/base` triggers all four
`metalava` API-stub JVMs simultaneously (~14 GiB RSS each) can trip `systemd-oomd`
(`exit 143`); use `m -j2` whenever framework API stubs regenerate.

## Product 36 · 20 December

The image build succeeded. The combined log contained 7,390 lines with
lowercase `warning:`, including 5,514 under frameworks/base and 1,042 under
packages/apps. These are occurrences, including repeated module variants.
The two warnings in DesktopDisplayModeController.kt concern the future
Kotlin annotation target at lines 70 and 71. The new desktop branch compiled.

The VM death callback warning identified a real argument reversal. The
[isolated correction](../patches/android17/README.md#vm-stop-callback-candidate)
cleared that diagnostic. It is outside Product 36. The candidate compile
still produced 39 warnings. Missing references to GenericDocument and
AppFunctionContext also recur in the product log. Keep runtime coverage
for web app shortcuts and Settings on the hardware checklist.

## Product 35 · 20 December

The incremental Android build passed. The completed log recorded the
following upstream diagnostics. Counts refer to occurrences in this build.

* R8 reported 1,991 duplicate program and library type definitions across
  ExtServices-sminus (1,453), Photopicker (532), HealthConnectController
  (5) and EyeDropper (1). Review the libraries on each app's classpath.
* R8 also reported a missing GenericDocument reference in WebAppTemplate
  and AppFunctionContext in Settings. Compilation passed. The affected
  app paths still need runtime checks.
* AAPT2 reported 19 duplicate definitions in the generated framework-res
  manifest and three generated external Android IDs in QuickSearchBox's
  searchable_item_preference.xml.
* Mesa's meson.build line 599 used the compiler default for the TLS dialect.
  Meson flagged the list form of shared_library name_prefix for future
  deprecation. Neither diagnostic stopped the graphics build.

## Product 27 build · 19 December

The incremental `m -j6 droid` target completed successfully in 56m59s
(2,408 Ninja steps). Its log contains 1,269 `ErrorWhenNew` metalava warnings.
The counts below were checked against the completed log. These diagnostics
come from generated or upstream AOSP API documentation, not PS4-owned source:

| Diagnostic | Count | Meaning |
| --- | ---: | --- |
| `UnresolvedLink` | 1,108 | Missing documentation references in generated API docs. |
| `RequiresPermission` | 64 | Permission annotations are absent or not resolved in the generated docs. |
| `UnexportedFlaggedApi` | 53 | A flag annotation references a flag not exported by the API docs. |
| `EqualsAndHashCode` | 24 | Existing upstream `equals`/`hashCode` documentation or implementation mismatch. |
| `MalformedDocReference` | 16 | Malformed references in upstream documentation. |
| `UserHandle` | 2 | Existing API documentation diagnostics involving `UserHandle`. |
| `MissingGetterMatchingBuilder` | 1 | Builder property has no matching getter in the API surface. |
| `UnflaggedApi` | 1 | Existing API surface uses an API not covered by a flag. |

These are metalava `ErrorWhenNew` documentation diagnostics rather than
compiler errors. No PS4-specific warning or fatal action appeared in the
completed log. Do not suppress them globally or patch generated `Manifest` or
`R` sources. Classify any new diagnostic by its owning source before deciding
whether it belongs to this product.

## Product 14 framework rebuild, 18 December

The `framework-minus-apex` and `libhwui` passes for the
[JNI registration repair](HISTORY.md#product-14-the-zygote-abort-on-the-1223-pacific-baikal-boot)
returned zero. No diagnostic names `Bitmap.java`, `HardwareRenderer.java` or
`libs/hwui/jni/Bitmap.cpp`. The two `error:` matches in the log are the
`thiserror` crate name, not diagnostics.

This repair is the case that compiler diagnostics cannot catch. A
`JNINativeMethod` table and its Java class compile independently, so a
registered method with no declaration produces no warning and aborts the
process at run time instead. `tools/check_jni_registration.py` closes that
gap at the source level and runs before Soong in `tools/build_product.sh`.
Treat a failure from it as a build error, not a warning: it means the next
boot would loop.

The metalava diagnostics in this pass are upstream documentation checks, all
`ErrorWhenNew` and none from PS4 code: 1,562 `UnresolvedLink`, 116
`RequiresPermission`, 46 `EqualsAndHashCode`, 30 `UnexportedFlaggedApi`, 24
`MalformedDocReference`, and single-digit `UserHandle`, `UnflaggedApi` and
`MissingGetterMatchingBuilder`. Two `EqualsAndHashCode` warnings fall in
`graphics/java/android/graphics/Region.java:389`, which this project did not
change; `Region` defines `equals` without `hashCode` upstream. Changing it
alters collection behavior for every caller, so the upstream behavior stays
and the diagnostic stays enabled.

`javac` also reports that the `UnsupportedAppUsageProcessor` annotation
processor supports `RELEASE_17` while the build passes `-source 21`. That is
an upstream processor metadata gap, not a PS4 configuration error. Review it
again when the annotation processor is updated; do not suppress it.

## Image builds, 18 December

The first full Android 17 `droid` target completed in 9h22m with 128,793
Ninja actions. The image passes reuse that tree. The earlier target-name
failure was corrected to `fastboot_info`. A/B group sizing now reserves
1 MiB below half of the 14 GiB super partition for the dynamic group.

The product 12 image build completed in 16m55s. When reviewing the next log,
distinguish missing Google device overlay globs during packaging from a
failed PS4 action. Check the first `FAILED:` line, compiler diagnostics,
the final exit status and [packed image verification](../BUILDING.md#incremental-image-build).
An early 100% counter can refer to just the Make parser or Soong bootstrap.

Product 13 brings in the standard audio APEX. The Android 17 A2DP and
LE Audio offload versions of `IHciProxy.aidl` both emit `-Wmixed-oneway`.
Each waits for `registerCallbacks` and marks `sendPacket` one-way. Changing
the IPC behavior needs a coordinated review of both endpoints. The PS4
product leaves the upstream interfaces and diagnostic enabled.

The first image pass took 33m19s. The following incremental pass took
14m12s and completed with `check-vintf-all` at 182/182. Both returned zero.

The initial audio build emitted ten Clang diagnostics for comparisons
between floats and constants generated as unnamed enums. The
[audio patch](../patches/android17/README.md#audio-range-checks) gives
each limit its numeric comparison type. The final pass recompiled all four
changed C++ files with zero float-to-enum diagnostics. Three separate deprecations
concern the earlier mmap descriptor and two legacy bus connection checks.
Keep the compatibility behavior until the supported client versions and
device routes have been tested.

The policy compiler also reports an empty permission set for
`hal_vm_capabilities_default.te`. In this tree the `fd` class has only
`use`, so its complement is empty. The upstream assertion stays in place.

The [Baikal service crashes](BOOT-INTEGRATION.md#diagnosing-the-baikal-service-restarts)
were runtime failures after compilation. Symbolization requires the retained
binaries from that boot. Rebuilding the same source can change addresses.
The Product 27 SAMU probe messages were kernel runtime events, not compiler
warnings. That probe and its checker were removed because the user prohibited
SAMU and the logs did not establish Linux hardware support. The kernel
correction is tracked in the [boot integration report](BOOT-INTEGRATION.md#product-27-included-an-unverified-samu-probe).

## Product10 warning checks, December 17

The live prerequisite and Mesa stages succeeded. All five new libraries
passed Android's ELF checks. No compiler warning in either stage names
Mesa, minigbm or the PS4 source. Meson reported that it cannot execute
its TLS dialect probe while cross-compiling and used the compiler default.
Three upstream deprecation diagnostics came from sysprop and IGpuService.
Changing the latter's parcel wire format requires compatibility testing.

### Isolated Java and DEX checks

The [Java patches](../patches/android17/README.md#api-37-compiler-and-java-annotations)
address the following previous diagnostics. Replaying the applicable
javac commands with the extra classpath entries removed 173 missing enum
warnings. The JAR entries matched by content for the two Cronet modules
(73 and 81 classes), WifiDialog (7), AdServices (36) and NetworkStack
(289). Jar Jar produced exactly two NetworkStack annotation classes.
The Java 21 processor test used a constructor, a field, a method with a
pattern switch, and an ignored implicit member. The classes and generated
`.uau` index matched. A deliberately wrong signature still failed.
These tests do not establish platform-wide integration.

The pinned cp2a D8/R8 9.2.12-dev produced 217 API 37 warnings in the
previous combined log. The same issue reproduced with a single class
with and without `--android-platform-build`. The cp2a wrappers compiled
against Android 17 QPR2's 9.5.11-dev. With the new compiler, Conscrypt,
WebApp stubs and EyeDropper each emitted readable DEX with unchanged class
lists (76, 4 and 4,572 classes) and no API warning. EyeDropper still
reports ListenableFuture in the input and Guava library. No diagnostics
were filtered. EyeDropper DEX size changed by eight bytes. Equal class
lists cannot establish behavioral equivalence.

### Prior product9 log

The previous combined product9 log contained 10,944 case-insensitive
`warning:` lines, 9,177 distinct after stripping ANSI escapes and
surrounding whitespace. This includes restarted actions. Of those lines
4,855 were located under frameworks/base and 2,512 under packages/apps.
Do not apply those counts to a fresh build. Preserve diagnostics in
generated AIDL and proto files and fix their source definitions or
generators when appropriate.
The narrower `warning:` count omits 1,990 R8 `Warning in` entries and
resource `warn:` messages. Counting all three formats and Kotlin `w:`
yielded 13,426 messages. Duplicate R8 types were concentrated in
ExtServices-sminus and Photopicker. Preserve these separately when
comparing compiler revisions.

The [current overlays](../hardware/ps4/graphics/mesa/patches/README.md)
reproduce all changed files on the pinned projects. Replaying the saved
commands in scratch produced zero warnings for 34 Mesa objects (26 source
files), 15 selected minigbm C++ objects and three libui Gralloc4 variants.
The isolated UID now uses a single `AServiceManager_checkService` lookup.
Regular callers still wait for service registration. This requires
runtime timing tests. Gralloc0 also passed the vendor syntax check.

The old HIDL allocator is outside this product's AIDL allocator path.
A broader syntax check found another signed comparison there. The
[standalone fix](../patches/android17/minigbm-hidl-allocator-indices.patch)
uses size_t in both the allocation and rollback loops and passed the
same check. It is not part of the active build. Keep it separate until
that allocator is selected or the next overlay refresh is scheduled.

## Product8 interrupt and product9 continuation

Product8 passed the integrated Mesa stage. The user requested an interrupt
during `droid` at 22:14 PST on December 16. The shutdown trace followed
that interrupt. There were zero lines beginning with `FAILED:` and 44
lines containing `warning:` (case-insensitive) in the incomplete log.
These counts cannot establish a reduction from a full run.

`work/product8.log` SHA-256
`ec13b4f03cc1e0ff2e39c2743c7b187f7ad1f0bd621cf46ece830c7119bdd3a0`.
Use the [product9 log](../BUILDING.md#nvme-resume) for the NVMe run.
Separate transfer diagnostics from compiler output. Recheck the first
failing command and group warnings by owner after termination.

## Product7 final log, 2026-12-16

The incremental product build stopped after the ELF checker reported
18 unresolved imports across 16 distinct `LIBNATIVEWINDOW` symbols. The
first failed checks were `vulkan.radeon` (5) and `libEGL_mesa` (13) at
119,347 and 119,348 of 133,108 actions. Other jobs printed progress through
120,088. The final Ninja exit status was 1.

The vendor library exports all 16 symbols unversioned. In product8, the
relinked EGL and RADV have no remaining `@LIBNATIVEWINDOW` imports.
Android's `check_elf_file` passed for all five staged libraries using the
product graph's SONAMEs, shared-library inputs and 16 KiB alignment check.
This direct check did not alter build stamps.

The final `work/product7.log` has 184,427 lines and SHA-256
`dfc0658a2541c467e0a1049c5235795137e9dda9be7a0ee9f88c9d654ca21e6c`.
The local `work/product7-warnings.txt` groups 10,058 warning lines into
8,796 distinct trimmed lines with counts. Of these occurrences, 9,760 have
a source location, with 8,732 distinct file, line and message groups.
5,071 mention deprecation, 2,291 concern annotation targets and 679 contain
`ErrorWhenNew`. Categories overlap. No warning line names `hardware/ps4/`
or `device/sony/ps4/`. The largest source groups are `frameworks/base`
(4,829), `packages/apps` (2,507) and `packages/modules` (702).

Mesa accounts for 82 located warnings, including 67 deprecated calls,
9 C99 designators in C++, 4 mask conversions and 2 duplicate initializers.
The minigbm handle-size warning appears 39 times and the Gralloc4 allocator
lookup warning appears 7 times across variants. Keep the interrupted product8
log separate from these counts.

## Earlier product7 snapshot

The source log for the earlier interim count is
`$HOME/Documents/Codex/2026-12-15/updated-and-pushed-to-the-canonical/work/product7.log`.
At the 2026-12-16 14:47 PST snapshot it had reached 55% (74,446/133,849 Ninja
actions) and reported 6,158 `warning:` lines. Of these, 2,561 include a
deprecation diagnostic, 2,197 are Kotlin annotation-target notices, 593 are
Metalava `ErrorWhenNew` notices, and 9 are C99 array-designator warnings in
Mesa C++ source; these categories overlap. No `FAILED:`, `fatal error:`,
compiler `error:`, or `ninja: build stopped` marker was present. These counts
are interim, include diagnostics printed by several tools, and may include
duplicate emissions. Recompute unique source/location/message groups from the
complete log after the build exits. Do not change active AOSP inputs while
Ninja is running.

A source/location parse of that snapshot found 5,950 warnings across 5,247
distinct path/line/message groups; repeated build variants account for many
occurrences. It found no warning location under `hardware/ps4/` or
`device/sony/ps4/`. The largest owner is `frameworks/base` (4,300 lines in
this log), followed by `packages/modules` (563) and `packages/apps` (303).
This does not make those diagnostics irrelevant: the full inventory and
owner-specific fixes remain part of post-build cleanup.

The loud `ErrorWhenNew` messages are Metalava documentation/API-surface
diagnostics. Android 17 r1 Soong source (`build/soong/java/droidstubs.go`)
configures documentation issues as `warning_error_when_new` for the exportable
stub path and separately promotes ordinary warnings for API lint. Metalava
prints the former with `warning:` and an `(ErrorWhenNew)` suffix. The suffix
does not mean Ninja has failed, but it marks API issues that must be reviewed.

One concrete example is `THREAD_NETWORK_PRIVILEGED`: AOSP 17 r1 declares it in
`frameworks/base/core/res/AndroidManifest.xml` as a `signature|privileged`
permission marked `@SystemApi @hide`; the Thread framework annotates the API
with that permission, and `ThreadNetworkControllerService` enforces it. The
Metalava warning therefore concerns the permission's visibility in the
generated API surface, not an absent runtime declaration or service check.
Review the API-surface mismatch after this build. Lightrion AOSP MCP returned
the Android 17 r1 Soong, manifest, framework API and service source. The MCP
could not resolve the `tools/metalava` project SHA at r1, so Metalava's
severity implementation was cross-checked against the pinned local checkout
at `e33bb96bcd3279859f4d824ba3d17a36b56c2f68`.

## Historical product4 snapshot

The detailed list below is a historical diagnostic snapshot from
`product4.log`. It is retained for comparison with the final counts above.
It covered 69,475 log lines and contained 692 matching warning occurrences at
580 distinct source/message lines. No matching diagnostic in that snapshot
identified `hardware/ps4` or `device/sony/ps4`.

Notable categories include `sprintf`/`vsprintf` and non-thread-safe `strtok`
in Mesa, deprecated Binder service lookup and `Parcel` string APIs in framework
code, deprecated GraphicBuffer/AHardwareBuffer casts in codec2, and Kotlin/Java
API deprecations in framework and application modules. Check the precise owner,
replacement behavior and source revision before changing an API; do not
suppress diagnostics merely to hide them.

## Remediation queue

Use the completed job log to update this table. Keep source diagnostics,
toolchain diagnostics and generated API warnings separate. Repeated messages
from different build variants can share a single cause.

| Area | Current evidence | Remaining check |
| --- | --- | --- |
| Mesa formatting, tokenization, masks and primitive map | The refreshed overlay compiled and all five libraries passed ELF validation. | Exercise the changed paths on hardware. Keep Meson’s cross-compilation TLS probe notice separate. |
| Minigbm handle layout, callback order and signed comparisons | The selected allocator and mapper compiled without the original warnings. | Test real allocation, import and rollback. The old HIDL allocator has its own optional patch. |
| Gralloc4 allocator lookup | Isolated callers now check once. Regular callers wait for registration. | Test absent and delayed allocator startup under both identities. |
| D8 and R8 | The [pinned QPR2 compiler](../patches/android17/README.md#api-37-compiler-and-java-annotations) removed the API 37 warning on three sample inputs. | Check dependent targets through Soong. The initial product10 invocation uses cp2a tools. |
| Java annotations | Five isolated classpath tests removed 173 enum diagnostics across 486 byte-identical classes. The Java 21 processor fixture passed positive and negative tests. | Check actual module dependencies and generated indexes in Soong. |
| Java 11 host tools | With `--release 11`, JSR305 compiled without the system modules warning and retained 35 class files byte for byte. | Check host modules individually for incompatible module flags or use of newer JDK APIs. |
| Duplicate R8 types | EyeDropper includes ListenableFuture in its input and Guava library. | Trace upstream static and shared dependencies. Avoid a global classpath override. |
| Binder strings and codec2 casts | The existing wire formats and buffer lifetimes constrain replacements. | Check both ends of each transaction or buffer transfer before changing the API. |
| AOSP framework, Kotlin, AIDL and Metalava | Upstream diagnostics remain. | Compare the affected source or generator against the pinned platform and run its own tests. |

### Historical product4 diagnostics

The complete distinct warning lines follow. Counts refer to this snapshot.
To locate newer diagnostics in the final log, search for `warning:.*deprecat`,
`deprecated.*warning`, and `\[-Wdeprecated` case-insensitively; also inspect
surrounding compiler output. This search is not a guarantee that every
compiler's differently formatted warning is covered.

<details>
<summary>Detailed compiler warnings</summary>

```text
[4 occurrence(s)]    44 |     [[deprecated("WARNING: VNDK casts beteween GraphicBuffer & AHardwareBuffer are UNSAFE and " \
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_debug.c:221:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_gpu_info.c:1940:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_gpu_info.c:1943:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_gpu_info.c:1945:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_gpu_info.c:1948:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_perfcounter.c:668:21: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_perfcounter.c:674:21: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_perfcounter.c:691:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_rgp.c:197:20: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_rgp.c:198:14: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_rgp.c:207:20: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/common/ac_rgp.c:208:14: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/compiler/aco_print_asm.cpp:171:21: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/compiler/aco_print_asm.cpp:206:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/compiler/aco_validate.cpp:1339:4: warning: 'vsprintf' is deprecated: vsprintf is often misused; please use vsnprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/vulkan/radv_debug.c:876:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/amd/vulkan/winsys/amdgpu/radv_amdgpu_cs.c:1594:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/glsl/glsl_parser_extras.cpp:909:20: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/glsl/glsl_parser_extras.cpp:909:62: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/spirv/vtn_opencl.c:113:19: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/spirv/vtn_opencl.c:42:34: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/spirv/vtn_opencl.c:51:25: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/spirv/vtn_opencl.c:77:25: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/compiler/spirv/vtn_opencl.c:80:25: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/hud/hud_context.c:325:12: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/hud/hud_context.c:327:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/hud/hud_cpu.c:185:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/hud/hud_cpu.c:285:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/postprocess/pp_mlaa.c:242:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:107:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:44:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:47:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:50:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:53:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:56:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:59:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:62:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:65:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:68:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:71:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:81:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:89:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_debug_describe.c:97:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_simple_shaders.c:1290:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_simple_shaders.c:1317:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_simple_shaders.c:395:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_simple_shaders.c:686:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/gallium/auxiliary/util/u_simple_shaders.c:718:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/main/extensions.c:182:15: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/main/extensions.c:182:52: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:373:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:380:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:383:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:386:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:389:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:392:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:399:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_print.c:404:10: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_statevars.c:1229:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_statevars.c:1312:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_statevars.c:1314:13: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/mesa/program/prog_statevars.c:1329:7: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/util/mesa_cache_db.c:222:4: warning: 'sprintf' is deprecated: sprintf is often misused; please use snprintf [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/vulkan/runtime/rmv/vk_rmv_exporter.c:687:20: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/vulkan/runtime/rmv/vk_rmv_exporter.c:688:14: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/vulkan/runtime/rmv/vk_rmv_exporter.c:697:20: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] ../../../../cleanroom/android17-full/external/mesa3d/src/vulkan/runtime/rmv/vk_rmv_exporter.c:698:14: warning: 'strtok' is deprecated: strtok() is not thread-safe; use strtok_r() instead [-Wdeprecated-declarations]
[1 occurrence(s)] /mnt/boot28/ps4-native-06a5fc8/out/soong/.intermediates/external/guice/guice/linux_glibc_common/javac/srcjars/external/guice/core/src/com/google/inject/internal/BytecodeGen.java:142: warning: [removal] AccessController in java.security has been deprecated and marked for removal
[1 occurrence(s)] /mnt/boot28/ps4-native-06a5fc8/out/soong/.intermediates/external/guice/guice/linux_glibc_common/javac/srcjars/external/guice/core/src/com/google/inject/internal/InternalFlags.java:125: warning: [removal] AccessController in java.security has been deprecated and marked for removal
[1 occurrence(s)] /mnt/boot28/ps4-native-06a5fc8/out/soong/.intermediates/external/guice/guice_munge/linux_glibc_common/javac/srcjars/Munge.java:189: warning: [removal] Boolean(boolean) in Boolean has been deprecated and marked for removal
[1 occurrence(s)] /mnt/boot28/ps4-native-06a5fc8/out/soong/.intermediates/external/guice/guice_munge/linux_glibc_common/javac/srcjars/Munge.java:195: warning: [removal] Boolean(boolean) in Boolean has been deprecated and marked for removal
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/compatibility/Bundle.kt:43:21: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/compatibility/Bundle.kt:55:21: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/contracts/OnboardingActivityApiContract.kt:226:67: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/contracts/annotations/OnboardingNode.kt:38:71: warning: 'static enum entry INVISIBLE: ForegroundOnboardingNode.UiType' is deprecated. Do not create new invisible UIs. Use http://___ to discuss alternative options.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/flags/DefaultOnboardingFlagsProvider.kt:11:40: warning: 'interface OnboardingFlagsProvider : Any' is deprecated. Should not be used anymore as all flags managed by default implementation are now static.Prefer using OnboardingChanges instead.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/metadata/OnboardingMetadata.kt:24:3: warning: deprecations and opt-ins on a method overridden from 'Any' may not be reported.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/metadata/OnboardingMetadataStore.kt:116:85: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/metadata/OnboardingMetadataStore.kt:150:22: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/nodes/AndroidOnboardingGraphLog.kt:12:33: warning: 'constructor(): DefaultOnboardingFlagsProvider' is deprecated. Should not be used anymore as all flags managed by default implementation are now static.Prefer using OnboardingChanges instead.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/nodes/AndroidOnboardingGraphLog.kt:3:8: warning: 'class DefaultOnboardingFlagsProvider : OnboardingFlagsProvider' is deprecated. Should not be used anymore as all flags managed by default implementation are now static.Prefer using OnboardingChanges instead.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/utils/Bundle.kt:113:17: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/utils/Bundle.kt:114:28: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/utils/Bundle.kt:289:22: warning: 'fun <T : Parcelable!> readParcelable(p0: ClassLoader?): T?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/android_onboarding/java/com/android/onboarding/utils/Bundle.kt:28:17: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/classfile/ConstantDouble.java:121: warning: [removal] Double(double) in Double has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/classfile/ConstantFloat.java:122: warning: [removal] Float(float) in Float has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/generic/DCONST.java:55: warning: [removal] Double(double) in Double has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/generic/FCONST.java:57: warning: [removal] Float(float) in Float has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/generic/FieldGen.java:178: warning: [removal] Float(float) in Float has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/generic/FieldGen.java:186: warning: [removal] Double(double) in Double has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/generic/LDC.java:104: warning: [removal] Float(float) in Float has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/generic/LDC2_W.java:61: warning: [removal] Double(double) in Double has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/verifier/VerifyDialog.java:427: warning: [removal] ThreadDeath in java.lang has been deprecated and marked for removal
[1 occurrence(s)] external/apache-commons-bcel/src/main/java/org/apache/bcel/verifier/VerifyDialog.java:428: warning: [removal] ThreadDeath in java.lang has been deprecated and marked for removal
[1 occurrence(s)] external/dagger2/hilt-compiler/main/java/dagger/hilt/android/processor/internal/viewmodel/ViewModelMetadata.kt:70:25: warning: 'fun requireType(typeName: TypeName): XType' is deprecated. Prefer using XTypeName or String overload instead of JavaPoet.
[1 occurrence(s)] external/gson/gson/src/main/java/com/google/gson/internal/bind/TypeAdapters.java:869: warning: [removal] AccessController in java.security has been deprecated and marked for removal
[1 occurrence(s)] external/junit/src/main/java/junit/framework/TestResult.java:145: warning: [removal] ThreadDeath in java.lang has been deprecated and marked for removal
[4 occurrence(s)] external/okio/okio/src/jvmMain/kotlin/okio/Buffer.kt:83:16: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[4 occurrence(s)] external/okio/okio/src/jvmMain/kotlin/okio/DeprecatedUpgrade.kt:20:12: warning: 'object -DeprecatedOkio : Any' is deprecated. changed in Okio 2.x.
[4 occurrence(s)] external/okio/okio/src/jvmMain/kotlin/okio/DeprecatedUpgrade.kt:21:12: warning: 'object -DeprecatedUtf8 : Any' is deprecated. changed in Okio 2.x.
[4 occurrence(s)] external/okio/okio/src/jvmMain/kotlin/okio/RealBufferedSink.kt:53:16: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[4 occurrence(s)] external/okio/okio/src/jvmMain/kotlin/okio/RealBufferedSource.kt:65:16: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[4 occurrence(s)] external/okio/okio/src/jvmMain/kotlin/okio/SegmentPool.kt:126:46: warning: 'val id: Long' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/av/media/codec2/vndk/platform/C2BqBuffer.cpp:190:27: warning: 'fromAHardwareBuffer' is deprecated: WARNING: VNDK casts beteween GraphicBuffer & AHardwareBuffer are UNSAFE and will be removed in the future [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/codec2/vndk/platform/C2BqBuffer.cpp:249:39: warning: 'toAHardwareBuffer' is deprecated: WARNING: VNDK casts beteween GraphicBuffer & AHardwareBuffer are UNSAFE and will be removed in the future [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/codec2/vndk/types.cpp:272:39: warning: 'toAHardwareBuffer' is deprecated: WARNING: VNDK casts beteween GraphicBuffer & AHardwareBuffer are UNSAFE and will be removed in the future [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/codec2/vndk/types.cpp:298:26: warning: 'fromAHardwareBuffer' is deprecated: WARNING: VNDK casts beteween GraphicBuffer & AHardwareBuffer are UNSAFE and will be removed in the future [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaCodecList.cpp:101:14: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaCodecList.cpp:159:37: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaCodecList.cpp:178:37: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaCodecList.cpp:90:14: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaMetadataRetriever.cpp:107:18: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaMetadataRetriever.cpp:212:33: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaMetadataRetriever.cpp:252:39: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaMetadataRetriever.cpp:302:33: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaMetadataRetriever.cpp:397:24: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaMetadataRetriever.cpp:71:14: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaPlayer.cpp:103:14: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IMediaPlayer.cpp:637:36: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IOMX.cpp:337:14: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libmedia/IOMX.cpp:784:47: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libstagefright/MediaCodecList.cpp:193:53: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libstagefright/MediaExtractorFactory.cpp:340:51: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/libstagefright/MediaExtractorFactory.cpp:54:55: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/module/foundation/AMessage.cpp:690:35: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/module/foundation/AMessage.cpp:733:50: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/module/foundation/AMessage.cpp:785:17: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/module/foundation/AMessage.cpp:821:25: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/av/media/utils/ServiceUtilities.cpp:547:38: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/base/core/jni/android_media_ImageReader.cpp:697:27: warning: 'detachBuffer' is deprecated: Please use the GraphicBuffer variant--slots are deprecated. [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/base/core/jni/android_media_RemoteDisplay.cpp:144:17: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/base/core/jni/android_view_SurfaceControl.cpp:1475:28: warning: 'setDisplaySurface' is deprecated: Use setDisplaySurface(const sp<IBinder>&, const sp<Surface>&) instead. [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/base/core/jni/com_android_internal_os_Zygote.cpp:1997:17: warning: 'UsePerAppMemcg' is deprecated: Unsupported in memcg v2 [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/shared/src/com/android/wm/shell/shared/bubbles/BubblePopupDrawable.kt:115:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/shared/src/com/android/wm/shell/shared/desktopmode/DesktopStateImpl.kt:101:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/shared/src/com/android/wm/shell/shared/desktopmode/DesktopStateImpl.kt:84:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/shared/src/com/android/wm/shell/shared/desktopmode/FakeDesktopState.kt:40:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/shared/src/com/android/wm/shell/shared/desktopmode/FakeDesktopState.kt:42:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/shared/src/com/android/wm/shell/shared/magnetictarget/MagnetizedObject.kt:151:71: warning: 'static field VIBRATOR_SERVICE: String' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/apptoweb/OpenByDefaultFirstRunPromptView.kt:93:18: warning: 'static fun fromHtml(p0: String!): Spanned!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/bubbles/BubbleHelperImpl.kt:71:21: warning: 'field isAppBubble: Boolean' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/bubbles/ManageEducationView.kt:93:22: warning: 'fun setBackgroundDrawable(p0: Drawable!): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/bubbles/ManageEducationView.kt:94:21: warning: 'fun setBackgroundDrawable(p0: Drawable!): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/common/ClientFullscreenRequestController.kt:100:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/compatui/letterbox/animations/LetterboxAnimationHandler.kt:143:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/compatui/letterbox/lifecycle/TaskInfoLetterboxLifecycleEventFactory.kt:92:35: warning: 'field isAppBubble: Boolean' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/CloseDesktopTaskTransitionHandler.kt:58:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopDisplayEventHandler.kt:450:48: warning: 'fun createDesk(displayId: Int, userId: Int = ..., enforceDeskLimit: Boolean = ..., activateDesk: Boolean = ..., enterReason: DesktopModeEventLogger.Companion.EnterReason = ..., onResult: (Int) -> Unit = ...): Unit' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopImeHandler.kt:271:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopImmersiveController.kt:362:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopMinimizationTransitionHandler.kt:56:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopMixedTransitionHandler.kt:189:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopModeDragAndDropTransitionHandler.kt:125:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopModeMoveToDisplayTransitionHandler.kt:44:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopModeShellCommandHandler.kt:150:26: warning: 'fun createDesk(displayId: Int, userId: Int = ..., enforceDeskLimit: Boolean = ..., activateDesk: Boolean = ..., enterReason: DesktopModeEventLogger.Companion.EnterReason = ..., onResult: (Int) -> Unit = ...): Unit' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:1500:26: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:1648:27: warning: 'val enableMultipleDesktops: Boolean' is deprecated. Pending flag clean-up.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:1704:27: warning: 'val enableMultipleDesktops: Boolean' is deprecated. Pending flag clean-up.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:1757:13: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:1792:27: warning: 'val enableMultipleDesktops: Boolean' is deprecated. Pending flag clean-up.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:2278:14: warning: 'fun isDesktopFirstLegacy(displayId: Int): Boolean' is deprecated. Use isDisplayDesktopFirst() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:2362:17: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:2515:31: warning: 'val enableMultipleDesktops: Boolean' is deprecated. Pending flag clean-up.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:2763:17: warning: 'fun isAnyDeskActive(displayId: Int, userId: Int = ...): Boolean' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:2793:22: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:3772:31: warning: 'val enableMultipleDesktops: Boolean' is deprecated. Pending flag clean-up.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4054:22: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4113:20: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4373:21: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4675:30: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4750:10: warning: 'fun isAnyDeskActive(displayId: Int, userId: Int = ...): Boolean' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4756:13: warning: 'fun isDesktopFirstLegacy(displayId: Int): Boolean' is deprecated. Use isDisplayDesktopFirst() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4767:31: warning: 'fun isAnyDeskActive(displayId: Int, userId: Int = ...): Boolean' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:4787:20: warning: 'fun isDesktopFirstLegacy(displayId: Int): Boolean' is deprecated. Use isDisplayDesktopFirst() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:5416:22: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:5744:31: warning: 'val enableMultipleDesktops: Boolean' is deprecated. Pending flag clean-up.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:5869:22: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:5901:31: warning: 'fun createDeskImmediate(displayId: Int, userId: Int): Int?' is deprecated. Use createDeskSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:668:27: warning: 'val enterDesktopByDefaultOnFreeformDisplay: Boolean' is deprecated. Use isDisplayDesktopFirst() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:6715:26: warning: 'fun getOrCreateDefaultDeskId(displayId: Int, userId: Int): Int?' is deprecated. Use getOrCreateDefaultDeskIdSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:6893:19: warning: 'fun createDesk(displayId: Int, userId: Int = ..., enforceDeskLimit: Boolean = ..., activateDesk: Boolean = ..., enterReason: DesktopModeEventLogger.Companion.EnterReason = ..., onResult: (Int) -> Unit = ...): Unit' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:6942:19: warning: 'fun showDesktopApps(displayId: Int, userId: Int = ..., remoteTransition: RemoteTransition? = ..., taskIdToReorderToFront: Int? = ..., transitionSource: DesktopModeTransitionSource): Unit' is deprecated. Use activateDesk() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:6985:22: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:6989:22: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:7031:22: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:7036:19: warning: 'fun removeDefaultDeskInDisplay(displayId: Int, userId: Int = ..., exitReason: DesktopModeEventLogger.Companion.ExitReason): Unit' is deprecated. Deprecated with multi-desks.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:7066:23: warning: 'fun canCreateDesks(userId: Int = ...): Boolean' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:814:22: warning: 'fun createDeskRootImmediate(displayId: Int, userId: Int): Int?' is deprecated. Use createDeskRootSuspending() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:838:9: warning: 'fun createDesk(displayId: Int, userId: Int = ..., enforceDeskLimit: Boolean = ..., activateDesk: Boolean = ..., enterReason: DesktopModeEventLogger.Companion.EnterReason = ..., onResult: (Int) -> Unit = ...): Unit' is deprecated.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DesktopTasksController.kt:857:31: warning: 'fun createDeskImmediate(displayId: Int, userId: Int): Int?' is deprecated. Use createDesk() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DisplayDisconnectTransitionHandler.kt:80:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DragToDesktopTransitionHandler.kt:157:37: warning: 'static field MODE_BACKGROUND_ACTIVITY_START_ALLOWED: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/DragToDesktopTransitionHandler.kt:948:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/FreeformFallbackTransitionHandler.kt:55:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/NormalAppLayerHandler.kt:46:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/ToggleResizeDesktopTaskTransitionHandler.kt:170:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/VisualIndicatorViewContainer.kt:52:8: warning: 'class WindowDecoration<T : View!, TaskFocusStateConsumer!> : Any, AutoCloseable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/WindowDragTransitionHandler.kt:33:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/compatui/SystemModalsTransitionHandler.kt:167:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepository.kt:114:40: warning: 'fun getVisibleTaskCount(displayId: Int): Int' is deprecated. Use isAnyDeskActive() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepository.kt:1151:52: warning: 'fun getVisibleTaskCount(displayId: Int): Int' is deprecated. Use isAnyDeskActive() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepository.kt:749:58: warning: 'fun getVisibleTaskCount(displayId: Int): Int' is deprecated. Use isAnyDeskActive() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepositoryInitializerImpl.kt:207:34: warning: 'suspend fun removeDesktop(userId: Int, desktopId: Int): Unit' is deprecated. Use addOrUpdateRepository() instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepositoryInitializerImpl.kt:269:47: warning: 'val displayId: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepositoryInitializerImpl.kt:275:47: warning: 'val displayId: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/DesktopRepositoryInitializerImpl.kt:323:48: warning: 'fun getPreservedDesktop(): (Mutable)Map<Int!, Desktop!>!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/persistence/DesktopPersistentRepository.kt:198:26: warning: 'fun setDisplayId(p0: Int): Desktop.Builder!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/data/persistence/DesktopPersistentRepository.kt:349:58: warning: 'fun setDisplayId(p0: Int): Desktop.Builder!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/desktoptaskshandlers/DesktopTasksTransitionHandler.kt:47:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/education/AppToWebEducationController.kt:197:68: warning: 'fun hasFeatureUsedTimestampMillis(): Boolean' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/education/AppToWebEducationController.kt:70:34: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/education/AppToWebEducationFilter.kt:132:33: warning: 'fun hasFeatureUsedTimestampMillis(): Boolean' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/education/LottieAnimationUtils.kt:50:23: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/education/data/AppToWebEducationDatastoreRepository.kt:85:22: warning: 'fun setFeatureUsedTimestampMillis(p0: Long): WindowingEducationProto.Builder!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/education/data/AppToWebEducationDatastoreRepository.kt:88:41: warning: 'fun clearFeatureUsedTimestampMillis(): WindowingEducationProto.Builder!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/desktopmode/multidesks/DeskSwitchTransitionHandler.kt:384:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/packageupdate/PackageUpdateTransitionHandler.kt:116:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/pinnedlayer/phone/PinnedLayerHandler.kt:64:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/pinnedlayer/phone/PinnedWindowRepositionAnimationHandler.kt:93:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/splitscreen/SplitStatusBarHider.kt:263:21: warning: 'fun addInsetsSource(p0: WindowContainerToken, p1: IBinder?, p2: Int, p3: Int, p4: Insets, p5: Array<(out) Rect!>?, p6: Int): WindowContainerTransaction' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/transition/NoOpTransitionHandler.kt:32:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/DefaultWindowDecoration.kt:591:17: warning: 'fun shouldShowCaption(taskInfo: ActivityManager.RunningTaskInfo, isTaskLocked: Boolean): Boolean' is deprecated. Use shouldShowCaption(taskInfo).
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/DesktopHandleManageWindowsMenu.kt:52:9: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/DesktopHeaderManageWindowsMenu.kt:61:9: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/HandleMenu.kt:1023:26: warning: 'class DesktopModeWindowDecoration : WindowDecoration<WindowDecorLinearLayout!>, HandleMenuController, ManageWindowsMenuController, LayoutMenuController' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/HandleMenu.kt:96:30: warning: 'class DesktopModeWindowDecoration : WindowDecoration<WindowDecorLinearLayout!>, HandleMenuController, ManageWindowsMenuController, LayoutMenuController' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/LayoutMenu.kt:343:38: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/MultiDisplayVeiledResizeTaskPositioner.kt:618:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/ResizeTaskPositioner.kt:311:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/ResizeVeil.kt:48:8: warning: 'class WindowDecoration<T : View!, TaskFocusStateConsumer!> : Any, AutoCloseable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/ResizeVeil.kt:76:34: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationInsets.kt:138:25: warning: 'fun addInsetsSource(p0: WindowContainerToken, p1: IBinder?, p2: Int, p3: Int, p4: Rect?, p5: Array<(out) Rect!>?, p6: Int): WindowContainerTransaction' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationInsets.kt:147:25: warning: 'fun addInsetsSource(p0: WindowContainerToken, p1: IBinder?, p2: Int, p3: Int, p4: Rect?, p5: Array<(out) Rect!>?, p6: Int): WindowContainerTransaction' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationInsets.kt:159:25: warning: 'fun addInsetsSource(p0: WindowContainerToken, p1: IBinder?, p2: Int, p3: Int, p4: Insets, p5: Array<(out) Rect!>?, p6: Int): WindowContainerTransaction' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationInsets.kt:168:25: warning: 'fun addInsetsSource(p0: WindowContainerToken, p1: IBinder?, p2: Int, p3: Int, p4: Insets, p5: Array<(out) Rect!>?, p6: Int): WindowContainerTransaction' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationWrapper.kt:50:37: warning: 'class DesktopModeWindowDecoration : WindowDecoration<WindowDecorLinearLayout!>, HandleMenuController, ManageWindowsMenuController, LayoutMenuController' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationWrapper.kt:57:46: warning: 'class DesktopModeWindowDecoration : WindowDecoration<WindowDecorLinearLayout!>, HandleMenuController, ManageWindowsMenuController, LayoutMenuController' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowDecorationWrapper.kt:727:60: warning: 'class DesktopModeWindowDecoration : WindowDecoration<WindowDecorLinearLayout!>, HandleMenuController, ManageWindowsMenuController, LayoutMenuController' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/WindowingPillView.kt:96:34: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/additionalviewcontainer/AdditionalViewContainer.kt:21:8: warning: 'class WindowDecoration<T : View!, TaskFocusStateConsumer!> : Any, AutoCloseable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/common/ThemeUtils.kt:114:20: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/common/WindowDecorTaskResourceLoaderImpl.kt:205:39: warning: 'fun createIconBitmap(icon: Drawable?, scale: Float, bitmapGenerationMode: Int = ..., isFullBleed: Boolean = ...): Bitmap' is deprecated. Use createBadgedIconBitmap instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/common/WindowDecorTaskResourceLoaderImpl.kt:218:39: warning: 'fun createIconBitmap(icon: Drawable?, scale: Float, bitmapGenerationMode: Int = ..., isFullBleed: Boolean = ...): Bitmap' is deprecated. Use createBadgedIconBitmap instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/common/viewhost/WindowDecorViewHost.kt:23:8: warning: 'class WindowDecoration<T : View!, TaskFocusStateConsumer!> : Any, AutoCloseable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/tiling/DesktopTilingWindowDecoration.kt:496:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/viewholder/AppHandleViewHolder.kt:105:34: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/viewholder/AppPinnedViewHolder.kt:62:34: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/libs/WindowManager/Shell/src/com/android/wm/shell/windowdecor/viewholder/FullscreenHeaderViewHolder.kt:92:34: warning: 'constructor(context: Context): DecorThemeUtil' is deprecated. Use DecorThemeUtil.Factory instead.
[1 occurrence(s)] frameworks/base/native/android/storage_manager.cpp:109:59: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[3 occurrence(s)] frameworks/base/packages/SettingsLib/BannerMessagePreference/src/com/android/settingslib/widget/BannerMessagePreferenceGroup.kt:655:37: warning: 'fun <T : Parcelable!> readParcelable(p0: ClassLoader?): T?' is deprecated. Deprecated in Java.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:107:13: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:109:13: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:120:32: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:133:48: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:133:73: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:37:66: warning: 'constructor(screenKey: String, args: Bundle?): PreferenceScreenCoordinate' is deprecated. This constructor will be removed once the catalyst framework stops passing the arguments as a bundle. Use the other constructor instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:85:14: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:92:14: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceCoordinate.kt:99:14: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceHierarchy.kt:103:43: warning: 'fun createPreferenceScreenHierarchy(screenKey: String, args: Bundle?): PreferenceHierarchyNode' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createPreferenceScreenHierarchyWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceHierarchy.kt:211:9: warning: 'fun addPreferenceScreen(screenKey: String, args: Bundle?): PreferenceHierarchyNode' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use addPreferenceScreenWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceHierarchy.kt:236:13: warning: 'fun addPreferenceScreen(screenKey: String, args: Bundle?): PreferenceHierarchyNode' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use addPreferenceScreenWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceHierarchy.kt:241:9: warning: 'fun createPreferenceScreenHierarchy(screenKey: String, args: Bundle?): PreferenceHierarchyNode' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createPreferenceScreenHierarchyWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceHierarchy.kt:248:58: warning: 'fun create(context: Context, screenKey: String?, args: Bundle?): PreferenceScreenMetadata?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceHierarchy.kt:88:13: warning: 'fun addPreferenceScreen(screenKey: String, args: Bundle?): PreferenceHierarchyNode' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use addPreferenceScreenWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceScreenMetadata.kt:156:13: warning: 'val arguments: Bundle?' is deprecated. This property will be removed once the catalyst framework stops passing the arguments as a bundle. Use the keyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceScreenMetadata.kt:157:51: warning: 'val arguments: Bundle?' is deprecated. This property will be removed once the catalyst framework stops passing the arguments as a bundle. Use the keyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceScreenRegistry.kt:99:13: warning: 'fun create(context: Context, screenKey: String?, args: Bundle?): PreferenceScreenMetadata?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/PreferenceScreenRegistry.kt:99:74: warning: 'val args: Bundle?' is deprecated. Use mapParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Metadata/src/com/android/settingslib/metadata/Utils.kt:137:49: warning: 'val arguments: Bundle?' is deprecated. This property will be removed once the catalyst framework stops passing the arguments as a bundle. Use the keyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Preference/src/com/android/settingslib/preference/PreferenceBinding.kt:99:36: warning: 'val arguments: Bundle?' is deprecated. This property will be removed once the catalyst framework stops passing the arguments as a bundle. Use the keyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Preference/src/com/android/settingslib/preference/PreferenceFragment.kt:196:38: warning: 'fun create(context: Context, screenKey: String?, args: Bundle?): PreferenceScreenMetadata?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Preference/src/com/android/settingslib/preference/PreferenceFragment.kt:199:17: warning: 'fun getPreferenceScreenBindingArgs(context: Context): Bundle?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use getPreferenceScreenBindingKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Preference/src/com/android/settingslib/preference/PreferenceScreenBindingHelper.kt:362:42: warning: 'fun create(context: Context, screenKey: String?, args: Bundle?): PreferenceScreenMetadata?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Preference/src/com/android/settingslib/preference/PreferenceScreenFactory.kt:139:42: warning: 'fun create(context: Context, screenKey: String?, args: Bundle?): PreferenceScreenMetadata?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createWithKeyParameters instead.
[4 occurrence(s)] frameworks/base/packages/SettingsLib/Preference/src/com/android/settingslib/preference/PreferenceScreenFactory.kt:98:49: warning: 'fun create(context: Context, screenKey: String?, args: Bundle?): PreferenceScreenMetadata?' is deprecated. This method will be removed once the catalyst framework stops passing the arguments as a bundle. Use createWithKeyParameters instead.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/bluetooth/BluetoothLeBroadcastMetadataExt.kt:265:40: warning: 'static fun getDefaultAdapter(): BluetoothAdapter!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/bluetooth/devicesettings/DeviceSettingsConfig.kt:73:25: warning: 'fun <T : Parcelable!> readParcelable(p0: ClassLoader?): T?' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/core/instrumentation/SettingsJankMonitor.kt:65:36: warning: 'static field CUJ_SETTINGS_TOGGLE: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/core/instrumentation/SettingsJankMonitor.kt:73:56: warning: 'static field CUJ_SETTINGS_TOGGLE: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/graph/ThemedBatteryDrawable.kt:302:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/satellite/SatelliteDialogUtils.kt:130:35: warning: 'fun requestIsEnabled(p0: Executor, p1: OutcomeReceiver<Boolean!, SatelliteManager.SatelliteException!>): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/volume/MediaSessions.kt:517:42: warning: 'fun get(p0: String!): Any?' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:167:46: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:220:46: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:236:42: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:259:41: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:260:41: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:275:48: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:276:41: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:291:48: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:292:41: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:342:26: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:355:26: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SettingsLib/src/com/android/settingslib/wifi/WifiUtils.kt:370:73: warning: 'class AccessPoint : Any, Comparable<AccessPoint!>' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ActivityTransitionAnimator.kt:439:57: warning: 'fun hideKeyguardWithAnimation(runner: IRemoteAnimationRunner?): Unit' is deprecated. New usages should call the overload above.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ActivityTransitionAnimator.kt:443:26: warning: 'fun createEphemeralRunner(controller: ActivityTransitionAnimator.Controller): ActivityTransitionAnimator.Runner' is deprecated. Use createOriginTransition() instead.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ActivityTransitionAnimator.kt:475:17: warning: 'fun registerEphemeralReturnAnimation(launchController: ActivityTransitionAnimator.Controller, transitionRegister: ActivityTransitionAnimator.TransitionRegister?): Unit' is deprecated. The new API comes with its own helper methods above.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ActivityTransitionAnimator.kt:504:30: warning: 'fun hideKeyguardWithAnimation(runner: IRemoteAnimationRunner?): Unit' is deprecated. New usages should call the overload above.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ActivityTransitionAnimator.kt:567:9: warning: 'fun startIntentWithAnimation(controller: ActivityTransitionAnimator.Controller?, animate: Boolean = ..., packageName: String? = ..., showOverLockscreen: Boolean = ..., intentStarter: (RemoteAnimationAdapter?) -> Int): Unit' is deprecated. New usages should call the overload above.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ActivityTransitionAnimator.kt:816:13: warning: 'fun createEphemeralRunner(controller: ActivityTransitionAnimator.Controller): ActivityTransitionAnimator.Runner' is deprecated. Use createOriginTransition() instead.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/GhostedViewTransitionAnimatorController.kt:519:22: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/GhostedViewTransitionAnimatorController.kt:524:35: warning: 'val opacity: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/animation/src/com/android/systemui/animation/ViewDialogTransitionAnimatorController.kt:129:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/clocks/common/src/com/android/systemui/customization/clocks/view/DefaultClockFaceLayout.kt:137:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/clocks/common/src/com/android/systemui/customization/clocks/view/DefaultClockFaceLayout.kt:146:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/clocks/common/src/com/android/systemui/customization/clocks/view/DefaultClockFaceLayout.kt:160:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/clocks/common/src/com/android/systemui/customization/clocks/view/DefaultClockFaceLayout.kt:53:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/clocks/controller/FlexClockFaceController.kt:187:22: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/clocks/controller/FlexClockFaceController.kt:191:40: warning: 'fun onTargetRegionChanged(targetRegion: VRect): Unit' is deprecated. No longer necessary, pending removal.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/clocks/controller/FlexClockFaceController.kt:83:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/customization/data/content/FakeCustomizationProviderClient.kt:154:21: warning: 'constructor(): BitmapDrawable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/customization/data/content/FakeCustomizationProviderClient.kt:208:22: warning: 'constructor(): BitmapDrawable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/customization/data/content/FakeCustomizationProviderClient.kt:209:22: warning: 'constructor(): BitmapDrawable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/customization/src/com/android/systemui/shared/customization/data/content/FakeCustomizationProviderClient.kt:210:22: warning: 'constructor(): BitmapDrawable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin/src/com/android/systemui/plugins/keyguard/ui/clocks/ClockFaceEvents.kt:17:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin/src/com/android/systemui/plugins/keyguard/ui/clocks/ClockFaceEvents.kt:72:46: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin/src/com/android/systemui/plugins/keyguard/ui/clocks/ClockFaceEvents.kt:73:39: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin/src/com/android/systemui/plugins/keyguard/ui/clocks/ClockFaceEvents.kt:80:17: warning: 'constructor(p0: Int, p1: Boolean): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin/src/com/android/systemui/plugins/keyguard/ui/clocks/ClockFaceEvents.kt:85:32: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:16:8: warning: 'class Fragment : Any, ComponentCallbacks2, View.OnCreateContextMenuListener' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:21:33: warning: 'class Fragment : Any, ComponentCallbacks2, View.OnCreateContextMenuListener' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:21:33: warning: 'constructor(): Fragment' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:29:15: warning: 'class Fragment : Any, ComponentCallbacks2, View.OnCreateContextMenuListener' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:29:25: warning: 'fun onDestroy(): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:33:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:34:22: warning: 'fun onGetLayoutInflater(p0: Bundle!): LayoutInflater!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:37:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:38:15: warning: 'fun onSaveInstanceState(p0: Bundle!): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginFragment.kt:41:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginListener.kt:109:9: warning: 'fun onPluginDisconnected(plugin: T): Unit' is deprecated. Migrate to {@link #onPluginDetached} or {@link #onPluginUnloaded}.
[1 occurrence(s)] frameworks/base/packages/SystemUI/plugin_core/src/com/android/systemui/plugins/PluginListener.kt:98:9: warning: 'fun onPluginConnected(plugin: T, pluginContext: Context): Unit' is deprecated. Migrate to {@link #onPluginLoaded} or {@link #onPluginAttached}.
[1 occurrence(s)] frameworks/base/packages/SystemUI/pods/brightness/src/main/data/repository/ScreenBrightnessDisplayManagerRepository.kt:29:8: warning: 'annotation class DisplayId : Any, Annotation' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/pods/brightness/src/main/data/repository/ScreenBrightnessDisplayManagerRepository.kt:56:6: warning: 'annotation class DisplayId : Any, Annotation' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/pods/dump/src/api/DumpManager.kt:67:9: warning: 'fun registerDumpable(name: String, module: Dumpable, priority: DumpPriority): Unit' is deprecated. Use registerCriticalDumpable or registerNormalDumpable instead.
[1 occurrence(s)] frameworks/base/packages/SystemUI/pods/dump/src/main/DumpManagerImpl.kt:40:9: warning: 'fun registerDumpable(name: String, module: Dumpable, priority: DumpPriority): Unit' is deprecated. Use registerCriticalDumpable or registerNormalDumpable instead.
[1 occurrence(s)] frameworks/base/packages/SystemUI/pods/dump/src/main/DumpManagerImpl.kt:48:9: warning: 'fun registerDumpable(name: String, module: Dumpable, priority: DumpPriority): Unit' is deprecated. Use registerCriticalDumpable or registerNormalDumpable instead.
[1 occurrence(s)] frameworks/base/packages/SystemUI/pods/dump/src/main/DumpManagerImpl.kt:65:9: warning: 'fun registerDumpable(name: String, module: Dumpable): Unit' is deprecated. Use registerCriticalDumpable or registerNormalDumpable instead.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/biometrics/src/com/android/systemui/biometrics/Utils.kt:73:40: warning: 'static fun obtain(): AccessibilityEvent!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/animation/UnfoldMoveFromCenterAnimator.kt:63:73: warning: 'val defaultDisplay: Display!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/animation/UnfoldMoveFromCenterAnimator.kt:64:23: warning: 'val defaultDisplay: Display!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/animation/UnfoldMoveFromCenterAnimator.kt:64:38: warning: 'fun getSize(p0: Point!): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/focus/FocusBorderDrawable.kt:166:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/plugins/PluginInstance.kt:292:71: warning: 'fun newInstance(): CapturedType(*)!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/plugins/PluginManagerImpl.kt:119:21: warning: 'static field RECEIVER_EXPORTED_UNAUDITED: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/plugins/VersionChecker.kt:45:46: warning: 'val version: Int' is deprecated. Prefer declaring versions using annotations.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/regionsampling/RegionSampler.kt:258:40: warning: 'fun getSize(p0: Point!): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/shadow/DoubleShadowIconDrawable.kt:118:18: warning: this declaration overrides a deprecated member but is not marked as deprecated itself. Add the '@Deprecated' annotation or suppress the diagnostic.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/system/ActivityManagerKt.kt:29:60: warning: 'fun getRunningTasks(p0: Int): (Mutable)List<ActivityManager.RunningTaskInfo!>!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/shared/system/smartspace/SmartspaceState.kt:34:38: warning: 'fun <T : Parcelable!> readParcelable(p0: ClassLoader?): T?' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/unfold/system/ActivityManagerActivityTypeProvider.kt:59:20: warning: 'fun getRunningTasks(p0: Int): (Mutable)List<ActivityManager.RunningTaskInfo!>!' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/unfold/util/JankMonitorTransitionProgressListener.kt:31:66: warning: 'static field CUJ_UNFOLD_ANIM: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/shared/src/com/android/systemui/unfold/util/JankMonitorTransitionProgressListener.kt:35:36: warning: 'static field CUJ_UNFOLD_ANIM: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/unfold/src/com/android/systemui/unfold/progress/PhysicsBasedUnfoldTransitionProgressProvider.kt:307:69: warning: 'val id: Long' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/unfold/src/com/android/systemui/unfold/progress/PhysicsBasedUnfoldTransitionProgressProvider.kt:308:69: warning: 'val id: Long' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/unfold/src/com/android/systemui/unfold/updates/DeviceFoldStateProvider.kt:335:69: warning: 'val id: Long' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/packages/SystemUI/unfold/src/com/android/systemui/unfold/updates/DeviceFoldStateProvider.kt:336:69: warning: 'val id: Long' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/ProtoLogTool.kt:276:25: warning: 'constructor(p0: String!): ClassOrInterfaceType' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/ProtoLogTool.kt:341:43: warning: 'constructor(p0: Int): IntegerLiteralExpr' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:191:27: warning: 'constructor(p0: Int): IntegerLiteralExpr' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:45:8: warning: 'class PrettyPrinter : Any, ConfigurablePrinter' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:46:8: warning: 'class PrettyPrinterConfiguration : Any, PrinterConfiguration' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:52:32: warning: 'class PrettyPrinter : Any, ConfigurablePrinter' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:56:22: warning: 'constructor(): PrettyPrinterConfiguration' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:58:16: warning: 'var indentSize: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:59:16: warning: 'var tabWidth: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/base/tools/protologtool/src/com/android/protolog/tool/SourceTransformer.kt:60:25: warning: 'constructor(p0: PrettyPrinterConfiguration!): PrettyPrinter' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/ClockDrawableWrapper.kt:273:21: warning: 'fun getDrawableForDensity(p0: Int, p1: Int): Drawable?' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/cache/BaseIconCache.kt:403:25: warning: 'constructor(p0: Bitmap!): BitmapDrawable' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/mono/ThemedIconDelegate.kt:91:43: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/mono/ThemedIconDelegate.kt:92:43: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/mono/ThemedIconDelegate.kt:94:25: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/mono/ThemedIconDelegate.kt:95:44: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/iconloaderlib/src/com/android/launcher3/icons/mono/ThemedIconDelegate.kt:96:44: warning: 'fun getColor(p0: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] frameworks/libs/systemui/mechanics/src/com/android/mechanics/spec/builder/MotionBuilderContext.kt:97:53: warning: 'val LocalMotionScheme: CompositionLocal<MotionScheme>' is deprecated. Use [LocalMaterialTheme.current.motionScheme] instead.
[2 occurrence(s)] frameworks/native/libs/graphicsenv/IGpuService.cpp:252:36: warning: 'readCString' is deprecated: use AIDL, use readString* [-Wdeprecated-declarations]
[2 occurrence(s)] frameworks/native/libs/graphicsenv/IGpuService.cpp:87:14: warning: 'writeCString' is deprecated: use AIDL, writeString* instead [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/native/libs/gui/Surface.cpp:2116:12: warning: 'getWideColorSupport' is deprecated [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/native/libs/gui/Surface.cpp:2121:12: warning: 'getHdrSupport' is deprecated [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/native/libs/sensor/Sensor.cpp:379:55: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/native/libs/sensor/SensorManager.cpp:126:55: warning: 'getService' is deprecated: this polls for 5s, prefer waitForService or checkService [-Wdeprecated-declarations]
[4 occurrence(s)] frameworks/native/libs/ui/Gralloc4.cpp:1019:25: warning: 'AServiceManager_getService' is deprecated: this polls 5s, use AServiceManager_waitForService or AServiceManager_checkService [-Wdeprecated-declarations]
[1 occurrence(s)] frameworks/native/opengl/libs/EGL/egl_platform_entries.cpp:556:19: warning: 'native_window_get_wide_color_support' is deprecated [-Wdeprecated-declarations]
[1 occurrence(s)] libcore/ojluni/src/main/java/java/io/File.java:2173: warning: [removal] putObject(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/io/ObjectStreamClass.java:2253: warning: [removal] getObject(Object,long) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/io/ObjectStreamClass.java:2294: warning: [removal] putObject(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/lang/invoke/CallSite.java:284: warning: [removal] getObjectVolatile(Object,long) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/lang/invoke/CallSite.java:290: warning: [removal] putObjectVolatile(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/math/BigDecimal.java:4298: warning: [removal] putObjectVolatile(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/math/BigDecimal.java:4304: warning: [removal] putObjectVolatile(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/math/BigInteger.java:4932: warning: [removal] putObjectVolatile(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/java/net/Inet6Address.java:685: warning: [removal] putObject(Object,long,Object) in Unsafe has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/jdk/internal/misc/VM.java:55: warning: [removal] allowThreadSuspension(boolean) in ThreadGroup has been deprecated and marked for removal
[1 occurrence(s)] libcore/ojluni/src/main/java/sun/misc/VM.java:53: warning: [removal] allowThreadSuspension(boolean) in ThreadGroup has been deprecated and marked for removal
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorOptionImpl.kt:113:35: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorOptionImpl.kt:120:35: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorOptionImpl.kt:25:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProvider.kt:153:26: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProvider.kt:180:26: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProvider.kt:33:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:146:31: warning: 'constructor(p0: Int, p1: Boolean): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:147:32: warning: 'constructor(p0: Int, p1: Boolean): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:158:32: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:159:31: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:181:22: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:218:48: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:235:47: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:252:56: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:269:55: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:282:50: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:296:51: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:29:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:85:32: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/model/color/ColorProviderUtil.kt:86:31: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/CustomizationInjector.kt:20:8: warning: 'interface Injector : Any' is deprecated. Use Hilt instead, see b/459863716.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/CustomizationInjector.kt:23:35: warning: 'interface Injector : Any' is deprecated. Use Hilt instead, see b/459863716.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/ThemePickerInjector.kt:29:8: warning: 'class WallpaperPicker2Injector : Injector' is deprecated. Use Hilt instead, see b/459863716.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/ThemePickerInjector.kt:31:8: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/ThemePickerInjector.kt:69:30: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/ThemePickerInjector.kt:72:5: warning: 'class WallpaperPicker2Injector : Injector' is deprecated. Use Hilt instead, see b/459863716.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/module/ThemePickerInjector.kt:89:5: warning: 'interface CustomizationInjector : Injector' is deprecated. Use Hilt instead, see b/459863716.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/clock/data/repository/ClockRegistryProvider.kt:79:27: warning: 'constructor(): PluginEnabler.AlwaysEnabled' is deprecated. Prefer to use an implementation which persists plugin status.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/clock/ui/view/ClockConstraintLayoutHostView.kt:58:24: warning: 'val views: List<View>' is deprecated. Unsupported with flexiglass. Move to composables.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/clock/ui/view/ThemePickerClockViewFactory.kt:149:46: warning: 'fun onTargetRegionChanged(targetRegion: VRect): Unit' is deprecated. No longer necessary, pending removal.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/clock/ui/view/ThemePickerClockViewFactory.kt:155:46: warning: 'fun onTargetRegionChanged(targetRegion: VRect): Unit' is deprecated. No longer necessary, pending removal.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/clock/ui/view/ThemePickerClockViewFactory.kt:53:81: warning: 'val defaultDisplay: Display!' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/repository/ColorPickerRepositoryImpl.kt:300:21: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/repository/ColorPickerRepositoryImpl.kt:306:21: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/repository/ColorPickerRepositoryImpl.kt:43:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:115:13: warning: 'constructor(p0: WallpaperColors!, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:116:13: warning: 'constructor(p0: WallpaperColors!, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:136:13: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:137:13: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:143:27: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:144:26: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:25:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:51:27: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/data/util/MaterialColorsGenerator.kt:52:26: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/ui/compose/ColorFloatingSheet.kt:124:21: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/ui/compose/ColorFloatingSheet.kt:80:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/ui/compose/ColorVariantPicker.kt:145:29: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/color/ui/compose/ColorVariantPicker.kt:53:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/icon/data/repository/ThemePickerIconStyleRepository.kt:156:17: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/customization/picker/icon/data/repository/ThemePickerIconStyleRepository.kt:34:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/customization/ui/binder/ThemePickerCustomizationOptionBinder.kt:814:55: warning: 'fun applyPreviewConstraints(clockPreviewConfig: ClockPreviewConfig, constraints: ConstraintSet): ConstraintSet' is deprecated. Unsupported with flexiglass. Move to composables.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/customization/ui/binder/ThemePickerCustomizationOptionBinder.kt:815:55: warning: 'fun applyPreviewConstraints(clockPreviewConfig: ClockPreviewConfig, constraints: ConstraintSet): ConstraintSet' is deprecated. Unsupported with flexiglass. Move to composables.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:188:41: warning: 'val MESSAGE_ID_UPDATE_SHAPE: Int' is deprecated. Use [MESSAGE_ID_UPDATE_COMMAND] instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:189:41: warning: 'fun bundleOf(vararg pairs: Pair<String, Any?>): Bundle' is deprecated. This method does not provide type safety at compile time. Use the platform `Bundle` class directly instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:198:41: warning: 'val MESSAGE_ID_UPDATE_GRID: Int' is deprecated. Use [MESSAGE_ID_UPDATE_COMMAND] instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:199:41: warning: 'fun bundleOf(vararg pairs: Pair<String, Any?>): Bundle' is deprecated. This method does not provide type safety at compile time. Use the platform `Bundle` class directly instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:265:49: warning: 'val MESSAGE_ID_UPDATE_COLOR: Int' is deprecated. Use [MESSAGE_ID_UPDATE_COMMAND] instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:309:49: warning: 'val MESSAGE_ID_UPDATE_COLOR: Int' is deprecated. Use [MESSAGE_ID_UPDATE_COMMAND] instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:321:45: warning: 'val MESSAGE_ID_UPDATE_ICON_THEMED: Int' is deprecated. Use [MESSAGE_ID_UPDATE_COMMAND] instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/binder/ThemePickerWorkspaceCallbackBinder.kt:337:49: warning: 'val MESSAGE_ID_UPDATE_ICON_THEMED: Int' is deprecated. Use [MESSAGE_ID_UPDATE_COMMAND] instead.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/compose/ColorPreviewScreens.kt:47:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/ThemePicker/src/com/android/wallpaper/picker/common/preview/ui/compose/ColorPreviewScreens.kt:80:21: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/customization/model/color/WallpaperColorResources.kt:35:24: warning: 'field allShades: (Mutable)List<Int!>!' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DailyLoggingAlarmReceiver.kt:40:36: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:119:21: warning: 'constructor(attributions: (Mutable)List<String!>!, actionUrl: String!, collectionId: String!, wallpaperManagerFlag: Int, imageWallpaperUri: Uri?, wallpaperId: String?): CurrentWallpaperInfo' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:147:29: warning: 'constructor(attributions: (Mutable)List<String!>!, actionUrl: String!, collectionId: String!, wallpaperManagerFlag: Int, imageWallpaperUri: Uri?, wallpaperId: String?): CurrentWallpaperInfo' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:21:8: warning: 'class CurrentWallpaperInfo : WallpaperInfo' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:35:38: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:37:5: warning: 'interface CurrentWallpaperInfoFactory : Any' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:61:32: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/DefaultCurrentWallpaperInfoFactory.kt:62:35: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/Injector.kt:55:59: warning: 'interface CurrentWallpaperInfoFactory : Any' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/Injector.kt:91:50: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/LargeScreenMultiPanesChecker.kt:41:28: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/WallpaperPicker2Injector.kt:111:68: warning: 'interface CurrentWallpaperInfoFactory : Any' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/WallpaperPicker2Injector.kt:113:16: warning: 'constructor(mWallpaperRefresher: WallpaperRefresher, mLiveWallpaperInfoFactory: LiveWallpaperInfoFactory): DefaultCurrentWallpaperInfoFactory' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/WallpaperPicker2Injector.kt:225:59: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/WallpaperPicker2Injector.kt:65:42: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/WallpaperPicker2Injector.kt:67:5: warning: 'interface Injector : Any' is deprecated. Use Hilt instead, see b/459863716.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/module/WallpaperPicker2Injector.kt:71:42: warning: 'interface CurrentWallpaperInfoFactory : Any' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/client/LiveWallpapersClientImpl.kt:27:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/client/LiveWallpapersClientImpl.kt:50:13: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/CategoriesFragment.kt:357:9: warning: 'fun startActivityForResult(p0: @NonNull() Intent, p1: Int): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/MyPhotosStarterImpl.kt:24:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/MyPhotosStarterImpl.kt:46:24: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/PhotoPickerFragment.kt:134:21: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/PhotoPickerFragment.kt:154:25: warning: 'val hostToken: IBinder?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/adapter/LoadingAnimationAdapter.kt:25:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/adapter/LoadingAnimationAdapter.kt:33:8: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/adapter/LoadingAnimationAdapter.kt:72:25: warning: 'constructor(p0: Int, p1: Boolean): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/adapter/LoadingAnimationAdapter.kt:73:29: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/category/ui/view/adapter/LoadingAnimationAdapter.kt:73:43: warning: 'static fun getColorAttr(context: Context!, attr: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/common/preview/ui/binder/PreviewBinder.kt:658:17: warning: 'fun bundleOf(vararg pairs: Pair<String, Any?>): Bundle' is deprecated. This method does not provide type safety at compile time. Use the platform `Bundle` class directly instead.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/common/preview/ui/binder/WorkspacePreviewBinder.kt:162:17: warning: 'fun bundleOf(vararg pairs: Pair<String, Any?>): Bundle' is deprecated. This method does not provide type safety at compile time. Use the platform `Bundle` class directly instead.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/common/ui/view/ItemSpacing.kt:35:73: warning: 'static field LAYOUT_DIRECTION_RTL: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/animation/view/LoadingAnimation.kt:26:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/animation/view/LoadingAnimation.kt:275:34: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/animation/view/LoadingAnimation2.kt:152:34: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/animation/view/LoadingAnimation2.kt:26:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/data/content/WallpaperClientImpl.kt:65:8: warning: 'object CurrentWallpaperInfoUtils : Any' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/data/repository/WallpaperRepository.kt:71:63: warning: 'static field ACTION_WALLPAPER_CHANGED: String' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/data/repository/WallpaperRepository2.kt:48:63: warning: 'static field ACTION_WALLPAPER_CHANGED: String' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/ui/CustomizationPickerFragment.kt:288:34: warning: 'fun addAction(p0: Int): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/ui/viewmodel/ColorUpdateViewModel.kt:187:39: warning: 'constructor(p0: Int, p1: Boolean, p2: Int): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/customization/ui/viewmodel/ColorUpdateViewModel.kt:23:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/di/modules/SharedAppModule.kt:163:47: warning: 'class DefaultWallpaperRefresher : Any, WallpaperRefresher' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/di/modules/SharedAppModule.kt:163:75: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/di/modules/SharedAppModule.kt:34:8: warning: 'class DefaultWallpaperRefresher : Any, WallpaperRefresher' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/di/modules/SharedAppModule.kt:40:8: warning: 'interface WallpaperRefresher : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/CreativeCategoryHolder.kt:25:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/CreativeCategoryHolder.kt:41:29: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/CreativeCategoryHolder.kt:79:13: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/CreativeCategoryIndividualHolder2.kt:27:8: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/CreativeCategoryIndividualHolder2.kt:98:21: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/CreativeCategoryIndividualHolder2.kt:98:35: warning: 'static fun getColorAttr(context: Context!, attr: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:148:33: warning: 'class ProgressDialog : AlertDialog' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:167:24: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:20:8: warning: 'class ProgressDialog : AlertDialog' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:499:30: warning: 'val systemWindowInsetBottom: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:501:26: warning: 'fun consumeSystemWindowInsets(): WindowInsets' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:63:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:653:27: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:707:30: warning: 'constructor(p0: Context!, p1: Int): ProgressDialog' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:786:42: warning: 'fun setTargetFragment(p0: @Nullable() Fragment?, p1: Int): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:823:37: warning: 'fun setTargetFragment(p0: @Nullable() Fragment?, p1: Int): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/individual/IndividualPickerFragment2.kt:831:21: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/data/repository/ImageEffectsRepositoryImpl.kt:250:17: warning: 'fun <T : Parcelable!> getParcelable(p0: String?): T?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/WallpaperPreviewActivity.kt:106:14: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/WallpaperPreviewActivity.kt:108:16: warning: 'var navigationBarColor: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/WallpaperPreviewActivity.kt:109:16: warning: 'var statusBarColor: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/WallpaperPreviewActivity.kt:38:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/FullWallpaperPreviewBinder.kt:124:54: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/FullWallpaperPreviewBinder.kt:125:54: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/FullWallpaperPreviewBinder.kt:142:54: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/FullWallpaperPreviewBinder.kt:143:54: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/PreviewEffectsLoadingBinder.kt:25:8: warning: 'class ColorScheme : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/PreviewEffectsLoadingBinder.kt:33:8: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/PreviewEffectsLoadingBinder.kt:86:27: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/PreviewEffectsLoadingBinder.kt:86:41: warning: 'static fun getColorAttr(context: Context!, attr: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/PreviewEffectsLoadingBinder.kt:90:38: warning: 'constructor(p0: Int, p1: Boolean): ColorScheme' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallPreviewBinder.kt:168:46: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallPreviewBinder.kt:169:46: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallPreviewBinder.kt:179:46: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallPreviewBinder.kt:180:46: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallPreviewBinder.kt:218:62: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallPreviewBinder.kt:219:62: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/SmallWallpaperPreviewBinder.kt:99:25: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/WorkspacePreviewBinder.kt:150:25: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/WorkspacePreviewBinder.kt:232:17: warning: 'fun bundleOf(vararg pairs: Pair<String, Any?>): Bundle' is deprecated. This method does not provide type safety at compile time. Use the platform `Bundle` class directly instead.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/binder/WorkspacePreviewBinder.kt:65:25: warning: 'fun setZOrderMediaOverlay(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/fragment/FullPreviewFragment.kt:94:26: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/fragment/FullPreviewFragment.kt:97:26: warning: 'fun setZOrderOnTop(p0: Boolean): Unit' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/fragment/SmallPreviewFragment.kt:211:43: warning: 'fun setPreviewReady(screen: Screen, isReady: Boolean): Unit' is deprecated. Use setPreviewReady2 instead to specify device display type.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/fragment/SmallPreviewFragment.kt:215:43: warning: 'fun setPreviewReady(screen: Screen, isReady: Boolean): Unit' is deprecated. Use setPreviewReady2 instead to specify device display type.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/viewmodel/PreviewActionsViewModel.kt:527:36: warning: 'val connectionInfo: WifiInfo!' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/viewmodel/PreviewActionsViewModel.kt:528:32: warning: 'fun getNetworkInfo(p0: Int): NetworkInfo?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/viewmodel/PreviewActionsViewModel.kt:528:67: warning: 'static field TYPE_WIFI: Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/preview/ui/viewmodel/PreviewActionsViewModel.kt:530:39: warning: 'val isConnectedOrConnecting: Boolean' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/wallpapers/ui/view/compose/WallpapersScreenContent.kt:108:8: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/wallpapers/ui/view/compose/WallpapersScreenContent.kt:600:17: warning: 'class ResourceUtils : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/picker/wallpapers/ui/view/compose/WallpapersScreenContent.kt:600:31: warning: 'static fun getColorAttr(context: Context!, attr: Int): Int' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/CurrentWallpaperInfoUtils.kt:21:8: warning: 'interface CurrentWallpaperInfoFactory : Any' is deprecated. Migrating to CurrentWallpaperModelUtils. See b/448461608.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/CurrentWallpaperInfoUtils.kt:22:8: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/CurrentWallpaperInfoUtils.kt:41:24: warning: 'class InjectorProvider : Any' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/OnFullResImageViewStateChangedListener.kt:33:28: warning: 'constructor(): Handler' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/SurfaceViewUtils.kt:40:51: warning: 'fun getHostToken(): IBinder?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/SurfaceViewUtils.kt:51:23: warning: 'fun <T : Parcelable!> getParcelable(p0: String?): T?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/SurfaceViewUtils.kt:56:23: warning: 'fun <T : Parcelable!> getParcelable(p0: String?): T?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/SurfaceViewUtils.kt:67:61: warning: 'val hostToken: IBinder?' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/converter/WallpaperModelFactory.kt:25:8: warning: 'class CurrentWallpaperInfo : WallpaperInfo' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/converter/WallpaperModelFactory.kt:55:25: warning: 'class CurrentWallpaperInfo : WallpaperInfo' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/wallpaperconnection/LiveWallpaperEngineCreator.kt:128:22: warning: 'fun bundleOf(vararg pairs: Pair<String, Any?>): Bundle' is deprecated. This method does not provide type safety at compile time. Use the platform `Bundle` class directly instead.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/util/wallpaperconnection/WallpaperConnectionUtils.kt:89:67: warning: 'static field ACTION_WALLPAPER_CHANGED: String' is deprecated. Deprecated in Java.
[1 occurrence(s)] packages/apps/WallpaperPicker2/src/com/android/wallpaper/widget/floatingsheetcontent/WallpaperEffectsView2.kt:167:17: warning: 'constructor(): Handler' is deprecated. Deprecated in Java.
[2 occurrence(s)] packages/modules/Connectivity/staticlibs/framework/com/android/net/module/util/ConnectivitySettingsUtils.java:167: warning: [InlineMeSuggester] This deprecated API looks inlineable. If you'd like the body of the API to be automatically inlined to its callers, please annotate it with @InlineMe. NOTE: the suggested fix makes the method final if it was not already.
[2 occurrence(s)] packages/modules/Connectivity/staticlibs/framework/com/android/net/module/util/ConnectivitySettingsUtils.java:182: warning: [InlineMeSuggester] This deprecated API looks inlineable. If you'd like the body of the API to be automatically inlined to its callers, please annotate it with @InlineMe. NOTE: the suggested fix makes the method final if it was not already.
[2 occurrence(s)] packages/modules/Connectivity/staticlibs/framework/com/android/net/module/util/DnsSdTxtRecord.java:109: warning: [EmptyBlockTag] A block tag (@param, @return, @throws, @deprecated) has an empty description. Block tags without descriptions don't add much value for future readers of the code; consider removing the tag entirely or adding a description.
[1 occurrence(s)] system/core/libprocessgroup/processgroup.cpp:664:42: warning: 'UsePerAppMemcg' is deprecated: Unsupported in memcg v2 [-Wdeprecated-declarations]
[1 occurrence(s)] system/core/libprocessgroup/processgroup.cpp:747:24: warning: 'UsePerAppMemcg' is deprecated: Unsupported in memcg v2 [-Wdeprecated-declarations]
[1 occurrence(s)] system/core/libprocessgroup/processgroup.cpp:753:38: warning: 'UsePerAppMemcg' is deprecated: Unsupported in memcg v2 [-Wdeprecated-declarations]
[1 occurrence(s)] system/core/libutils/include/utils/StrongPointer.h:211:24: warning: 'BufferItemConsumer' is deprecated: Prefer ctors that create their own surface and consumer. [-Wdeprecated-declarations]
[1 occurrence(s)] system/core/libutils/include/utils/StrongPointer.h:211:24: warning: 'CpuConsumer' is deprecated: Prefer ctors that create their own surface and consumer. [-Wdeprecated-declarations]
[2 occurrence(s)] system/core/libutils/include/utils/StrongPointer.h:211:24: warning: 'GLConsumer' is deprecated: Prefer ctors that create their own surface and consumer. [-Wdeprecated-declarations]
[3 occurrence(s)] system/tools/sysprop/Common.cpp:259:41: warning: 'System' is deprecated [-Wdeprecated-declarations]
```
</details>

## Full-build warning audit

A full `droid` build emits about 11,400 warnings. They were grouped by the
project that owns the source, because that decides who can fix them.

| Origin | Count | Ours? |
| --- | --- | --- |
| `frameworks/base` (mostly SystemUI Kotlin) | ~5,500 | no |
| `packages/apps`, `packages/providers` | ~1,560 | no |
| metalava stub resolution (`ErrorWhenNew`) | ~1,130 | no |
| `libplatformprotos` generated protobuf code | 296 | no |
| `frameworks/av`, `frameworks/native`, `system/core` | ~184 | no |
| `hardware/interfaces` AIDL | 29 | no |
| `device/sony/ps4`, `hardware/ps4`, `vendor/ps4` | **0** | — |
| Files this project edits (graphics, hwui) | **0** | — |

No warning in a full build comes from PS4 platform code or from a file this
project has modified. One build-configuration defect was found and fixed: see
the `RELEASE_17` section below.

### Why the rest are not fixed here

* **Kotlin annotation targets (~2,190).** "this annotation is currently applied
  to the value parameter only". Silencing them means
  `-Xannotation-default-target=param-property` platform-wide, which changes
  where annotations land rather than correcting a defect. Not a warning fix.
* **SystemUI deprecations (~1,500).** Upstream is mid-migration to the scene
  container; the deprecated symbols are the ones still wired up. Fixing them
  means rewriting upstream UI code.
* **metalava `ErrorWhenNew` (~1,130).** Stub-generation classpath gaps in
  `packages/services/Car` and `external/apache-http`. These do become errors in
  a later metalava, but the fix belongs to those modules' dependencies.
* **Generated code (296).** `-Wredundant-name` and friends come from the
  protobuf and AIDL generators, not from checked-in source.

Patching these would mean editing hundreds of upstream files, against the
source-first rule in `CLAUDE.md`, and would conflict on the next pin bump
without changing behaviour. The PS4 surface is already warning-free, so the
useful guard is keeping it that way, not driving the upstream total to zero.

### The `RELEASE_17` annotation processor

`tools/platform-compat`'s `UnsupportedAppUsageProcessor` declared
`@SupportedSourceVersion(SourceVersion.RELEASE_17)` while the platform compiles
with `-source 21`, so javac warned once per compiled shard:

```
warning: Supported source version 'RELEASE_17' from annotation processor
'android.processor.compat.unsupportedappusage.UnsupportedAppUsageProcessor'
less than -source '21'
```

It affected `framework-minus-apex` (every javac shard), `SettingsProviderLib`,
`android.multiuser.flags-aconfig-java-host` and `framework-bluetooth.impl`:
255 warnings in the product 14 framework build, 65 in a full build.
`ChangeIdProcessor`, beside it in the same directory, already declared
`RELEASE_21`, so the value was simply stale. Raising it to `RELEASE_21` matches
its sibling and clears every occurrence.

### The `RELEASE_17` fix, confirmed in a rebuild

Raising `UnsupportedAppUsageProcessor` to `RELEASE_21` cleared the warning.
The product 17 build recompiled 61 `framework-minus-apex` javac shards -- the
modules that produced every occurrence -- and emitted none:

```
$ grep -c 'Supported source version' product17-images.log
0
```

The only `RELEASE_17` string left in that log is the run's own header line, so
a count of the bare token reports 1 and a count of the warning text reports 0.
Counting the token is the wrong check.

That build also emitted 101 warnings in total, against 7,391 for the
comparable product 14 build, and its `error:`-matching lines are the three
pre-existing VINTF probes:

```
getDeviceHalManifest: -2 VINTF parse error: Cannot resolve path /vendor/manifest.xml
```

`libvintf` tries a legacy path, then finds the manifest at
`/vendor/etc/vintf/manifest.xml`; `check-vintf-all` passes. These lines appear
in every build, including those that produced working images.

Product 17 did not build partition images. Its log ends at `check-vintf-all`
(step 438 of 456) and contains no `Target super fs image`, `Target vbmeta
image` or `build_super_image` step, all of which appear in the product 15, 16
and 18 logs. The packaging step therefore reused product 16's artifacts, and
the updater wrote zero bytes to `super` because the bytes already matched. Zero
bytes written meant nothing new was built, not that an unchanged payload was
rewritten. The warning count above is still sound -- it comes from the 61
recompiled javac shards -- and product 18's full image build confirmed it
again with none. The build chain now refuses to flash unless the image steps
ran in the log and each image file is newer than the start of the build.

## Eng defaults that disable dexpreopt and select the debug ART runtime

`build/make/target/product/runtime_libart.mk` sets
`OVERRIDE_DISABLE_DEXOPT_ALL ?= true` for the `eng` variant, which disables all
build-time dexpreopt and on-device dexopt. On this CPU that left the whole
framework interpreted and the framework Watchdog killed `system_server`. The
product now sets `OVERRIDE_DISABLE_DEXOPT_ALL := false`. The same file selects
`com.android.art.debug` for `eng` unless `PRODUCT_ART_TARGET_INCLUDE_DEBUG_BUILD`
is `false`, but that variable cannot be set from the product makefile: the
node importer clears product variables before each include. The image still
installs the debug apex. The build chain prints this as a note and does not
block on it.

## Build checks added to the flash chain

The chain refuses to flash when any of these fail: the image steps did not
run in the log; the images predate the build; the health or power HAL binary
or its VINTF fragment is missing; `libps4_scanout.so` lacks the converter
symbol; the image has no boot image or fewer than 50 odex/vdex files;
`service.adb.tcp.port` is absent from `build.prop`; or the loader command
line still carries `mem=5G`.

