# Graphics fences and scanout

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
build has been compiled so far. No complete PS4 product is defined yet.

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
  "$c"/android/hardware/graphics/composer3/{ClientTarget,Buffer,DisplayConfiguration,VrrConfig,OutputType,IComposerCallback,VsyncPeriodChangeTimeline,RefreshRateChangedDebugData}.aidl \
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
