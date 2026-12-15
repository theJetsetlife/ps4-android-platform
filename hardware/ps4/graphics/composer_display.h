#pragma once
#include "composer_target.h"
#include <drm_mode.h>
#include <aidl/android/hardware/graphics/composer3/ClientTarget.h>

namespace ps4 {

// Owns a dedicated KMS connection. Use one display thread and keep this
// object, the mapper, and the caller's slot storage alive until close succeeds.
class ComposerDisplay {
public:
    ComposerDisplay() = default;
    ComposerDisplay(const ComposerDisplay &) = delete;
    ComposerDisplay &operator=(const ComposerDisplay &) = delete;

    int open(const char *node, uint32_t width, uint32_t height, const AIMapper &mapper,
             ps4_client_target *slots, int32_t count, int32_t configId, int32_t configGroup);
    // Call after stopping the event reader. Retry on mapper cleanup failure.
    int close();
    int prepare(const aidl::android::hardware::graphics::composer3::ClientTarget &target,
                PreparedTarget &prepared);
    int present(PreparedTarget &prepared, uint64_t cookie, int &cleanupError);
    int dispatch(int &cleanupError);

    ps4_hdmi output = {};
    drm_mode_modeinfo mode = {};
    ps4_target_cache cache = {};
    aidl::android::hardware::graphics::composer3::DisplayConfiguration config;

private:
    ndk::ScopedFileDescriptor fd_;
};

}
