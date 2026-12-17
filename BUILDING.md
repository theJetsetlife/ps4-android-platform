# PS4 Android build and validation

## NVMe resume

For the December 17 migration, inspect the existing job first. The commands
below are read-only and apply on the original host.

```bash
work="$HOME/Documents/Codex/2026-12-15/updated-and-pushed-to-the-canonical/work"
nv="$HOME/Documents/Codex/ps4-native-06a5fc8/out"
old=/mnt/boot28/ps4-native-06a5fc8/out
systemctl --user show ps4-product9-nvme.service -p ActiveState -p SubState -p Result -p ExecMainStatus
journalctl --user -u ps4-product9-nvme.service -n 12 --no-pager
ps -C rsync,soong_ui,soong_build,ckati,siso,ninja -o pid,ppid,stat,etime,time,comm
findmnt -T "$nv" -o SOURCE,TARGET
tail -n 15 -F "$work/product9-nvme.log"
```

The transfer runs separately from the user service. The service can be
active while it waits for rsync. The percentage during copying measures
transfer progress only. The local `$work/resume-nvme.sh` is specific to
this attempt, including its process IDs. Do not launch another copy.

1. The job checks the mirror with an rsync dry run, compares selected Siso
   state, Ninja log and five Mesa libraries, verifies the kernel digest and
   product makefile, and checks space. The 24 GiB minimum is a guard in
   this job. It cannot guarantee the remaining build will fit.
2. Bubblewrap mounts `$nv` over `$old` privately. The build sees the
   original absolute `OUT_DIR` to preserve generated paths. Outside the
   namespace, `$old` is the preserved HDD tree. Do not write to it.
   Check the logged mount source after the resume message. While Soong
   runs, confirm the mapping using its actual PID from the process list.

   ```bash
   # Set pid to the ps4_android droid Soong PID first.
   stat -Lc '%d:%i %n' "$nv" "/proc/${pid:?}/root$old" "$old"
   ```

   The first two device and inode pairs should match and the third should
   differ. A displayed HDD path alone cannot establish the output device.
3. The service runs `lunch ps4_android-cp2a-eng` and
   `build/soong/soong_ui.bash --make-mode droid` against retained artifacts.
   Siso previously looked up some absolute paths under the source root
   and lost dependency records. Recompilation is possible even with the
   same output path. Never manufacture hashes or replace the state files.
4. After success the job runs the [payload verifier](#integrated-product-build)
   on `$nv`. Check the final job exit and log. If only verification failed,
   diagnose that step before invoking any build. For a compile failure,
   preserve logs, fix the first failing dependency, rebuild the affected
   target and resume under the same verified mapping. Never launch a
   competing graph or run a clean target.

The commands below describe independent setup. For host-side inspection
after migration, use the physical NVMe directory and its
`target/product/ps4` subdirectory. The checkout stays on the HDD.

## Googlebook Ruby source verification

The canonical repository pins the preferred Ruby recovery build
17068098 / CL3B.260622.301.R2 in
`device/sony/ps4/ruby-17068098.lock.json`. Keep the recovery archive,
extracted partitions, and `GBVENDOR.img` outside this Git worktree. Verify
the local files before using them in a product import:

```sh
python3 tools/verify_ruby_inputs.py \
  --archive /path/to/ruby-17068098/recovery.zip \
  --partitions /path/to/ruby-17068098/partitions \
  --gbvendor /path/to/GBVENDOR.img
```

This command streams SHA-256 and size checks only. It does not download,
extract, modify, package, or upload the proprietary inputs. The legacy
candidate016 lock is for a different Ruby image set and must not be used
with build 17068098. Run the focused verifier tests with
`python3 -m unittest tools.tests.test_verify_ruby_inputs -v`.

### Ruby launcher and onboarding

Use only the verified 17068098 partitions. Stage the four APKs and the desktop
serviceability library outside Git with their original partition paths. The hash lists are relative to the private
input directory. In the following commands `RUBY_PARTITIONS` is the verified
partition directory and `RUBY_STAGE` is a new empty private directory.

```sh
set -eu
while read -r digest relative; do
    partition=${relative%%/*}
    image_path=/${relative#*/}
    if [ "$partition" = system ]; then image_path=/system$image_path; fi
    mkdir -p "$RUBY_STAGE/$(dirname "$relative")"
    dump.erofs --cat --path="$image_path" "$RUBY_PARTITIONS/${partition}_a.img" > "$RUBY_STAGE/$relative"
    printf '%s  %s\n' "$digest" "$RUBY_STAGE/$relative" | sha256sum -c -
done < <(cat device/sony/ps4/ruby/17068098.sha256 \
              device/sony/ps4/ruby/17068098-libraries.sha256)
```

Expose that staging directory read-only at
`device/sony/ps4/ruby/inputs` in the AOSP build view before lunch. An empty
input directory preserves the component-only product. Partial or altered
inputs fail product evaluation. Run `m NexusLauncherRelease Login
SetupWizardDesktopPrebuilt_cl3b SetupWizardPrebuilt_cl3b framework-res`
and compare installed APKs against the same hash list at the actual
partition roots. Also compare the installed serviceability JAR with
`17068098-libraries.sha256` and verify its library registration XML. Check effective Recents and secondary HOME settings,
user install lists and privileged permission grants. See the
[Ruby contracts](docs/RUBY-DESKTOP.md) for remaining dependencies.
Package checks do not validate product images or a desktop session.

## Integrated product build

Stage the canonical board and hardware directories in the same AOSP view.
Keep the legacy `vendor/boot28/mesa` prebuilts outside that view and mount
verified Ruby inputs as described above. Reuse the same dedicated `OUT_DIR`.
Set the Mesa prerequisites and source the Android environment. Export the
existing `OUT_DIR` before lunch so `ANDROID_PRODUCT_OUT` points into it.
Set `PS4_PLATFORM` to this checkout, `PS4_KERNEL_IMAGE` to the selected
Kbuild `arch/x86/boot/bzImage` and `PS4_KERNEL_SHA256` to its independently
recorded digest. The wrapper reads the matching `vmlinux` in that Kbuild
tree. Run from the AOSP root.

```sh
lunch ps4_android-cp2a-eng
"$PS4_PLATFORM/tools/build_product.sh"
```

The first Soong invocation combines the four Ruby applications, Composer3,
allocator, mapper, Vulkan loader and graphics modules with the Android
dependencies needed by Mesa. Meson then builds RADV and RadeonSI against
that output. When the allocator or mapper is selected, the script also
prepares and checks the [pinned minigbm overlay](hardware/ps4/graphics/mesa/patches/README.md#minigbm)
before Soong and records its digest in the Mesa configuration. Stage the
whole graphics directory, including both patches. A standalone Mesa build
without allocator targets leaves minigbm alone.

The wrapper stages all five drivers, runs their Android ELF
checks, then runs `droid`. The product inherits Android 17's generic ramdisk
to include first-stage init. It requests separate v4 boot and init_boot
images and a content-sized EROFS system image.

The wrapper runs the following checks after `droid`. Run them directly
after an incremental resume to avoid starting another build. The host
needs `bsdtar`, GNU `readelf`, `fsck.erofs` and `dump.erofs` with `--cat`.

```sh
python3 -B "$PS4_PLATFORM/tools/verify_product.py" \
    "$ANDROID_BUILD_TOP" "$OUT_DIR" "$PS4_KERNEL_SHA256"
```

This uses AOSP's unpacker to compare the kernel and ramdisk with their
product inputs. The verifier checks both v4 headers for Android 17 and
the patch month from Soong. It compares the archived root `/init` with
the installed file and Soong's static x86-64 `init_first_stage` binary.
It lists fstab candidates and rejects the debug ramdisk marker.

The EROFS checks cover the PS4 product identity, API 37, x86-64 ABI,
eng variant, full security patch date and `ro.adb.secure=1` in
`/system/build.prop`. They also cover the four locked
Ruby APKs, serviceability JAR, permission files, five Mesa libraries,
graphics services, mapper, allocator and DRM libraries, driver properties,
VINTF fragments and the system Vulkan flag cache. Check image freshness,
AVB metadata, repeatability, first-stage mounts and the PS4 loader contract
separately. Inspect embedded metadata with the pinned AOSP tool, for example
`python3 -B "$ANDROID_BUILD_TOP/external/avb/avbtool.py" info_image --image "$ANDROID_PRODUCT_OUT/boot.img"`.
Repeat for `init_boot.img` and `system.img`. Record absent metadata and
check any separate vbmeta descriptors against the intended trust chain.
Listing metadata cannot authenticate a signing key or prove enforcement.
Preserve the incremental tree and build records.

## Android CLI and AOSP build boundary

The installed Android CLI is version `1.1.17205650`. Its help exposes APK/JAR/AAB analysis, SDK management, device UI and profiling, and generic Gradle/Bazel/custom builds. This repository has Soong `Android.bp` modules and no project `.androidconfig`, so use the pinned AOSP checkout's `source build/envsetup.sh`, `lunch`, and targeted `m <module>` commands for platform modules. Use the CLI for app artifact inspection and device diagnostics when those workflows are in scope; do not add a second Android app/build workflow to replace its existing features.

## Kernel Kconfig fragments

Apply [Gate 1 in requests.md §7](requests.md#7-kernel-boot-and-cpu-compatibility)
independently of Ruby verification and Android packaging. Follow the
[kernel workflow](docs/BOOT-INTEGRATION.md) for source and artifact checks.

After merging PS4 and Android kernel config fragments and running the
selected tree's `olddefconfig`, compare the resolved `.config` with every
input fragment:

Inputs must use Kconfig assignment or `# CONFIG_... is not set` syntax. The
checker rejects empty files, invalid lines and contradictory entries. Legacy
`scripts/config` command lists such as `ps4-ack.cfg` are not Kconfig fragments;
translate and review their requirements explicitly before merging or checking.
The checked [ACK 6.18.21 candidate fragment](device/sony/ps4/kernel/ps4-ack-android.config)
records the selected ICC-node and security settings. Its native Kconfig trial,
historical deviations and remaining qualifications are in
[boot integration](docs/BOOT-INTEGRATION.md#verification-only-evidence-2026-12-15).
The candidate IOMMU patch has a focused mocked host smoke test. Point
`PS4_ACK_SOURCE` at the unmodified pinned patch-tree source and run:

```sh
PS4_ACK_SOURCE=/path/to/ack/source python3 -m unittest tools.tests.test_kernel_iommu_policy -v
```

The test applies the patch to a temporary source copy and compiles extracted
policy functions with mocked devices. It is not a kernel or hardware test.

```sh
python3 tools/kernel/check_fragments.py \
  /path/to/kernel/.config \
  /path/to/ps4.config \
  /path/to/pinned/android-base.config
```

Exit status 1 means a requested setting was dropped or changed. Exit status
2 means an input could not be read or no fragments were supplied. This
read-only check does not build or modify the kernel tree. Its automated tests
use synthetic configs. The selected [ACK build](docs/PS4-GPU-FIRMWARE.md)
also passed the PS4 fragment check. Full source qualification remains open.

## Graphics fences and scanout

Use Android NDK r30, CMake and Ninja. Set ANDROID_NDK_HOME to the NDK root and SYSTEM_CORE to a clean
[AOSP system/core](https://android.googlesource.com/platform/system/core/+/545d2487e38192a2ce25040897ced877cf6b4f53/libsync/)
checkout at Android 17 r1 commit `545d2487e38192a2ce25040897ced877cf6b4f53`.
Set LIBDRM_SOURCE to Android 17 r1 external/libdrm at commit `12b44e2c3b5186a7e84a5f21830b077cb8587861` for the DRM UAPI headers.
Use system/core libsync and libcutils/include. Set MINIGBM_SOURCE to Android 17 r1
external/minigbm at `ce79bbee67b3e2ea7abb110e1415e9ceceaa6471` for cros_gralloc/cros_gralloc_handle.h.
Set HARDWARE_INTERFACES to Android 17 r1 hardware/interfaces at
`0162af698935100a590b7359581ac8b1b80693e5` for graphics/mapper/stable-c/include.
Retain upstream license notices with distributions.

```sh
cmake -S hardware/ps4/graphics -B out -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-37 \
  -DCMAKE_BUILD_TYPE=Release -DSYSTEM_CORE="$SYSTEM_CORE" -DLIBDRM_SOURCE="$LIBDRM_SOURCE" \
  -DMINIGBM_SOURCE="$MINIGBM_SOURCE" -DHARDWARE_INTERFACES="$HARDWARE_INTERFACES"
cmake --build out
readelf -h -d out/libps4_fences.so
nm -D --defined-only out/libps4_fences.so
```

The library targets btver2. The host test uses real file descriptors and a simulated
merge failure. It cannot verify Linux sync-file ioctls or GPU presentation.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -I"$d/tests/include" "$d/fence.c" "$d/tests/fence_test.c" -o out/fence_test
out/fence_test
```

The scanout test intercepts DRM calls at link time.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -I"$LIBDRM_SOURCE/include/drm" "$d/scanout.c" "$d/tests/scanout_test.c" -Wl,--wrap=ioctl -o out/scanout_test
out/scanout_test
nm -D --defined-only out/libps4_scanout.so
```

The presentation test simulates acquire-fence status, page flips and DRM
events. It requires no display device.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/tests/present_test.c" -Wl,--wrap=ioctl -o out/present_test
out/present_test
```

## Android platform modules

In an Android 17 r1 source workspace, place this project's hardware/ps4
directory at the same relative path. With an x86_64 Android product selected,
the Soong module targets are `m libps4_fences libps4_scanout`. The platform
build uses the vendor interface of libsync and the libdrm_headers module.
The standalone CMake build compiles sync.c directly. Only the standalone
build and an offline platform linkage check have been verified so far.

For HDMI timing selection and synchronous fallback, repeat the presentation
test command with `tests/hdmi_test.c` in place of `tests/present_test.c`.
Both tests link the same present.c implementation and intercept all ioctls.

The discovery test simulates DRM enumeration, routing, access errors,
disconnects and changing resource and timing counts.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present.c" "$d/discovery.c" "$d/tests/discovery_test.c" -Wl,--wrap=ioctl -o out/discovery_test
out/discovery_test
```

Repeat the presentation test command with `tests/events_test.c` and
`out/events_test` to exercise batch reads through a host pipe and simulated
KMS shutdown. No GPU or guest is required.

The Minigbm test uses the upstream Android handle layout with simulated
PRIME, framebuffer registration and GEM close operations.

```sh
d=hardware/ps4/graphics
flags="-Wall -Wextra -Werror -fsanitize=address,undefined"
clang $flags -I"$LIBDRM_SOURCE/include/drm" -c "$d/scanout.c" -o out/scanout_host.o
clang++ $flags -I"$LIBDRM_SOURCE/include/drm" -I"$SYSTEM_CORE/libcutils/include" \
  -I"$MINIGBM_SOURCE" "$d/minigbm.cpp" "$d/tests/minigbm_test.cpp" out/scanout_host.o \
  -Wl,--wrap=ioctl -o out/minigbm_test
out/minigbm_test
```

Exercise mapper ownership with the real AIMapper header, simulated mapper
callbacks and simulated framebuffer registration and removal.

```sh
d=hardware/ps4/graphics
clang -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  -c "$d/present.c" -o out/present_host.o
clang++ -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I"$SYSTEM_CORE/libcutils/include" -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  -I"$LIBDRM_SOURCE/include/drm" "$d/client_target.cpp" "$d/tests/client_target_test.cpp" \
  out/present_host.o -Wl,--wrap=ioctl -o out/client_target_test
out/client_target_test
```

## Composer3 client-target adapter

Soong target `m libps4_composer_target` uses Composer3 V5. For standalone
compilation use the platform SDK 37 aidl compiler on PATH and set
FRAMEWORKS_NATIVE to Android 17 r1 frameworks/native at
`ae266dcb706d083868578cfedce381ef44488a07`. Include common/support and
the frozen AIDL definitions in HARDWARE_INTERFACES.

```sh
c=$HARDWARE_INTERFACES/graphics/composer/aidl/aidl_api/android.hardware.graphics.composer3/5
g=$HARDWARE_INTERFACES/graphics/common/aidl/aidl_api/android.hardware.graphics.common/7
a=$HARDWARE_INTERFACES/common/aidl/aidl_api/android.hardware.common/2
dm=$HARDWARE_INTERFACES/drm/common/aidl/aidl_api/android.hardware.drm.common/1
ac=$HARDWARE_INTERFACES/graphics/allocator/aidl/aidl_api/android.hardware.graphics.allocator/3
aidl --lang=ndk --structured --stability=vintf --min_sdk_version=37 \
  -I"$c" -I"$g" -I"$a" -I"$dm" -I"$ac" -h out/gen/include -o out/gen \
  "$c"/android/hardware/graphics/composer3/*.aidl \
  "$g"/android/hardware/graphics/common/*.aidl \
  "$a"/android/hardware/common/NativeHandle.aidl \
  "$dm"/android/hardware/drm/{HdcpLevel,HdcpLevels}.aidl \
  "$ac"/android/hardware/graphics/allocator/*.aidl
cmake -S hardware/ps4/graphics -B out -DCOMPOSER_AIDL_INCLUDE="$PWD/out/gen/include" \
  -DFRAMEWORKS_NATIVE="$FRAMEWORKS_NATIVE"
cmake --build out
```

The archive still requires Android platform linkage. The Linux test uses
upstream NativeHandle.cpp, the scanout sources and real host descriptors.
Mapper callbacks, libcutils storage and device ioctls are simulated.
NDEBUG avoids a glibc and Binder assertion macro conflict. Test checks call
abort directly. Upstream NativeHandle.cpp has a signed comparison warning.

```sh
d=hardware/ps4/graphics
for unit in present scanout; do
  clang -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
    -c "$d/$unit.c" -o "out/${unit}_host.o"
done
clang++ -std=c++20 -DNDEBUG -Wall -Wextra -fsanitize=address,undefined \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_ndk" \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_cpp" \
  -Iout/gen/include -I"$HARDWARE_INTERFACES/common/support/include" \
  -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
  -I"$LIBDRM_SOURCE/include/drm" -I"$MINIGBM_SOURCE" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  -I"$SYSTEM_CORE/libcutils/include" "$d/composer_target.cpp" \
  "$d/tests/composer_target_test.cpp" "$HARDWARE_INTERFACES/common/support/NativeHandle.cpp" \
  "$d/client_target.cpp" "$d/minigbm.cpp" "$d/composer_display.cpp" out/{present,scanout}_host.o \
  -Wl,--wrap=ioctl -o out/composer_target_test
out/composer_target_test
```

### Platform C++ linkage

Build the Composer3 adapter with Soong for Android platform integration.
The standalone NDK archive checks compilation. Its libc++ uses
`std::__ndk1`, while the platform allocator and composer AIDL libraries
use `std::__1`. The allocator passes a C++ string across this boundary,
so a successful ELF link alone cannot establish compatibility.

For an offline platform link check, set PLATFORM_CLANG to the Android 17
platform Clang directory, ANDROID_SYSROOT to the API 37 NDK sysroot, and
PS4_PRODUCT_OUT to the output of the matching PS4 platform build. Generate
the AIDL headers above first.

```sh
d=hardware/ps4/graphics
mkdir -p out/platform
for source in "$d"/{composer_display,composer_target,composer_vsync,mapper_allocator,mapper_library}.cpp \
    "$HARDWARE_INTERFACES/common/support/NativeHandle.cpp"; do
  "$PLATFORM_CLANG/bin/clang++" --target=x86_64-linux-android37 --sysroot="$ANDROID_SYSROOT" \
    -nostdinc++ -isystem "$PLATFORM_CLANG/include/c++/v1" \
    -std=c++20 -O2 -fPIC -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma \
    -Iout/gen/include -I"$HARDWARE_INTERFACES/common/support/include" \
    -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" \
    -I"$SYSTEM_CORE/libcutils/include" -I"$LIBDRM_SOURCE/include/drm" \
    -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_cpp" \
    -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_platform" \
    -c "$source" -o "out/platform/$(basename "${source%.cpp}").o"
done
vendor=$PS4_PRODUCT_OUT/system/vendor/lib64
system=$PS4_PRODUCT_OUT/system/lib64
"$PLATFORM_CLANG/bin/clang++" --target=x86_64-linux-android37 --sysroot="$ANDROID_SYSROOT" \
  -nostdlib++ -shared -Wl,--no-undefined out/platform/*.o out/libps4_scanout.so \
  "$vendor"/android.hardware.graphics.allocator-V3-ndk.so \
  "$vendor"/android.hardware.graphics.composer3-V5-ndk.so \
  "$vendor"/android.hardware.common-V2-ndk.so "$vendor"/libcutils.so \
  "$system"/libbinder_ndk.so "$vendor"/libc++.so -ldl -o out/platform/libps4_composer_linkcheck.so
readelf -d out/platform/libps4_composer_linkcheck.so
```

The check links the adapter against platform artifacts. It also passed with
the entire Soong-built `libps4_composer_target.a` and the Soong-built
`libps4_scanout.so` in place of the separately compiled adapter objects and
scanout library. That check used the matching platform Clang and the vendor
`libaidlcommonsupport.a` in place of `NativeHandle.o`. The ELF uses platform
libc++ and has no RPATH or RUNPATH. Runtime loading, service registration
and image integration require separate verification.

## PS4 Android product

Place both `device/sony/ps4` and `hardware/ps4` under an Android 17 r1 source
root. The development selection is `lunch ps4_android-cp2a-eng`.
Use `m libps4_fences libps4_scanout libps4_composer_target` for component
builds. The product packages the two shared graphics libraries. The
Composer3 adapter is a static library for the future service executable.

The board uses upstream x86_64 as its native baseline. PS4 graphics modules
use btver2. For [image verification](docs/BOOT-INTEGRATION.md), use the same
`ps4_android-cp2a-eng` product and its actual Android image targets. Check
that each target produces a fresh artifact. Disabled targets and standalone
repacks cannot satisfy Gate 2.

AOSP product resolution and the three Soong module builds passed on Android
17 cp2a. The two shared libraries were installed into the vendor output.
Service registration and runtime display validation are separate.

## Hotplug and mapper loader tests

The hotplug test simulates netlink messages and checks card matching,
sender identity, and truncated messages. It does not open a netlink socket.

```sh
d=hardware/ps4/graphics
clang -Wall -Wextra -Werror -fsanitize=address,undefined \
  "$d/hotplug.c" "$d/tests/hotplug_test.c" -Wl,--wrap=recvmsg -o out/hotplug_test
out/hotplug_test
```

The mapper loader test simulates Android's HAL loader and checks failure
handling and library lifetime. It uses the pinned platform Binder headers.

```sh
d=hardware/ps4/graphics
clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_ndk" \
  -isystem "$FRAMEWORKS_NATIVE/libs/binder/ndk/include_platform" \
  -I"$HARDWARE_INTERFACES/graphics/mapper/stable-c/include" -I"$SYSTEM_CORE/libcutils/include" \
  -idirafter "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include" \
  "$d/mapper_library.cpp" "$d/tests/mapper_library_test.cpp" \
  -Wl,--wrap=dlsym,--wrap=dlclose -o out/mapper_library_test
out/mapper_library_test
```

## Present fences

`ComposerDisplay::presentWithFence` waits for a flip event or, after a
legacy modeset, a subsequent vblank. It then exports a signaled DRM sync
object as a sync file. The caller owns the returned descriptor. This
synchronous path requires DRM sync-object support. A timeout or export error
can occur after submission, so continue dispatching events and avoid
resubmitting the frame. The display owner must remain the sole DRM reader.

```sh
d=hardware/ps4/graphics
cc -Wall -Wextra -Werror -fsanitize=address,undefined -I"$LIBDRM_SOURCE/include/drm" \
  "$d/present_fence.c" "$d/tests/present_fence_test.c" -Wl,--wrap=ioctl -o out/present_fence_test
out/present_fence_test
```

## Android CLI

`android info` and `android sdk list` inspect the CLI and SDK environment.
The platform checkout uses Soong for native module builds. The installed
CLI's project description command expects a Gradle wrapper, which this
platform repository does not use. Build the native targets with the
Soong commands above. Physical deployment and testing need separate explicit
authorization; the startup-menu milestone scopes an authorized first boot but
does not itself grant deployment permission. Focused QEMU verification is
authorized as a secondary check.

## Mesa graphics

The product packages RadeonSI for EGL/GLES and RADV for Vulkan. Build their
Android libraries before building the product image. The Mesa build uses the
platform's `external/mesa3d`, AOSP's libdrm and Android platform libraries,
including `libui` for gralloc mapper 5 and platform `libc++` for ABI
compatibility. Soong builds the native dependencies and the NDK cross-compiles
Mesa. The script requires a clean pinned manifest and the pinned Mesa
revision. It applies the PS4 overlay to a clean Mesa tree and verifies the
exact resulting diff on every run. It also checks the effective
`repo manifest` Mesa revision before Soong and after Meson setup. To run
the same source preparation and checks directly, use
`python3 hardware/ps4/graphics/mesa/provenance.py "$ANDROID_BUILD_TOP"`.
Keep Git and repo on PATH. Use a clean staging view without the legacy
`vendor/boot28/mesa/Android.bp` prebuilts. They install to the same five
paths as the canonical Mesa modules. Preserve the legacy tree separately.
The script checks for the selected tree’s mapper 5 source in Meson’s
compilation database because the `ui` dependency is optional upstream.
This is a configuration check. It cannot verify mapper operation. Verify the driver-reported
Vulkan API, Android-required extensions, external memory/fence paths and dEQP
level before adding Vulkan feature XML or enabling HWUI/SurfaceFlinger Vulkan.
RADV's inspected source supports GFX6/GFX7 at Vulkan 1.3 outside `ANDROID_STRICT`
and caps strict builds at 1.1. The source's Meson `android-strict` option
is pinned to true on both setup and reconfiguration. Meson introspection
must confirm it before compilation. The last verified configuration is
written to `$OUT_DIR/ps4-mesa/configuration.json`. This records source and
option checks only. Check the build exit status and staged artifacts separately.
GFX6 compute queues are disabled in that snapshot because of a possible hang.
Android 17's Vulkan loader provides required presentation extensions behind aconfig flags:
`present_mode_fifo_latest_ready_ext2`, `present_id2_khr`, and
`vk_khr_present_wait2_gpu`. The product verifier compares the image and
staged `system/etc/aconfig_flags.pb` and runs the product host `aconfig`
tool to check that cp2a sets all three to enabled and read-only. Verify
the actual driver and loader behavior separately. RADV source includes Android
AHardwareBuffer support for Android API 26+, but its comments also require
kernel support for working exposure. These facts do not establish PS4 runtime
compatibility or Android 17 Vulkan conformance.

### Vulkan versus GLES performance capture

After the relevant runtime test is authorized, compare Vulkan and GLES on the
same PS4, image revision, display mode, resolution and repeatable application
scene. Capture the same duration several times and record median and tail frame
times, missed frames, CPU thread time, available GPU counters, Vulkan CPU
timing, process/system memory, and buffer/fence behavior. Do not infer zero-copy
from API selection or memory totals alone. Use the installed Android CLI's
Perfetto system trace for these signals:

```sh
android profiler systemtrace prepare --device "$ANDROID_DEVICE" \
  --session "$TRACE_SESSION" --package "$APP_ID" --preset graphics \
  --enable cpu.sched,cpu.slices,gpu.frame-lifecycle,gpu.counters,gpu.memory,vulkan.cpu-timing,memory.process,memory.system
android profiler systemtrace start --device "$ANDROID_DEVICE" \
  --session "$TRACE_SESSION" --duration 30 --output "$TRACE_OUTPUT"
```

The CLI exposes these trace categories, but actual PS4 measurements remain
uncollected until an authorized hardware run. Host/QEMU traces cannot prove PS4
GPU performance.

After selecting `ps4_android`, set `ANDROID_NDK_HOME` to an NDK with the
Android 37 x86_64 toolchain and run

```sh
hardware/ps4/graphics/mesa/build.sh
```

Meson, Ninja, pkg-config, Python with Mako and PyYAML, and patchelf must be
available. Set `MESON` if the Meson executable is outside PATH. The script
uses the Android 17 AOSP linker for the platform's LLVM bitcode libraries.
Set `PS4_MESA_PLATFORM_LD` if the checkout uses a different linker version.
The staged libraries are written under `$OUT_DIR/ps4-mesa/prebuilts` and
installed by the product's normal build rules.

Compilation and packaging do not establish PS4 GPU operation. The current ACK
6.18.21 candidate embeds its AMDGPU firmware in the built-in firmware table,
and the integrated product build receives the hash-verified kernel artifact.
Verify those inputs in the completed product images. GPU initialization,
firmware provenance for all ASIC revisions, buffer allocation, scanout,
Android presentation and physical operation remain open. See the
[PS4 GPU firmware and initialization record](docs/PS4-GPU-FIRMWARE.md).
