cmake_minimum_required(VERSION 3.22)
project(ps4_fences LANGUAGES C CXX)

# Host unit tests for the C sources. They intercept system calls at link
# time and need no DRM device. Configure with the host compiler:
#   cmake -S hardware/ps4/graphics -B out/host-tests -DPS4_GRAPHICS_HOST_TESTS=ON \
#     -DLIBDRM_SOURCE="$LIBDRM_SOURCE"
#   cmake --build out/host-tests && ctest --test-dir out/host-tests --output-on-failure
option(PS4_GRAPHICS_HOST_TESTS "Build and register the host C unit tests" OFF)
if(PS4_GRAPHICS_HOST_TESTS)
    if(ANDROID)
        message(FATAL_ERROR "Host tests require the host toolchain")
    endif()
    set(LIBDRM_SOURCE "" CACHE PATH "Android external/libdrm checkout")
    if(NOT EXISTS "${LIBDRM_SOURCE}/include/drm/drm.h")
        message(FATAL_ERROR "Set LIBDRM_SOURCE to the Android external/libdrm checkout")
    endif()
    enable_testing()
    # -UNDEBUG keeps assert() active in every build type.
    # The product modules build for btver2; tests use the same instruction set.
    set(checks -Wall -Wextra -Werror -UNDEBUG -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma)
    set(sanitizers -fsanitize=address,undefined)
    function(ps4_host_test name wrap)
        add_executable(${name} ${ARGN})
        target_compile_options(${name} PRIVATE ${checks} ${sanitizers})
        target_include_directories(${name} PRIVATE "${LIBDRM_SOURCE}/include/drm")
        target_link_options(${name} PRIVATE ${sanitizers} "-Wl,--wrap=${wrap}")
        add_test(NAME ${name} COMMAND ${name})
    endfunction()
    # fence_test uses the host stand-in for <android/sync.h> and real fds.
    add_executable(fence_test fence.c tests/fence_test.c)
    target_compile_options(fence_test PRIVATE ${checks})
    target_include_directories(fence_test PRIVATE tests/include)
    add_test(NAME fence_test COMMAND fence_test)
    ps4_host_test(scanout_test ioctl scanout.c tests/scanout_test.c)
    ps4_host_test(converter_test ioctl scanout.c tests/converter_test.c)
    ps4_host_test(present_test ioctl present.c tests/present_test.c)
    ps4_host_test(hdmi_test ioctl present.c tests/hdmi_test.c)
    ps4_host_test(events_test ioctl present.c tests/events_test.c)
    ps4_host_test(discovery_test ioctl present.c discovery.c tests/discovery_test.c)
    ps4_host_test(edid_test ioctl present.c discovery.c tests/edid_test.c)
    ps4_host_test(present_fence_test ioctl present_fence.c tests/present_fence_test.c)
    ps4_host_test(hotplug_test recvmsg hotplug.c tests/hotplug_test.c)
    return()
endif()

if(NOT ANDROID OR NOT ANDROID_ABI STREQUAL "x86_64")
    message(FATAL_ERROR "Select the Android x86_64 toolchain")
endif()
set(SYSTEM_CORE "" CACHE PATH "AOSP system/core source directory")
add_library(ps4_fences SHARED fence.c "${SYSTEM_CORE}/libsync/sync.c")
target_include_directories(ps4_fences PRIVATE "${SYSTEM_CORE}/libsync/include")
target_compile_options(ps4_fences PRIVATE -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma -Werror)
set_source_files_properties(fence.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
target_link_options(ps4_fences PRIVATE "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
set_property(TARGET ps4_fences APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")

set(LIBDRM_SOURCE "" CACHE PATH "Android external/libdrm checkout")
set(MINIGBM_SOURCE "" CACHE PATH "Android external/minigbm checkout")
if(NOT EXISTS "${MINIGBM_SOURCE}/cros_gralloc/cros_gralloc_handle.h")
    message(FATAL_ERROR "Set MINIGBM_SOURCE to the Android 17 r1 external/minigbm checkout")
endif()
set(HARDWARE_INTERFACES "" CACHE PATH "Android hardware/interfaces checkout")
add_library(ps4_scanout SHARED client_target.cpp minigbm.cpp scanout.c present.c present_fence.c discovery.c hotplug.c)
target_include_directories(ps4_scanout PRIVATE "${LIBDRM_SOURCE}/include/drm"
    "${SYSTEM_CORE}/libcutils/include" "${MINIGBM_SOURCE}"
    "${HARDWARE_INTERFACES}/graphics/mapper/stable-c/include")
target_compile_options(ps4_scanout PRIVATE -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma -Wall -Wextra -Werror)

set(COMPOSER_AIDL_INCLUDE "" CACHE PATH "Generated Composer3 NDK headers")
set(FRAMEWORKS_NATIVE "" CACHE PATH "Android frameworks/native checkout")
if(COMPOSER_AIDL_INCLUDE)
    add_library(ps4_composer_target STATIC composer_display.cpp composer_target.cpp composer_vsync.cpp mapper_allocator.cpp mapper_library.cpp)
    target_compile_features(ps4_composer_target PRIVATE cxx_std_20)
    target_include_directories(ps4_composer_target PRIVATE
        "${LIBDRM_SOURCE}/include/drm"
        "${COMPOSER_AIDL_INCLUDE}" "${HARDWARE_INTERFACES}/common/support/include"
        "${HARDWARE_INTERFACES}/graphics/mapper/stable-c/include"
        "${SYSTEM_CORE}/libcutils/include")
    target_include_directories(ps4_composer_target SYSTEM PRIVATE
        "${FRAMEWORKS_NATIVE}/libs/binder/ndk/include_cpp"
        "${FRAMEWORKS_NATIVE}/libs/binder/ndk/include_platform")
    target_compile_options(ps4_composer_target PRIVATE
        -march=btver2 -mno-avx2 -mno-bmi2 -mno-fma -Wall -Wextra -Werror)
endif()
