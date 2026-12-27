#pragma once
#include "client_target.h"
#include <utility>
#include <aidl/android/hardware/graphics/composer3/Buffer.h>
#include <aidl/android/hardware/graphics/composer3/DisplayConfiguration.h>
#include <aidl/android/hardware/graphics/composer3/IComposerCallback.h>

namespace ps4 {
// Describe the fixed SDR mode. IDs are assigned by the display service.
int describeMode(const drm_mode_modeinfo &mode, int32_t id, int32_t group,
                 aidl::android::hardware::graphics::composer3::DisplayConfiguration &out);

struct PreparedTarget {
    PreparedTarget() = default;
    PreparedTarget(PreparedTarget &&other) noexcept { *this = std::move(other); }
    PreparedTarget &operator=(PreparedTarget &&other) noexcept {
        if (this != &other) {
            owner = std::exchange(other.owner, nullptr);
            slot = std::exchange(other.slot, -1);
            framebuffer = std::exchange(other.framebuffer, 0);
            sequence = std::exchange(other.sequence, 0);
            acquire = std::move(other.acquire);
        }
        return *this;
    }

    const ps4_target_cache *owner = nullptr;
    int32_t slot = -1;
    uint32_t framebuffer = 0;
    uint64_t sequence = 0;
    ndk::ScopedFileDescriptor acquire;
};

// A successful command supersedes earlier preparations for the same slot.
int prepareTarget(ps4_target_cache &cache,
                  const aidl::android::hardware::graphics::composer3::Buffer &command,
                  PreparedTarget &out);

// Single display thread. Return 0 for queued, 1 for synchronous, or negative
// errno. A failed submission retains the fence for retry or explicit discard.
// Collection errors after a successful modeset are reported separately.
int presentTarget(PreparedTarget &target, ps4_target_cache &cache, ps4_hdmi &output,
                  const drm_mode_modeinfo &mode, bool modeChanged, uint64_t cookie,
                  int &cleanupError);

// Wait for a borrowed acquire-fence fd. The caller retains ownership on both
// timeout and error, so the same frame can safely be retried.
int waitForAcquireFence(int fenceFd, int timeoutMs);

// Consume one ready DRM batch. Return 1 on completion, 0 for unrelated events.
int dispatchTarget(ps4_target_cache &cache, ps4_hdmi &output, int &cleanupError);

// Take the pending sample under display ownership. Zero means none is ready.
int64_t takeVsyncTimestamp(ps4_display &display);

// Send a captured sample outside service locks.
int deliverVsync(int64_t timestampNs,
                 aidl::android::hardware::graphics::composer3::IComposerCallback &callback,
                 int64_t displayId, int32_t periodNs);

// Call outside display locks after probing and updating service state.
int deliverHotplug(aidl::android::hardware::graphics::composer3::IComposerCallback &callback,
                   int64_t displayId, bool connected);

// Optional synchronous path on the sole DRM reader. The waiting thread must
// be the only one touching the cache, output and KMS fd until it returns, so
// a caller that shares them keeps its lock held. Everything else that needs
// that lock then waits for up to timeoutMs. A timeout leaves both buffers
// owned by the display.
int waitForTarget(ps4_target_cache &cache, ps4_hdmi &output, uint64_t cookie,
                  int timeoutMs, int &cleanupError);
}
