# Graphics fences

Use Android NDK r30, CMake and Ninja. Set ANDROID_NDK_HOME to the NDK root and SYSTEM_CORE to a clean
[AOSP system/core](https://android.googlesource.com/platform/system/core/+/545d2487e38192a2ce25040897ced877cf6b4f53/libsync/)
checkout at Android 17 r1 commit `545d2487e38192a2ce25040897ced877cf6b4f53`.
Only the libsync directory is needed. Its Apache 2.0 source is compiled unchanged.
Retain upstream license notices with distributions.

```sh
cmake -S hardware/ps4/graphics -B out -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-37 \
  -DCMAKE_BUILD_TYPE=Release -DSYSTEM_CORE="$SYSTEM_CORE"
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
