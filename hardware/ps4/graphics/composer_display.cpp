#include "composer_display.h"
#include "hotplug.h"
#include "present_fence.h"
#include <aidl/android/hardware/graphics/composer3/IComposerClient.h>
#include <cerrno>
#include <chrono>
#include <poll.h>
#include <unistd.h>

namespace ps4 {
namespace {
// Discovery results that can change without a new uevent: connector status
// "unknown", modes or encoders not yet published, an encoder mid-rebind.
bool transientDiscovery(int status) {
    return status == -EAGAIN || status == -ENODATA || status == -EBUSY || status == -EINTR;
}
}

int ComposerDisplay::open(const char *node, uint32_t width, uint32_t height,
                          const AIMapper &mapper, ps4_client_target *slots, int32_t count,
                          int32_t configId, int32_t configGroup) {
    if (fd_.get() >= 0 || cache.slots)
        return -EBUSY;
    if (!node || !*node || !slots || count <= 0 || (!width != !height) ||
        configId < 0 || configGroup < 0)
        return -EINVAL;
    for (int32_t i = 0; i < count; ++i)
        if (slots[i].buffer || slots[i].framebuffer)
            return -EBUSY;

    ps4_hdmi discovered = {};
    drm_mode_modeinfo timing = {};
    int fd = ps4_open_kms(node);
    if (fd < 0)
        return fd;
    ndk::ScopedFileDescriptor candidate(fd);
    int status = ps4_discover_hdmi(fd, width, height, &discovered, &timing);
    if (!status) {
        status = describeMode(timing, configId, configGroup, config);
        if (status)
            return status;
    } else if (status != -ENODEV && !transientDiscovery(status)) {
        return status;
    }

    reprobe_ = transientDiscovery(status);
    initialWidth_ = width;
    initialHeight_ = height;
    initialConfigId_ = configId;
    initialConfigGroup_ = configGroup;
    std::string path(node);
    card_ = path.substr(path.find_last_of('/') + 1);
    connected_ = discovered.connector != 0;
    modeChanged_ = false;
    powered_ = true;
    fd_ = std::move(candidate);
    output = discovered;
    mode = timing;
    cache.mapper = &mapper;
    cache.display = &output.display;
    cache.kms_fd = fd_.get();
    cache.count = count;
    slotCapacity_ = count;
    cache.slots = slots;
    cache.connection_error = 0;
    return 0;
}

int ComposerDisplay::setPowerMode(
        aidl::android::hardware::graphics::composer3::PowerMode power) {
    using aidl::android::hardware::graphics::composer3::PowerMode;
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if (cache.event_error)
        return cache.event_error;
    if (power == PowerMode::ON) {
        powered_ = true;
        return 0;
    }
    if (power != PowerMode::OFF)
        return -EOPNOTSUPP;
    if (!powered_)
        return 0;

    int drainCleanup = 0;
    int drainStatus = drainPendingFlip(1000, drainCleanup);
    if (drainStatus)
        return drainStatus;

    const uint32_t connector = output.connector;
    const uint32_t crtc = output.display.crtc;
    const uint64_t cookie = output.display.last_cookie;
    const int synchronous = output.synchronous;
    uint32_t retired = 0;
    int status = ps4_disable_hdmi(&output, fd_.get(), &retired);
    if (status)
        return status;
    output.connector = connector;
    output.display.crtc = crtc;
    output.display.last_cookie = cookie;
    output.synchronous = synchronous;
    powered_ = false;
    invalidateValidation();
    return 0;
}

int ComposerDisplay::close() {
    if (fd_.get() >= 0 && cache.event_error)
        return cache.event_error;
    if (fd_.get() >= 0 && output.connector) {
        int drainCleanup = 0;
        int drainStatus = drainPendingFlip(1000, drainCleanup);
        if (drainStatus)
            return drainStatus;
        uint32_t retired = 0;
        int status = ps4_disable_hdmi(&output, fd_.get(), &retired);
        if (status)
            return status;
    }
    return abandon();
}

int ComposerDisplay::abandon() {
    if (!cache.slots)
        return 0;
    fd_.set(-1);
    int status = ps4_clear_closed_targets(&cache);
    if (status)
        return status;
    const uint64_t sequence = cache.command_sequence;
    cache = {};
    slotCapacity_ = 0;
    connected_ = false;
    reprobe_ = false;
    card_.clear();
    cache.command_sequence = sequence;
    invalidateValidation();
    output = {};
    mode = {};
    config = {};
    return 0;
}

int ComposerDisplay::prepare(
        const aidl::android::hardware::graphics::composer3::ClientTarget &target,
        PreparedTarget &prepared) {
    using aidl::android::hardware::graphics::common::Dataspace;
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if ((target.dataspace != Dataspace::UNKNOWN && target.dataspace != Dataspace::SRGB) ||
        target.hdrSdrRatio != 1.0f)
        return -EOPNOTSUPP;
    // Legacy scanout displays the complete client target.
    return prepareTarget(cache, target.buffer, prepared);
}

int ComposerDisplay::setClientTargetSlotCount(int32_t count) {
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if (cache.event_error)
        return cache.event_error;
    if (cache.connection_error)
        return cache.connection_error;
    if (count < 0 || count > slotCapacity_)
        return -EINVAL;

    for (int32_t i = count; i < cache.count; ++i) {
        const uint32_t fb = cache.slots[i].framebuffer;
        if (fb && (fb == output.display.current || fb == output.display.pending))
            return -EBUSY;
    }
    // Retire from the end so a cleanup error only affects the removed suffix.
    while (cache.count > count) {
        int status = ps4_release_client_target(&cache.slots[cache.count - 1]);
        if (status)
            return status;
        --cache.count;
    }
    cache.count = count;
    return 0;
}

int ComposerDisplay::stageClientTarget(
        int64_t displayId,
        const aidl::android::hardware::graphics::composer3::DisplayCommand &command,
        PreparedTarget &prepared) {
    if (fd_.get() < 0 || !connected_ || command.display != displayId)
        return -ENODEV;
    if (!command.clientTarget)
        return 0;
    int status = prepare(*command.clientTarget, prepared);
    return status ? status : 1;
}

int ComposerDisplay::stageClientTargetCommand(
        int64_t displayId, int32_t commandIndex,
        const aidl::android::hardware::graphics::composer3::DisplayCommand &command,
        PreparedTarget &prepared,
        std::vector<aidl::android::hardware::graphics::composer3::CommandResultPayload> &results) {
    using namespace aidl::android::hardware::graphics::composer3;
    if (commandIndex < 0)
        return -EINVAL;
    const int status = stageClientTarget(displayId, command, prepared);
    if (status >= 0)
        return status;

    int32_t code = IComposerClient::EX_NO_RESOURCES;
    if (command.display != displayId || fd_.get() < 0 || !connected_)
        code = IComposerClient::EX_BAD_DISPLAY;
    else if (status == -EINVAL || status == -ENOENT)
        code = IComposerClient::EX_BAD_PARAMETER;
    else if (status == -EOPNOTSUPP)
        code = IComposerClient::EX_UNSUPPORTED;
    results.push_back(CommandResultPayload::make<CommandResultPayload::Tag::error>(
            CommandError{.commandIndex = commandIndex, .errorCode = code}));
    return status;
}

int ComposerDisplay::appendClientTargetProperty(
        int64_t displayId,
        std::vector<aidl::android::hardware::graphics::composer3::CommandResultPayload> &results) const {
    using namespace aidl::android::hardware::graphics::composer3;
    using aidl::android::hardware::graphics::common::Dataspace;
    using aidl::android::hardware::graphics::common::PixelFormat;
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if (cache.event_error)
        return cache.event_error;
    if (cache.connection_error)
        return cache.connection_error;
    ClientTargetPropertyWithBrightness property;
    property.display = displayId;
    // RenderEngine draws with Skia's GL backend, which can only wrap RGBA-ordered
    // AHardwareBuffer formats; it aborts SurfaceFlinger on BGRA_8888 ("Failed to
    // create a valid texture ... format:5"). The client target therefore stays
    // RGBA_8888. The legacy DCE8 scanout plane takes only ARGB8888/XRGB8888, so
    // getting this buffer onto the screen needs a conversion on the scanout side.
    property.clientTargetProperty.pixelFormat = PixelFormat::RGBA_8888;
    property.clientTargetProperty.dataspace = Dataspace::SRGB;
    property.brightness = 1.0f;
    property.dimmingStage = DimmingStage::LINEAR;
    results.push_back(CommandResultPayload::make<CommandResultPayload::Tag::clientTargetProperty>(
            std::move(property)));
    return 0;
}

int ComposerDisplay::validateClientComposition(
        int64_t displayId,
        std::span<const aidl::android::hardware::graphics::composer3::ChangedCompositionLayer> layers,
        std::vector<aidl::android::hardware::graphics::composer3::CommandResultPayload> &results) {
    invalidateValidation();
    using namespace aidl::android::hardware::graphics::composer3;
    ChangedCompositionTypes changes;
    changes.display = displayId;
    for (const auto &layer : layers) {
        switch (layer.composition) {
        case Composition::CLIENT:
            break;
        case Composition::DEVICE:
        case Composition::SOLID_COLOR:
        case Composition::CURSOR:
        case Composition::REFRESH_RATE_INDICATOR:
            changes.layers.push_back({.layer = layer.layer, .composition = Composition::CLIENT});
            break;
        case Composition::SIDEBAND:
        case Composition::DISPLAY_DECORATION:
            return -EOPNOTSUPP;
        default:
            return -EINVAL;
        }
    }
    int status = appendClientTargetProperty(displayId, results);
    if (status)
        return status;
    validation_ = changes.layers.empty() ? Validation::Accepted : Validation::PendingAcceptance;
    if (!changes.layers.empty())
        results.push_back(CommandResultPayload::make<CommandResultPayload::Tag::changedCompositionTypes>(
                std::move(changes)));
    return 0;
}

void ComposerDisplay::invalidateValidation() {
    validation_ = Validation::Required;
}

int ComposerDisplay::drainPendingFlip(int timeoutMs, int &cleanupError) {
    cleanupError = 0;
    if (!output.display.pending)
        return 0;
    if (timeoutMs <= 0 || cache.kms_fd < 0)
        return -EINVAL;
    int status = waitForTarget(cache, output, output.display.last_cookie, timeoutMs, cleanupError);
    return status < 0 ? status : 0;
}

int ComposerDisplay::waitForNextVsync(int timeoutMs, int &cleanupError) {
    using namespace std::chrono;
    if (timeoutMs <= 0 || cache.kms_fd < 0)
        return -EINVAL;
    const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    auto remaining = [&]() {
        const auto ms = ceil<milliseconds>(deadline - steady_clock::now()).count();
        return ms > 0 ? static_cast<int>(ms) : 0;
    };
    auto drainVsync = [&]() {
        while (output.display.vsync_pending) {
            const int ms = remaining();
            if (!ms)
                return -ETIMEDOUT;
            pollfd event = {cache.kms_fd, POLLIN, 0};
            const int ready = poll(&event, 1, ms);
            if (ready < 0) {
                if (errno == EINTR)
                    continue;
                return -errno;
            }
            if (!ready)
                return -ETIMEDOUT;
            int cleanup = 0;
            const int result = dispatch(cleanup);
            if (cleanup)
                cleanupError = cleanup;
            if (result < 0 && result != -EAGAIN && result != -EINTR)
                return result;
        }
        return 0;
    };

    int status = drainVsync();
    if (status)
        return status;
    const int64_t saved = takeVsyncTimestamp(output.display);
    if (vsyncCookie_ == UINT64_MAX) {
        output.display.vsync_timestamp_ns = saved;
        return -EOVERFLOW;
    }
    status = ps4_arm_vsync(&output.display, cache.kms_fd, ++vsyncCookie_);
    if (!status) {
        status = drainVsync();
        if (status)
            ps4_cancel_vsync(&output.display);
        else if (!output.display.vsync_timestamp_ns)
            status = -EIO;
    }
    const int64_t observed = takeVsyncTimestamp(output.display);
    output.display.vsync_timestamp_ns = observed ? observed : saved;
    return status;
}

int ComposerDisplay::acceptDisplayChanges() {
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if (validation_ == Validation::Required)
        return -EPIPE;
    validation_ = Validation::Accepted;
    return 0;
}

int ComposerDisplay::present(PreparedTarget &prepared, uint64_t cookie, int &cleanupError) {
    cleanupError = 0;
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if (cache.event_error)
        return cache.event_error;
    if (!powered_)
        return -EAGAIN;
    if (validation_ != Validation::Accepted)
        return -EPIPE;
    const int status = presentTarget(prepared, cache, output, mode, modeChanged_, cookie,
                                     cleanupError);
    if (status >= 0)
        modeChanged_ = false;
    return status;
}

int ComposerDisplay::presentWithFence(PreparedTarget &prepared, uint64_t cookie, int timeoutMs,
                                       ndk::ScopedFileDescriptor &fence, int &cleanupError) {
    using namespace std::chrono;
    cleanupError = 0;
    if (timeoutMs <= 0 || cache.kms_fd < 0)
        return -EINVAL;
    const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    auto remaining = [&]() {
        auto ms = ceil<milliseconds>(deadline - steady_clock::now()).count();
        return ms > 0 ? static_cast<int>(ms) : 0;
    };
    // Composer3 keeps the client target until a new one is set. SurfaceFlinger
    // presents without setClientTarget when it rendered nothing new, for
    // example on the transition to zero layers. Keep the scanned-out frame.
    const bool retained = !prepared.owner && prepared.slot < 0 && !prepared.framebuffer;
    if (retained) {
        if (fd_.get() < 0 || !connected_)
            return -ENODEV;
        if (cache.event_error)
            return cache.event_error;
        if (!powered_)
            return -EAGAIN;
        if (validation_ != Validation::Accepted)
            return -EPIPE;
        if (!output.display.current || modeChanged_)
            return -EINVAL;
    }
    if (output.display.pending) {
        int ms = remaining();
        int status = ms ? drainPendingFlip(ms, cleanupError) : -ETIMEDOUT;
        if (status < 0)
            return status;
    }
    // Check sync-file export before committing a frame to the display.
    int exported = ps4_completed_present_fence(cache.kms_fd);
    if (exported < 0)
        return exported;
    ::close(exported);
    // Composer3's Buffer.fence marks when the client target is safe to read.
    // Wait before calling the deliberately nonblocking KMS path, using the
    // same deadline as flip/vblank completion so the whole present stays
    // bounded by timeoutMs.
    if (!retained && prepared.acquire.get() >= 0) {
        pollfd acquire = {prepared.acquire.get(), POLLIN, 0};
        for (;;) {
            const int ms = remaining();
            if (!ms)
                return -ETIMEDOUT;
            acquire.revents = 0;
            const int ready = poll(&acquire, 1, ms);
            if (ready < 0) {
                if (errno == EINTR)
                    continue;
                return -errno;
            }
            if (!ready)
                return -ETIMEDOUT;
            if (acquire.revents & POLLNVAL)
                return -EBADF;
            if (acquire.revents & POLLERR)
                return -EIO;
            if (acquire.revents & POLLHUP)
                return -EIO;
            if (acquire.revents & POLLIN)
                break;
            if (acquire.revents)
                return -EIO;
        }
    }
    // The scanout plane cannot take the RGBA client target directly, so the
    // frame about to be flipped is copied into its scanout buffer first.
    if (!retained && prepared.framebuffer) {
        const int converted = ps4_convert_target(&cache, prepared.framebuffer);
        if (converted < 0)
            return converted;
    }
    // A retained frame has no flip event. Observe a vblank like SETCRTC.
    int status = retained ? 1 : present(prepared, cookie, cleanupError);
    if (status < 0)
        return status;
    if (!status) {
        int waitCleanup = 0;
        int ms = remaining();
        status = ms ? waitForTarget(cache, output, cookie, ms, waitCleanup) : -ETIMEDOUT;
        if (waitCleanup)
            cleanupError = waitCleanup;
        if (status < 0)
            return status;
    } else {
        // SETCRTC has no flip event. Wait a subsequent vblank before returning
        // the fence, preserving any service-owned VSync sample.
        const int ms = remaining();
        status = ms ? waitForNextVsync(ms, cleanupError) : -ETIMEDOUT;
        if (status)
            return status;
    }
    // Create the returned fence after observing scanout completion so its
    // signal timestamp cannot precede the frame.
    exported = ps4_completed_present_fence(cache.kms_fd);
    if (exported < 0)
        return exported;
    fence.set(exported);
    return 0;
}

int ComposerDisplay::dispatch(int &cleanupError) {
    return dispatchTarget(cache, output, cleanupError);
}

int ComposerDisplay::probeConnection() const {
    if (fd_.get() < 0)
        return -ENODEV;
    return output.connector ? ps4_probe_connection(fd_.get(), output.connector) : 0;
}

int ComposerDisplay::dispatchHotplug(int hotplugFd, bool &connected, bool *probed) {
    if (probed)
        *probed = false;
    if (fd_.get() < 0)
        return -ENODEV;
    int status = ps4_read_hotplug(hotplugFd, card_.c_str());
    if (status != 1 && status != -ENOBUFS)
        return status;
    if (probed)
        *probed = true;
    return reprobe(connected);
}

int ComposerDisplay::reprobe(bool &connected) {
    if (fd_.get() < 0)
        return -ENODEV;
    const int status = probeOutput(connected);
    // The datagram is already consumed. Keep transient failures pending so
    // the owner can retry without waiting for another uevent.
    reprobe_ = transientDiscovery(status);
    return status;
}

int ComposerDisplay::probeOutput(bool &connected) {
    int status;
    if (!output.connector) {
        ps4_hdmi discovered = {};
        drm_mode_modeinfo timing = {};
        status = ps4_discover_hdmi(fd_.get(), initialWidth_, initialHeight_, &discovered, &timing);
        if (status == -ENODEV)
            return 0;
        if (status)
            return status;
        status = describeMode(timing, initialConfigId_, initialConfigGroup_, config);
        if (status)
            return status;
        output = discovered;
        mode = timing;
        modeChanged_ = true;
        connected = connected_ = true;
        return 1;
    }
    status = probeConnection();
    if (status < 0)
        return status;
    invalidateValidation();
    bool next = status != 0;
    if (next == connected_)
        return 0;
    if (next) {
        ps4_hdmi discovered = {};
        drm_mode_modeinfo timing = {};
        status = ps4_discover_hdmi(fd_.get(), initialWidth_, initialHeight_, &discovered, &timing);
        // The connector reported a sink but discovery saw none: the two
        // snapshots raced a topology change.
        if (status == -ENODEV)
            return -EAGAIN;
        if (status)
            return status;
        if (discovered.connector != output.connector || discovered.display.crtc != output.display.crtc)
            return -EXDEV;
        status = describeMode(timing, initialConfigId_, initialConfigGroup_, config);
        if (status)
            return status;
        mode = timing;
        modeChanged_ = true;
    }
    connected_ = next;
    if (!connected_)
        ps4_cancel_vsync(&output.display);
    connected = connected_;
    return 1;
}

int ComposerDisplay::refreshMode(uint32_t width, uint32_t height,
                                 int32_t configId, int32_t configGroup) {
    if (fd_.get() < 0 || !connected_)
        return -ENODEV;
    if (cache.event_error)
        return cache.event_error;
    if (output.display.pending)
        return -EBUSY;

    ps4_hdmi discovered = {};
    drm_mode_modeinfo timing = {};
    int status = ps4_discover_hdmi(fd_.get(), width, height, &discovered, &timing);
    if (status)
        return status;
    if (discovered.connector != output.connector || discovered.display.crtc != output.display.crtc)
        return -EXDEV;
    status = describeMode(timing, configId, configGroup, config);
    if (status)
        return status;

    mode = timing;
    modeChanged_ = true;
    invalidateValidation();
    return 0;
}

int ComposerDisplay::flipTimestamp(uint64_t cookie, int64_t &timestampNs) const {
    if (fd_.get() < 0)
        return -ENODEV;
    if (cache.event_error)
        return cache.event_error;
    if (!cookie || cookie != output.display.completed_flip_cookie ||
        !output.display.completed_flip_timestamp_ns)
        return -ENODATA;
    timestampNs = output.display.completed_flip_timestamp_ns;
    return 0;
}

int ComposerDisplay::serviceVsync(bool enabled, int64_t &timestampNs) {
    timestampNs = 0;
    if (fd_.get() < 0)
        return -ENODEV;
    if (!enabled || !powered_ || !connected_) {
        ps4_cancel_vsync(&output.display);
        return 0;
    }
    if (cache.event_error)
        return cache.event_error;
    timestampNs = takeVsyncTimestamp(output.display);
    if (output.display.vsync_pending)
        return 0;
    if (!output.display.current)
        return -EAGAIN;
    if (vsyncCookie_ == UINT64_MAX)
        return -EOVERFLOW;
    return ps4_arm_vsync(&output.display, fd_.get(), ++vsyncCookie_);
}

}
