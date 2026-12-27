#pragma once
#include "composer_target.h"
#include <drm_mode.h>
#include <cstdint>
#include <span>
#include <string>
#include <aidl/android/hardware/graphics/composer3/ClientTarget.h>
#include <aidl/android/hardware/graphics/composer3/DisplayCommand.h>
#include <aidl/android/hardware/graphics/composer3/PowerMode.h>
#include <aidl/android/hardware/graphics/composer3/CommandResultPayload.h>

namespace ps4 {

// Owns a dedicated KMS connection. Use one display thread and keep this
// object, the mapper, and the caller's slot storage alive until close succeeds.
class ComposerDisplay {
public:
    ComposerDisplay() = default;
    ComposerDisplay(const ComposerDisplay &) = delete;
    ComposerDisplay &operator=(const ComposerDisplay &) = delete;

    // A valid KMS card can open with no connected HDMI sink. Transient
    // discovery errors (-EAGAIN, -ENODATA, -EBUSY, -EINTR) also open headless
    // and set reprobePending(); the owner must then call reprobe().
    int open(const char *node, uint32_t width, uint32_t height, const AIMapper &mapper,
             ps4_client_target *slots, int32_t count, int32_t configId, int32_t configGroup);
    // Drain flips and stop the event reader before closing normally.
    int close();
    // OFF disables scanout. ON allows the next validated frame to modeset.
    int setPowerMode(aidl::android::hardware::graphics::composer3::PowerMode power);
    // Resize the active range within the storage supplied to open().
    // Shrinking past a live framebuffer returns -EBUSY.
    int setClientTargetSlotCount(int32_t count);
    // Recovery for a lost event or broken CRTC. Stop the reader first and
    // ensure no other descriptors share this DRM file description.
    int abandon();
    int prepare(const aidl::android::hardware::graphics::composer3::ClientTarget &target,
                PreparedTarget &prepared);
    // Apply the client-target portion of a validated command. Other fields
    // belong to the service. Return 1 if staged, 0 if absent, or negative errno.
    int stageClientTarget(int64_t displayId,
                          const aidl::android::hardware::graphics::composer3::DisplayCommand &command,
                          PreparedTarget &prepared);
    // Append a Composer3 command error on failure. Return the staging status.
    int stageClientTargetCommand(int64_t displayId, int32_t commandIndex,
        const aidl::android::hardware::graphics::composer3::DisplayCommand &command,
        PreparedTarget &prepared,
        std::vector<aidl::android::hardware::graphics::composer3::CommandResultPayload> &results);
    // Append the client-target property after successful SDR validation.
    int appendClientTargetProperty(int64_t displayId,
        std::vector<aidl::android::hardware::graphics::composer3::CommandResultPayload> &results) const;
    // Validate the composition types tracked by the service for this display.
    int validateClientComposition(int64_t displayId,
        std::span<const aidl::android::hardware::graphics::composer3::ChangedCompositionLayer> layers,
        std::vector<aidl::android::hardware::graphics::composer3::CommandResultPayload> &results);
    // Call when layer state changes in a way that requires revalidation.
    void invalidateValidation();
    bool isValidated() const { return validation_ == Validation::Accepted; }
    // Wait for any in-flight asynchronous page flip to complete.
    int drainPendingFlip(int timeoutMs, int &cleanupError);
    // The service must retain and apply the composition changes it returned.
    int acceptDisplayChanges();
    int present(PreparedTarget &prepared, uint64_t cookie, int &cleanupError);
    // Submit and wait for scanout before returning a signaled sync_file.
    // On timeout the frame may already be submitted. Keep dispatching events
    // and do not resubmit that frame. The output is unchanged on failure.
    // An empty target (nothing staged since the last successful present)
    // keeps the framebuffer already on screen: after validation it waits for
    // the next vblank and returns a fence without a flip. It returns -EINVAL
    // when nothing is scanned out or a modeset is pending. Blocks for up to
    // timeoutMs on the caller's thread; the caller's locks stay held.
    int presentWithFence(PreparedTarget &prepared, uint64_t cookie, int timeoutMs,
                         ndk::ScopedFileDescriptor &fence, int &cleanupError);
    int dispatch(int &cleanupError);
    int probeConnection() const;
    // Consume one hotplug datagram from a service-owned listener. Return 1
    // when connected changes, 0 for no transition, or negative errno.
    // A transient probe error sets reprobePending(). When probed is given, it
    // reports whether the datagram caused a probe; unrelated uevents do not.
    int dispatchHotplug(int hotplugFd, bool &connected, bool *probed = nullptr);
    // Repeat the probe without a datagram, with the same results as
    // dispatchHotplug. Use it on a timer while reprobePending() is true.
    int reprobe(bool &connected);
    // The last open or probe ended on a transient discovery error.
    bool reprobePending() const { return reprobe_; }
    // Reprobe timing on the existing route. A different route requires reopen.
    int refreshMode(uint32_t width, uint32_t height, int32_t configId, int32_t configGroup);
    // Read the last completed asynchronous flip timestamp for this cookie.
    int flipTimestamp(uint64_t cookie, int64_t &timestampNs) const;
    // Service the subscription on the display thread after dispatch or enable.
    // A completed timestamp remains available even if rearming fails.
    int serviceVsync(bool enabled, int64_t &timestampNs);

    ps4_hdmi output = {};
    drm_mode_modeinfo mode = {};
    ps4_target_cache cache = {};
    aidl::android::hardware::graphics::composer3::DisplayConfiguration config;

private:
    enum class Validation { Required, PendingAcceptance, Accepted };
    int waitForNextVsync(int timeoutMs, int &cleanupError);
    int probeOutput(bool &connected);
    Validation validation_ = Validation::Required;
    ndk::ScopedFileDescriptor fd_;
    uint64_t vsyncCookie_ = 0;
    bool powered_ = true;
    bool connected_ = false;
    bool modeChanged_ = false;
    bool reprobe_ = false;
    std::string card_;
    uint32_t initialWidth_ = 0, initialHeight_ = 0;
    int32_t initialConfigId_ = 0, initialConfigGroup_ = 0;
    int32_t slotCapacity_ = 0;
};

}
