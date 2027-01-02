# Ruby Desktop compatibility on PS4

## Task Manager, Desktop Hotkeys & Ruby AI Suite in `ps4.r5.4.x`

Physically validated on PS4 Slim (`ps4.r5.4.2.20261229`, Kernel `#44`):

- **Task Manager (`com.android.desktop.serviceability` + `vendor.google.desktop.serviceability`):**
  Ruby's Task Manager binds to `com.android.desktop.serviceability.ServiceabilityService`
  (`system_ext/priv-app`), which was added to `device/sony/ps4/ruby/apps/apps.txt` and
  re-signed with the platform key in `tools/stage_ruby_apps.py` alongside `seapp_contexts`
  (`levelFrom=user`) and `serviceability.te` (`proc_asound`). Launches cleanly via
  `Ctrl+Shift+Esc` or `Meta+Shift+Esc` with live CPU, memory, swap, and process telemetry.
- **Process list (r5.5, `device/sony/ps4/procfs-reader`):** up to `ps4.r5.4.3` the list under
  "Processes" stays empty. Task Manager also needs two Googlebook services that were missing:
  `IProcfsReader` (CPU time) and `IDesktopServiceabilityService` (memory). Our
  `ps4-procfs-reader` provides both. With only the first one, Task Manager closes with an
  error. Memory is the private memory of each process, not Android's PSS, so the numbers
  differ a little from `dumpsys meminfo`.
- **Desktop/PC keyboard shortcuts (`ps4-desktop-keyboard-shortcuts.patch`):**
  Wired 12 desktop shortcuts (`Alt+F4`, `Ctrl/Meta+Shift+Esc`, `Meta+Left/Right/Up/Down`,
  `Meta+Ctrl+T`, and direct `Meta+E/C/P/F` for Gmail, Calendar, Contacts, and Files without
  the duplicate AOSP `ResolverActivity` picker).
- **Ruby desktop flags:** Enabled Desktop Switcher, taskbar customization/desktop clicks,
  overview drag-and-drop, Cue Bar, Quick Insert, and Note-taking flags in
  `device/sony/ps4/desktop/release/openbook/cp2a/`.
- **Known `ps4.r5.5` item:** In Desktop Mode, `DefaultWindowDecoration.shouldShowCaption()`
  keeps window control buttons visible over fullscreen apps while the desktop status bar is
  active; auto-hide for fullscreen window controls is queued for `ps4.r5.5`.

## Product 38 desktop, login, drag-and-drop, and ARM64 updates

[Product 38](../reproduce/product38/README.md) resolves the four remaining Ruby
17068098 desktop integration failures observed on the PS4 Slim:

1. **Ruby Login authorization (`ruby-login-known-signer.patch`) — physically validated**:
   Added `knownSigner` authorization for `INTERACT_ACROSS_USERS_FULL` matching Ruby
   `Login.apk`, eliminating `LoginLauncherActivity` crash-loops on clean boots.
2. **Clean-boot Setup Wizard (`FLAG_MAIN` admin user) — built**:
   `com.android.internal.overlay.desktop.common` set `config_isMainUserPermanentAdmin=false`,
   causing HSUM to create User 10 without `FLAG_MAIN` (`getMainUser() == null`) and
   crashing `SetupWizardActivity` (`IllegalArgumentException: UserHandle cannot be null`).
   [Ps4DesktopFrameworkOverlay](../device/sony/ps4/desktop/overlays/framework/res/values/config.xml)
   sets `<bool name="config_isMainUserPermanentAdmin">true</bool>`.
3. **App drawer drag-and-drop and full `IDesktopMode` Binder table (`ruby-desktop-drag-and-idesktopmode.patch`) — built**:
   - Dragging icons from the app drawer to the desktop crashed `NexusLauncherRelease` on
     `ACTION_DRAG_STARTED` with `NoSuchMethodError: DragEvent.getInputSource()I`. Added
     `@hide public int getInputSource()` returning `InputDevice.SOURCE_MOUSE` to `DragEvent.java`.
   - Full DEX audit of Ruby 17068098's `IDesktopMode` revealed that Ruby inserts
     `onSplitSelectionActive` (13, oneway), `moveToDesk` (16, oneway), and
     `setTaskbarIconPositionLocator` (20, sync), shifting `setTaskListener` (14->13),
     `moveToDesktop` (15->14), and `startLaunchIntentTransition` (19->17). The earlier
     Product 37 stub checked `flags == 0`, which was always false on the server side because
     Binder sets `TF_ACCEPT_FDS (0x10)` on synchronous calls. Product 38 checks
     `(flags and IBinder.FLAG_ONEWAY) != 0` and handles codes `13..20` cleanly.
4. **Digitalis ARM64 native bridge — physically validated**:
   With `device/sony/ps4/native-bridge/`, `sepolicy/ps4_native_bridge.te`, and the three
   ABI/Binder patches (`art-libnativebridge-cpu-abi.patch`,
   `frameworks-base-native-services-host-abi.patch`, `native-bridge-libbinder-ndk-arm64.patch`),
   Play Store `arm64-v8a` Minecraft Bedrock installed and ran smoothly on the PS4 Slim.

## Taskbar in ps4.r5.2

Two reports from the Fat on ps4.r5.1, compared with the Ruby launcher's DEX:

- Closed apps stayed in the taskbar and could not be opened or closed. The
  launcher's list held four windows that no longer existed. Cause and fix:
  [`ruby-taskbar-recent-tasks.patch`](../patches/android17/ruby-taskbar-recent-tasks.patch).
  Physically validated on the Fat CUH-1115A on `ps4.r5.2.20261228`: the operator
  confirmed the taskbar works.
- The desktop switcher was missing. It is enabled, and the launcher shows it
  only when there are two or more desktops. After `wm shell desktopmode
  createDesk 0` the launcher reported it as shown.

Still open: Ruby's `moveToDesk` (16), `onSplitSelectionActive` (13) and
`setTaskbarIconPositionLocator` (20) on `IDesktopMode` are accepted and ignored,
and `IBubbles` 18 to 20 do not exist in Android 17.

## App drawer on Product 36

On the Slim, Quickstep logged a launch tap for Settings, resolved the
correct component and dismissed the drawer. ActivityManager recorded
Binder code 19 returning -74. The same Settings activity launched over
ADB in a desktop window. No permission override was needed.

Ruby 17068098 sends a PendingIntent, Bundle and display ID to
`IDesktopMode.startLaunchIntentTransition` using code 19. The generated
cp2a stub ends with that method at 17. The installed SystemUI matched
the original staged APK. The [Product 37 candidate](../reproduce/product37/README.md)
routes this one call through the existing stub. The sections below describe
earlier builds and their distinct failures.

## Product 31 Accept loop

On the Slim, the setup activity TidepoolHighlightWrapper failed with
GoogleCertificatesRslt after the Google services page. The GMS process
could see its read-only GoogleCertificates.apk but Android setup could
not see the same path in its mount namespace. The product restores the
GMS-only app-data-isolation-whitelisted-app entry from Ruby 17068098
product/etc/sysconfig/google.xml. This makes the package's directory
visible across app namespaces, subject to file permissions and SELinux.
Strict GMS signature checks remain enabled.

Play Store already held FOREGROUND_SERVICE_SYSTEM_EXEMPTED but lacked the
second qualifying condition. Restore Ruby's allow-in-power-save-except-idle
entry for com.android.vending. Android 17 AppRestrictionController loads
this set from SystemConfig at startup. Adding the package to DeviceIdle
at runtime did not prevent the next failure. Retest both on a fresh image.

## Product 29: confirmed launcher crash

Product 29 reached `sys.boot_completed=1` at 143.65 seconds on the PS4 Slim.
The HOME role selected the locked `NexusLauncherRelease` package. Starting it
showed a black home surface, and logcat recorded repeated crashes in its recent
task preloader. The crash was not an AOSP launcher fallback.

The launcher’s private `GroupedTaskInfo` reader consumes a trailing
`TaskIdToExtraInfo` parcelable and dereferences its `info` map. Android 17
Shell’s `GroupedTaskInfo` writer ends after the minimized-task ID array. This
schema mismatch leaves the Ruby metadata null; the observed exceptions include
a null `TaskIdToExtraInfo.info` in `GroupedTaskInfo.getExtraInfoById`. The
launcher APK matches the pinned 17068098 input, so the proposed fix is in the
framework producer, preserving the signed Ruby desktop.

[`ruby-grouped-taskinfo-extras.patch`](../patches/android17/ruby-grouped-taskinfo-extras.patch)
adds the expected per-task payload to the Shell parcel writer and a focused
round-trip regression test. The patch is applied to the local Android 17 checkout.
The shared Shell library and WMShellUnitTests APK compiled. Inspection of the
compiled writer shows a typed metadata object immediately after the minimized
task IDs. Run the test on Android and verify Ruby Home, the app drawer,
keyboard and mouse navigation, recent tasks and idle/wake on the Slim.

The operator then requested `adb reboot` and confirmed the console returned to
Orbis. The
earlier successful boot remains evidence that Product 29 can start Android; it
does not establish a usable desktop.

Product 28 diagnostic reached Ruby welcome. The earlier missing dimension
and null WifiManager crashes did not recur in the observed run. Android
validated Ethernet before the setup check-in failure. The image lacks
Google services. Account setup and the offline desktop are separate tests.

Ruby calls SearchUiManager during launcher startup. Android 17 starts that
service only when `config_defaultSearchUiService` resolves to a nonempty
component. The diagnostic image had no provider. Direct Home launch crashed
six times. The Ruby-only product overlay selects Ps4LocalSearch for local
apps in the current user. Its exported service requires MANAGE_SEARCH_UI.
The launcher remains the registered recents component. No signed APK changed.

The three-button taskbar also crashed twice while binding its controllers.
The next image defaults to gestures after a live switch stopped recurrence
during observation. Check mouse navigation and taskbar access on a clean boot.
The AC-only health service addresses a separate low-power gate. An ADB level
override allowed Personal to advance and was then reset. Boot 28 diagnostic
and the old BOOT28 desktop experiment are distinct.

## Offline development Home

On Product 28 diagnostic, user 10 resolved HOME to SetupWizard (priority 5),
then Login (4), NexusLauncherRelease (0) and Settings fallback (-1000).
Android 17 ResolveIntentHelper compares priority before saved preferences.
The recents component and secondary Home resources do not select primary Home.

With the SSD on the console and an authenticated ADB target, use
`python3 tools/ruby_home.py "$PS4_SERIAL" --offline` to check prerequisites.
For the authorized offline ENG owner, add `--apply` after image verification.
This starts Ruby explicitly and checks it for 15 seconds before changing
provisioning settings. Offline mode also enables stay-awake on AC for ENG
testing. Restore ordinary idle sleep with `adb -s "$PS4_SERIAL" shell svc power stayon false`.
It assigns the HOME role and disables only competing
onboarding HOME activities that still win for this user. It checks both the
role and implicit Home launch and observes the launcher for another 15 seconds.
The tool attempts rollback on a failed check. It does not create a Google
account, accept terms or remove the signed packages. The selection persists
in userdata and must be reapplied after clean installation. Omit `--offline`
for an already provisioned user who needs no onboarding changes.

## Setup and resources

The headless system reserves a user slot. A limit of one left no room for
an owner. The desktop welcome layout also requires the donor expressive
theme for its Material buttons. The signed launcher expects a float at
private framework ID `0x01050151`, which resolves here to a 2 dp corner
size. The [launcher overlay](../device/sony/ps4/ruby/launcher-overlay/res/values/dimens.xml)
links that scale and four taskbar dimensions against local framework names.
The taskbar also fails on framework resource `0x010501d5`; Android 17 r1
defines this as a round-watch-only dimension, while the Ruby APK reads it as
a 2 dp desktop dimension. A core framework overlay now supplies the expected
value. The packed framework APK resolves the resource to 2 dp. Check the
launcher on the next hardware boot.

| Locked input | Path relative to the packed `/system` |
| --- | --- |
| Setup Wizard | `product/priv-app/SetupWizardPrebuilt_cl3b/SetupWizardPrebuilt_cl3b.apk` |
| Desktop setup | `system_ext/priv-app/SetupWizardDesktopPrebuilt_cl3b/SetupWizardDesktopPrebuilt_cl3b.apk` |
| Login | `system_ext/priv-app/Login/Login.apk` |
| Launcher | `system_ext/priv-app/NexusLauncherRelease/NexusLauncherRelease.apk` |
| Serviceability client | `framework/vendor.google.libraries.desktop.serviceability.jar` |

The [APK lock](../device/sony/ps4/ruby/17068098.sha256) and
[client library lock](../device/sony/ps4/ruby/17068098-libraries.sha256)
hold the expected digests. Keep signed inputs outside Git. The JAR supplies
a client. Registration of the service, Binder compatibility, permission
grants and user provisioning require separate runtime checks.

## Build 17068098 / CL3B.260622.301.R2

The canonical input verifier matched the recovery archive, 11 partitions and GBVENDOR on 2026-12-15. Read-only `dump.erofs --cat` checks of the system, system_ext, product and vendor build properties found API 37 and this release on all four. Use the [locked input checks](../BUILDING.md#googlebook-ruby-source-verification) before staging. Do not mix candidate016 inputs with this release.

This is a source and static binary review. No donor executable was run. Preserve the original bytes, signatures and partition placement. Use upstream Android interfaces where available. Use BOOT28 at `cf5b843aa2cf809fde5f481b46f80a1c175fde3d` as a read-only reference. Its device README identifies the optional `vendor/gb01/ruby/ruby.mk` hook as unimplemented.

## Setup, login and launcher

The [APK hashes and paths](../device/sony/ps4/ruby/17068098.sha256) identify the four inputs. Android SDK apksigner verified v3 for each. AAPT2 manifest inspection distinguished their roles.

| Module | Package and entry point | Signer certificate SHA-256 |
| --- | --- | --- |
| SetupWizardPrebuilt_cl3b | `com.google.android.setupwizard/.SetupWizardActivity`, direct-boot HOME and setup wizard, priority 5 | `f0fd6c5b410f25cb25c3b53346c8972fae30f8ee7411df910480ad6b2d60db83` |
| Login | `com.google.android.desktop.identity.login/.LoginLauncherActivity`, direct-boot HOME, priority 4 | `87b95a0a12e30d41e9105a1cf97d8602f3ee2d4bc45842cf2c76bb59888a67e1` |
| SetupWizardDesktopPrebuilt_cl3b | `com.google.android.desktop.setupwizard`, onboarding task service and welcome activity | `cdee10848f5cb1ca7dab4b9a5b0711731e9d77af332716913b847502ba5b1432` |
| NexusLauncherRelease | `com.google.android.apps.nexuslauncher`, HOME, RecentsActivity and TouchInteractionService | `a86bdb059f28f265162d64ce6c8d9772901d227e741581d1f04a5ed132a574d0` |

HOME resolution depends on provisioning, user and enabled components. Verify each state separately. Desktop setup declares the optional `vendor.google.libraries.desktop.serviceability` library and queries `vendor.google.desktop.serviceability`. Review the setup flow's serviceability and VPD permission requirements. Do not copy the entire donor privileged permission list or fabricate the launcher's declared PIXEL_EXPERIENCE feature. Audit the same-partition grants, system-user install lists, Google services, Chrome, Trichrome, keyboard and account dependencies before runtime acceptance.

The Ruby system partition also contains a distinct DEX-only shared library,
`vendor.google.libraries.desktop.serviceability.jar` (SHA-256
`5e4d4c6336e18a3228b4ac4960ea5ecddcc556865d530db7a7094903f62695ba`).
The product now selects that locked file and the matching system library
registration when the Ruby profile is staged. The desktop setup import skips
dexpreopt because the copied DEX-only library has no Soong uses-library
provider; its class loader context must be established at runtime. This does
not install or implement the serviceability service, prove API compatibility,
or establish successful startup. Verify installed bytes and runtime binding.

The product overlay `FrameworkDesktopOverlay.apk` (SHA-256 `39730bb029dc65fdd4e89ba70ce7d79a8478964520d4b80eb4714fdf12258801`) selects the Nexus package for secondary HOME and `com.android.quickstep.RecentsActivity`. The PS4 source overlay sets only these two known Android resources. In `frameworks/base` at `94b4c163b7dfe5ce3607f7bb8456f9573f7de57d`, `packages/SystemUI/src/com/android/systemui/LauncherProxyService.java` derives the Quickstep binding package from `config_recentsComponentName`. The launcher exports the service for `android.intent.action.QUICKSTEP_SERVICE` guarded by `android.permission.STATUS_BAR_SERVICE`.

The APK's DEX proxy transacts one-way with an int display ID on `ISystemUiProxy` codes 62 (overview shown) and 63 (hidden). These match offsets 61/62 in `packages/SystemUI/shared/src/com/android/systemui/shared/recents/ISystemUiProxy.aidl` plus FIRST_CALL_TRANSACTION. The reverse direction uses `ILauncherProxy.onInitialize(Bundle)` at offset 12. This checks selected methods only. Verify actual Binder connection and transitions independently.

## Integration and validation boundary

The [product configuration](../device/sony/ps4/ps4_android.mk) selects the four modules together after a successful SHA-256 check. With the profile selected, the main Setup Wizard supersedes Provision and NexusLauncherRelease supersedes Launcher3QuickStep. The other two APKs do not replace either role. The Soong app imports use `preprocessed: true` to preserve original bytes. See `build/soong` revision `6722dd8833db7482df1a2543ca3fcf67ddf0f7b1` for the source contract in `java/app_import.go`.

Host checks used the pinned SDK tools, `build/soong/scripts/check_prebuilt_presigned_apk.py` with privileged, preprocessed and uncompressed dex checks, AAPT2 compile and dump of the two PS4 resource values, Blueprint bpfmt and a Make selection fixture. A rejected incomplete or modified set must not trigger any attempt to re-sign, alter permissions or disable a security check. The source tree has local Soong edits outside app_import.go. The packed files matched. Resource precedence, user policy and runtime behavior require further checks.

## Privileged permissions

For the four pinned APKs, intersect the AAPT2 manifest requests with the Android 17 platform permissions whose protection flags include `privileged`. Check each entry against the same package and partition in the donor allowlists. This identified 69 requests. `SystemConfig.readPrivappPermissions` separates product from system_ext. `AppIdPermissionPolicy.checkPrivilegedPermissionAllowlistIfNeeded` treats a missing decision differently from an explicit denial on boot.

| Partition and role | Allowed | Explicitly denied |
| --- | ---: | ---: |
| product setup | 13 | 18 |
| system_ext desktop setup | 9 | 4 |
| system_ext login | 3 | 0 |
| system_ext launcher | 12 | 10 |

The initial profile allows user provisioning, settings, launcher transitions and related UI operations. It withholds unverified capabilities including factory reset, Wi-Fi credential access, reboot, shutdown and telephony controls. These are deliberate compatibility limits pending real call-path evidence. Revisit denials against observed service failures without disabling enforcement. Source lists inspected were product `privapp-permissions-google-p.xml` and system_ext `privapp-permissions-google-se.xml` and `com.google.android.desktop.identity.login.xml`. No complete donor policy file is imported. This comparison excludes vendor-defined permissions and does not establish runtime grants.

## Desktop services and board assumptions

- Vendor VINTF declares `vendor.google.desktop.IEcExecutor/default` version 2. The x86-64 executor (SHA-256 `21ae522951ed19a811a7ea6f7feb53bf5a46ed7b78231f46519f84031aecbea0`) depends on `libec_executor.dylib.so`, `libec_executor_aidl_V2.dylib.so`, Rust Binder and Binder NDK. The V2 library (SHA-256 `2e87b889ee63cfe554dd89b5568cdc971b515b5c1509c25c29bbdf8601e5bc06`) exports 21 request builders plus version and hash. The executor contains the BOOT28 hash string `2dfc14cf19e97a887f17030ea7a15ed2944e9b48`. Runtime negotiation is unverified.
- BOOT28 `docs/BOOT28/SERVICE-INTEGRATION.md` reports suspend diagnostics waits for EC availability and tolerates an error reply. The V2 Rust `ThermalInfo::write_to_parcel` at ELF address `0x3fa90` writes size, int, then string. The calls at `0x3fae0` and `0x3faf2` resolve through relocations `0x44a68` and `0x45058` to the i32 and String serializers, consistent with BOOT28. In contrast, DEX inspection of `system/framework/desktop-services.jar` (SHA-256 `a2ff0d22265ae85962c4bf03263d7e0388bb03ff4fdfb890c970dac7283a9df0`) shows `vendor.google.desktop.serviceability.ThermalInfo.writeToParcel` writes a size, **sensorType string, then temperaturesMilliCelsius int**. They are different types. Translate fields explicitly across interfaces. Do not reuse one parcel serializer or invent sensor, fan or firmware readings.
- The keyboard proxy VINTF and init files declare `vendor.google.desktop.keyboard_proxy_service.IKeyboardProxyService/default` as a disabled, oneshot class-hal helper with system user and input/system groups. Its ELF (SHA-256 `77a43c6394313d73d36941df78b9a002f214e094ed49bfa04bee14865916f42a`) imports NDK lazy registration and death notification. Preserve on-demand semantics. No keyboard capture or device test was performed.

## Native bridge

Ruby system properties select `libhoudini.so`, ARM64 mapped to x86_64 and Berberis as a second bridge. System and vendor list x86_64 and arm64-v8a. The init rules select different runners and guest libraries for each bridge. They do not establish automatic failover. The two x86-64 libraries export `NativeBridgeItf` version 8.

| Library | SHA-256 | Additional DT_NEEDED beyond libc, libc++, libm, libdl and libdl_android |
| --- | --- | --- |
| libhoudini.so | `a252c506ea7435d99839f8ae741908f8c19e2d67a445919146128eabe7fee9cb` | libstdc++ |
| libndk_translation.so | `6d8168f039b2834535784d2212bb1655611253008ad2bff2eacb83f5b7bd429d` | liblog |

ART `b753cf97923c3695338d21466fa14c57b480a59a`, `libnativebridge/native_bridge.cc`, resolves the interface and checks compatibility. `AndroidRuntime.cpp` passes the bridge setting to zygote separately from the ABI list. BOOT28's Berberis override and older standalone runner test do not validate this release. Preserve native x86-64 until the matching runner, ARM64 guest libc and Vulkan libraries, host proxies, init/binfmt rules, linker namespaces, Jaguar instruction support, JNI and graphics interop are verified. Do not advertise an additional ABI from a property alone.

The [ARM64 Binder probe](../tools/arm64_binder/README.md) passed a real
two-process Binder v8 exchange under QEMU using this kernel, the matching
Ruby 17068098 runner and a dynamically linked ARM64 client. Products 35
and 36 still advertise x86_64 only. App-level JNI, the native Binder proxy,
graphics and stability on Jaguar remain open.

## Signed Google services candidate

The desktop baseline uses four Ruby APKs and a client JAR. A separate
integration adds the original Ruby 17068098 GMS System APEX, its nine
companion APKs, Services Framework, Play Store, Config Updater, Partner
Setup, Chrome, Trichrome and the Gmail web preload. Chrome and Trichrome
have matching version code 787118169. AOSP WebView remains the provider.
The Gmail preload opens a web experience. It does not establish Android
account sync, certification or a successful sign-in.

Stage this bundle after syncing the device files into a separate AOSP
checkout. Use a new destination. If the source sync copied the template
directory, prepare the bundle in a separate directory and sync its complete
contents over the template before lunch.

```sh
python3 -B tools/stage_ruby_services.py "$RUBY_TREE" "$NVME_OUT/host/linux-x86/bin" "$STAGE/services"
```

The staging tool checks the source hashes and extracts the inner APK for
Soong certificate metadata. Install the generated directory as
`vendor/sony/ps4/ruby-services` in AOSP. The generated Android.bp selects
the original APEX for installation. Its internal policy supplies GmsCore
permissions. Separate XML files scope the additional grants to their
respective partitions and preserve the strict GMS signature requirement.
Keep private payloads outside Git.

On a clean boot check APEX activation, foreground-user package availability,
setup check-in, account selection, Play Store launch and Gmail launch. Leave
credential entry to the operator. Save service errors separately from network
validation and avoid collecting account identifiers or authentication tokens.

## Product 34 desktop audit and Product 35 corrections

The Slim's Product 33 Quickstep dump recorded an unlocked user with setup
complete, a taskbar-capable device profile, hasNavigationBar=false and a null
taskbar context. Android 17 DisplayPolicy reads config_showNavigationBar for
the default display. NavigationBarController queries WindowManager and
LauncherProxyService publishes SYSUI_STATE_NAVIGATION_BAR_DISABLED if that
display cannot create navigation. PerDisplayTaskbarResource rejects this state
and TaskbarManagerImpl exits before creating the taskbar.

Product 34 staging confirmed port 0 freeform, desktop support, desktop by
default on freeform displays, multi-window, desktop characteristics, 160 dpi,
large-screen settings and the window extensions. Its framework still reported
config_showNavigationBar=false and config_showHomeBehindDesktop=false.
The signed launcher defaulted to desktop_form_factor=false. The PS4 launcher
overlay supplied dimensions only.

For Product 35 the framework overlay enables both missing resources.
SystemUI uses the desktop status bar, supports tap to expand the shade and
hides the shade on the All Apps key. The PS4 launcher overlay mirrors the four
booleans from Ruby 17068098 NexusLauncherOverlayDesktop. Android CLI verified
the APK identities. AAPT2 compiled all three resource changes and host idmap2
resolved all four candidate launcher booleans against the signed target.

Keep the external HDMI classification. Ruby's internal panel, lid, backlight,
factory launcher and audio routing defaults require independent justification.
The factory LauncherConfigOverlay-Ruby targets com.google.android.factory.launcher.
It does not configure NexusLauncher. The desktop serviceability client still
does not supply a working service.

Product 35 passed the [packed desktop check](../reproduce/product35/verify_desktop.py).
All seven framework and SystemUI booleans and all four launcher mappings
resolved as expected. On the Slim, Quickstep started but captured focus in
setup and Chrome. The display was desktop-eligible, with a keyboard and no
touchpad. Temporarily forcing desktop-first changed the Shell policy to
freeform. The signed launcher continued to report desktop-first as false.

## Product 36 focus and desktop policy

The signed launcher reads the private boolean at 0x01110209 for desktop
support. On cp2a that slot previously selected horizontal letterbox
reachability. All ten identified private boolean references pointed to
different resources. The [framework patch](../patches/android17/ruby-36-desktop.patch)
maps these names and reserves the displaced entries. The linked framework
resource table changed only twenty private boolean slots. The signed APK
is unchanged. Recheck the mapping whenever the donor or platform changes.

The patch lets an eligible PC enter desktop mode by default on a freeform
display without a touchpad. It maps the combined Ruby focus-skipping bits
on the passive navigation bar to the cp2a nonfocusable flag. Quickstep
clears the pair to request popup focus. Check both cases with a physical
keyboard. Verify a clickable app drawer, resizing, Recents, returning Home
and typing after wake with Quickstep left enabled.
