#pragma once
#include "client_target.h"
#include <aidl/android/hardware/graphics/composer3/Buffer.h>

namespace ps4 {
struct PreparedTarget {
    uint32_t framebuffer = 0;
    ndk::ScopedFileDescriptor acquire;
};

// Consume before replacing this slot. Only the acquire fence is owned here.
int prepareTarget(ps4_target_cache &cache,
                  const aidl::android::hardware::graphics::composer3::Buffer &command,
                  PreparedTarget &out);
}
