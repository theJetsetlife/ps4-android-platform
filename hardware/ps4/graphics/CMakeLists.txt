cmake_minimum_required(VERSION 3.22)
project(ps4_fences LANGUAGES C CXX)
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
