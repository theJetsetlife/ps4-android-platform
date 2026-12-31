#!/usr/bin/env bash
set -euo pipefail

: "${ANDROID_BUILD_TOP:?Source build/envsetup.sh and select ps4_android first}"
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the installed Android NDK}"
if [[ ${TARGET_PRODUCT:-} != ps4_android ]]; then
    echo "Select the ps4_android product before building Mesa." >&2
    exit 1
fi

top=$ANDROID_BUILD_TOP
provenance=$(dirname "$(realpath "$0")")/provenance.py
out_arg=${OUT_DIR:-out}
if [[ $out_arg = /* ]]; then out=$out_arg; else out=$top/$out_arg; fi
work=$out/ps4-mesa
# Drop the previous libraries and build record first. A failed or
# interrupted run, including a failed source check after a pin change,
# must not leave earlier output for Android.mk to install.
rm -rf "$work/prebuilts" "$work/prebuilts.new"
rm -f "$work/configuration.json" "$work/configuration.pending.json"
# The product always installs the minigbm allocator and mapper, so every run
# checks the pinned Mesa and minigbm overlays, whatever targets follow.
python3 "$provenance" "$top"
toolchain=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64
meson=${MESON:-meson}
for tool in "$meson" ninja pkg-config patchelf python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
[[ -x $toolchain/bin/x86_64-linux-android37-clang++ ]] || {
    echo "The NDK must provide the Android 37 x86_64 toolchain." >&2
    exit 1
}

# Build Mesa's Android platform dependencies with Soong. These are the same
# vendor variants the product will use at runtime.
elf_target=$out_arg/soong/.intermediates/external/elfutils/libelf/android_x86_64_jaguar_static/libelf.a
zstd_target=$out_arg/soong/.intermediates/external/zstd/libzstd/android_x86_64_jaguar_static/libzstd.a
native_targets=(
    "$elf_target"
    "$zstd_target"
    "$out_arg/soong/.intermediates/system/core/libcutils/libcutils/android_vendor_x86_64_jaguar_shared/libcutils.so"
    "$out_arg/soong/.intermediates/system/logging/liblog/liblog/android_vendor_x86_64_jaguar_shared/liblog.so"
    "$out_arg/soong/.intermediates/hardware/libhardware/libhardware/android_x86_64_jaguar_shared/libhardware.so"
    "$out_arg/soong/.intermediates/system/core/libsync/libsync/android_x86_64_jaguar_shared/libsync.so"
    "$out_arg/soong/.intermediates/frameworks/native/libs/nativewindow/libnativewindow/android_vendor_x86_64_jaguar_shared/libnativewindow.so"
    "$out_arg/soong/.intermediates/frameworks/native/libs/ui/libui/android_vendor_x86_64_jaguar_shared/libui.so"
    "$out_arg/soong/.intermediates/external/libdrm/libdrm/android_vendor_x86_64_jaguar_shared/libdrm.so"
    "$out_arg/soong/.intermediates/external/libdrm/amdgpu/libdrm_amdgpu/android_vendor_x86_64_jaguar_shared/libdrm_amdgpu.so"
    "$out_arg/soong/.intermediates/prebuilts/clang/host/linux-x86/libc++/android_vendor_x86_64_jaguar_shared/libc++.so"
)
(cd "$top" && build/soong/soong_ui.bash --make-mode "${native_targets[@]}" "$@")

mkdir -p "$work" "$work/deps/lib/pkgconfig"
# Platform static libraries may contain LLVM bitcode. Link them with the
# matching AOSP linker, which can also link the NDK-generated objects. Use
# Android's platform libc++ headers and runtime so Mesa's mapper calls share
# the same C++ ABI as libui. Select the Clang release Soong uses for the
# product (LLVM_PREBUILTS_VERSION, else RELEASE_BUILD_CLANG_VERSION) and
# mirror its header order for the platform libc++ module: the target
# __config_site first, then that release's libc++ headers. The LLVM 8 copy
# under external/ does not match the libc++.so runtime and must not be used.
clang_version=${LLVM_PREBUILTS_VERSION:-$(cd "$top" && build/soong/soong_ui.bash --dumpvar-mode RELEASE_BUILD_CLANG_VERSION)}
[[ $clang_version =~ ^clang-r[0-9]+[a-z]*$ ]] || {
    echo "Could not determine the product Clang release (got '$clang_version')." >&2
    exit 1
}
# Soong takes its tools from LLVM_PREBUILTS_BASE, but the libc++ module (and
# its exported headers) always comes from the prebuilts/clang/host/linux-x86
# project, whatever that base is.
clang_dir=${LLVM_PREBUILTS_BASE:-$top/prebuilts/clang/host}/linux-x86/$clang_version
[[ $clang_dir = /* ]] || clang_dir=$top/$clang_dir
libcxx_dir=$top/prebuilts/clang/host/linux-x86/$clang_version
platform_ld=${PS4_MESA_PLATFORM_LD:-$clang_dir/bin/ld.lld}
[[ -x $platform_ld ]] || { echo "Set PS4_MESA_PLATFORM_LD to the AOSP linker." >&2; exit 1; }
libcxx_config_site=$libcxx_dir/android_libc++/platform/x86_64/include/c++/v1
libcxx_headers=$libcxx_dir/include/c++/v1
libcxx_runtime=$out/soong/.intermediates/prebuilts/clang/host/linux-x86/libc++/android_vendor_x86_64_jaguar_shared/libc++.so
[[ -f $libcxx_config_site/__config_site && -f $libcxx_headers/__config && -f $libcxx_runtime ]] || {
    echo "The Android 17 platform libc++ headers or runtime are missing." >&2
    exit 1
}
export PS4_MESA_PLATFORM_LD=$platform_ld
export PS4_MESA_TOP=$top PS4_MESA_TOOLCHAIN=$toolchain PS4_MESA_WORK=$work
export PS4_MESA_ELF=$out/soong/.intermediates/external/elfutils/libelf/android_x86_64_jaguar_static/libelf.a
export PS4_MESA_ZSTD=$out/soong/.intermediates/external/zstd/libzstd/android_x86_64_jaguar_static/libzstd.a
export PS4_MESA_LIBCXX=$libcxx_runtime
export PS4_MESA_LIBCXX_CONFIG_SITE=$libcxx_config_site
export PS4_MESA_LIBCXX_HEADERS=$libcxx_headers
export PS4_MESA_OUT=$out
python3 - <<'PY'
import os
from pathlib import Path

top = Path(os.environ["PS4_MESA_TOP"])
tool = Path(os.environ["PS4_MESA_TOOLCHAIN"]) / "bin"
work = Path(os.environ["PS4_MESA_WORK"])
out = Path(os.environ["PS4_MESA_OUT"])
includes = [
    "system/core/libcutils/include",
    "frameworks/native/libs/binder/ndk/include_cpp",
    "system/libhidl/base/include",
    "system/libhwbinder/include",
    "system/libfmq/base",
    "frameworks/native/vulkan/include",
    "system/core/libsync/include",
    "system/logging/liblog/include",
    "hardware/libhardware/include",
    "frameworks/native/libs/ui/include",
    "frameworks/native/libs/math/include",
    "frameworks/native/libs/ui/include_private",
    "frameworks/native/libs/nativebase/include",
    "frameworks/native/libs/nativewindow/include",
    "frameworks/native/libs/nativewindow/include-private",
    "frameworks/native/libs/utils/include",
    "system/libbase/include",
    "system/core/libutils/include",
    "system/core/libsystem/include",
]
flags = ["-march=btver2", "-mno-avx2", "-mno-bmi2", "-mno-fma"]
flags += ["-I" + str(top / p) for p in includes]
# The same order as Soong's androidLibcxxHeaderDirs("platform", "x86_64").
flags += ["-nostdinc++", "-isystem", os.environ["PS4_MESA_LIBCXX_CONFIG_SITE"]]
flags += ["-isystem", os.environ["PS4_MESA_LIBCXX_HEADERS"]]
generated_root = out / "soong/.intermediates/hardware/interfaces/graphics/common"
generated_include_dirs = set()
aidl_header = generated_root / "aidl/android.hardware.graphics.common-V7-ndk-source/gen/include/aidl/android/hardware/graphics/common/BufferUsage.h"
if not aidl_header.is_file():
    raise SystemExit("Soong did not generate the Android graphics AIDL headers needed by libui")
generated_include_dirs.add(str(aidl_header.parents[5]))
hidl_headers = [
    path for path in generated_root.rglob("types.h")
    if path.as_posix().endswith(("/android/hardware/graphics/common/1.2/types.h", "/android/hardware/graphics/common/1.1/types.h", "/android/hardware/graphics/common/1.0/types.h"))
]
if not any(path.as_posix().endswith("/android/hardware/graphics/common/1.2/types.h") for path in hidl_headers):
    raise SystemExit("Soong did not generate the Android graphics HIDL 1.2 headers needed by libui")
generated_include_dirs.update(str(path.parents[5]) for path in hidl_headers)
flags += ["-I" + path for path in sorted(generated_include_dirs)]
cross = f"""[binaries]
c = {str(tool / 'x86_64-linux-android37-clang')!r}
cpp = {str(tool / 'x86_64-linux-android37-clang++')!r}
ar = {str(tool / 'llvm-ar')!r}
strip = {str(tool / 'llvm-strip')!r}
pkg-config = 'pkg-config'
[host_machine]
system = 'android'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
[properties]
needs_exe_wrapper = true
pkg_config_libdir = {str(work / 'deps/lib/pkgconfig')!r}
[built-in options]
c_args = {flags!r}
cpp_args = {(flags + ["-include", "cmath"])!r}
cpp_link_args = {["--ld-path=" + os.environ["PS4_MESA_PLATFORM_LD"], "-nostdlib++", "-Wl,--no-as-needed," + os.environ["PS4_MESA_LIBCXX"], "-Wl,--as-needed"]!r}
"""
(work / "android-cross.ini").write_text(cross)
pkgconfig = work / "deps/lib/pkgconfig"

soong = out / "soong/.intermediates"
modules = {
    "cutils": soong / "system/core/libcutils/libcutils/android_vendor_x86_64_jaguar_shared/libcutils.so",
    "log": soong / "system/logging/liblog/liblog/android_vendor_x86_64_jaguar_shared/liblog.so",
    "hardware": soong / "hardware/libhardware/libhardware/android_x86_64_jaguar_shared/libhardware.so",
    "sync": soong / "system/core/libsync/libsync/android_x86_64_jaguar_shared/libsync.so",
    # Mesa is packaged as a vendor prebuilt; use the vendor ABI stub so its
    # Android native-window imports match the symbols declared to Soong.
    "nativewindow": soong / "frameworks/native/libs/nativewindow/libnativewindow/android_vendor_x86_64_jaguar_shared/libnativewindow.so",
    "ui": soong / "frameworks/native/libs/ui/libui/android_vendor_x86_64_jaguar_shared/libui.so",
    "libdrm": soong / "external/libdrm/libdrm/android_vendor_x86_64_jaguar_shared/libdrm.so",
    "libdrm_amdgpu": soong / "external/libdrm/amdgpu/libdrm_amdgpu/android_vendor_x86_64_jaguar_shared/libdrm_amdgpu.so",
}
headers = {
    "cutils": ["system/core/libcutils/include"],
    "hardware": ["hardware/libhardware/include"],
    "log": ["system/logging/liblog/include"],
    "sync": ["system/core/libsync/include"],
    "nativewindow": ["frameworks/native/libs/nativewindow/include", "frameworks/native/libs/nativewindow/include-private", "frameworks/native/libs/nativebase/include"],
    "ui": includes + sorted(generated_include_dirs),
    "libdrm": ["external/libdrm", "external/libdrm/include/drm"],
    "libdrm_amdgpu": ["external/libdrm", "external/libdrm/include/drm", "external/libdrm/amdgpu"],
}
versions = {"libdrm": "2.4.124", "libdrm_amdgpu": "2.4.124"}
for name, library in modules.items():
    flags = " ".join("-I" + str(top / include) if not Path(include).is_absolute() else "-I" + include for include in headers[name])
    required = {"libdrm_amdgpu": "Requires: libdrm\n", "cutils": "Requires: ui\n"}.get(name, "")
    (pkgconfig / f"{name}.pc").write_text(
        f"Name: {name}\nDescription: Android 17 {name}\nVersion: {versions.get(name, '1.0')}\n"
        f"{required}Libs: {library}\nCflags: {flags}\n"
    )
PY

export PKG_CONFIG_LIBDIR=$work/deps/lib/pkgconfig
setup() {
    local build=$1 source=$2
    shift 2
    if [[ -f $build/meson-private/coredata.dat ]]; then
        "$meson" setup --clearcache --reconfigure "$build" "$source" "$@"
    else
        "$meson" setup "$build" "$source" --cross-file "$work/android-cross.ini" --wrap-mode=nodownload "$@"
    fi
}
cat > "$work/deps/lib/pkgconfig/libelf.pc" <<PC
Name: libelf
Description: Android platform elfutils
Version: 0.191
Libs: $PS4_MESA_ELF $PS4_MESA_ZSTD -lz
Cflags: -I$top/external/elfutils/libelf -I$top/external/elfutils/bionic-fixup
PC

setup "$work/mesa" "$top/external/mesa3d" \
    -Dbuildtype=release -Dplatforms=android -Dplatform-sdk-version=37 \
    -Dandroid-strict=true -Dandroid-stub=false -Dandroid-libperfetto=disabled -Dandroid-libbacktrace=disabled \
    -Dgallium-drivers=radeonsi -Dvulkan-drivers=amd -Damd-use-llvm=false -Dllvm=disabled \
    -Dglx=disabled -Degl=enabled -Degl-lib-suffix=_mesa -Dgbm=disabled \
    -Dopengl=false -Dgles1=enabled -Dgles2=enabled -Dexpat=disabled \
    -Dxmlconfig=disabled -Dzstd=disabled -Dbuild-tests=false
"$meson" introspect --buildoptions "$work/mesa" |
    python3 "$provenance" "$top" "$work/configuration.pending.json"
"$meson" compile -C "$work/mesa" \
    vulkan_radeon gallium_dri EGL_mesa GLESv1_CM GLESv2

staging=$work/prebuilts.new
mkdir "$staging"
stage() {
    local source=$1 name=$2
    cp -L "$source" "$staging/$name"
    patchelf --remove-rpath --set-soname "$name" "$staging/$name"
    "$toolchain/bin/llvm-strip" --strip-unneeded "$staging/$name"
}
stage "$work/mesa/src/gallium/targets/dri/libgallium_dri.so" libgallium_dri.so
stage "$work/mesa/src/egl/libEGL_mesa.so" libEGL_mesa.so
stage "$work/mesa/src/mesa/glapi/es1api/libGLESv1_CM.so" libGLESv1_CM_mesa.so
stage "$work/mesa/src/mesa/glapi/es2api/libGLESv2.so" libGLESv2_mesa.so
stage "$work/mesa/src/amd/vulkan/libvulkan_radeon.so" vulkan.radeon.so
# Meson may give EGL or GLES a versioned SONAME. Match the Android names.
for file in "$staging"/*.so; do
    for mapping in 'libEGL_mesa.so.1:libEGL_mesa.so' \
                   'libGLESv1_CM.so.1:libGLESv1_CM_mesa.so' \
                   'libGLESv2.so.2:libGLESv2_mesa.so'; do
        patchelf --replace-needed "${mapping%%:*}" "${mapping#*:}" "$file"
    done
done
mv "$staging" "$work/prebuilts"

# Run Android's prebuilt ELF and dependency checks immediately after staging.
# This catches ABI or DT_NEEDED mismatches before the much larger product build.
(cd "$top" && build/soong/soong_ui.bash --make-mode \
    libgallium_dri libEGL_mesa libGLESv1_CM_mesa libGLESv2_mesa vulkan.radeon)

# Only now record the library digests with the source identities. Without
# configuration.json, `provenance.py --verify "$work"` rejects the libraries.
python3 "$provenance" "$top" --finalize "$work"
