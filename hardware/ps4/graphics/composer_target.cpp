#include "composer_target.h"
#include <aidlcommonsupport/NativeHandle.h>
#include <cerrno>
#include <chrono>
#include <drm_mode.h>
#include <poll.h>
#include <fcntl.h>
#include <memory>

namespace ps4 {
int describeMode(const drm_mode_modeinfo &mode, int32_t id, int32_t group,
                 aidl::android::hardware::graphics::composer3::DisplayConfiguration &out) {
    using namespace aidl::android::hardware::graphics::composer3;
    if (id < 0 || group < 0)
        return -EINVAL;
    DisplayConfiguration config;
    int status = ps4_vsync_period(&mode, &config.vsyncPeriod);
    if (status)
        return status;
    config.configId = id;
    config.configGroup = group;
    config.width = mode.hdisplay;
    config.height = mode.vdisplay;
    config.hdrOutputType = OutputType::SDR;
    out = std::move(config);
    return 0;
}

int prepareTarget(ps4_target_cache &cache,
                  const aidl::android::hardware::graphics::composer3::Buffer &command,
                  PreparedTarget &out) {
    if (command.slot < 0 || command.slot >= cache.count)
        return -EINVAL;
    if (cache.command_sequence == UINT64_MAX)
        return -EOVERFLOW;
    PreparedTarget next;
    next.owner = &cache;
    next.slot = command.slot;
    const int fence = command.fence.get();
    if (fence >= 0) {
        int copy = fcntl(fence, F_DUPFD_CLOEXEC, 0);
        if (copy < 0)
            return -errno;
        next.acquire.set(copy);
    }

    // makeFromAidl borrows the parcel's descriptors. Delete only its storage.
    std::unique_ptr<native_handle_t, decltype(&native_handle_delete)> raw(
            nullptr, native_handle_delete);
    if (command.handle) {
        const auto &handle = *command.handle;
        if (handle.fds.empty() || handle.fds.size() > NATIVE_HANDLE_MAX_FDS ||
            handle.ints.empty() || handle.ints.size() > NATIVE_HANDLE_MAX_INTS)
            return -EINVAL;
        for (const auto &fd : handle.fds)
            if (fd.get() < 0)
                return -EINVAL;
        raw.reset(android::makeFromAidl(handle));
        if (!raw)
            return -ENOMEM;
    }
    int status = ps4_resolve_target(&cache, command.slot, raw.get(), &next.framebuffer);
    if (!status) {
        next.sequence = ++cache.command_sequence;
        cache.slots[command.slot].command_sequence = next.sequence;
        out = std::move(next);
    }
    return status;
}

int presentTarget(PreparedTarget &target, ps4_target_cache &cache, ps4_hdmi &output,
                  const drm_mode_modeinfo &mode, bool modeChanged, uint64_t cookie,
                  int &cleanupError) {
    cleanupError = 0;
    if (cache.display != &output.display || target.owner != &cache || !cache.slots ||
        target.slot < 0 || target.slot >= cache.count || !target.framebuffer)
        return -EINVAL;
    if (cache.event_error)
        return cache.event_error;
    if (cache.connection_error)
        return cache.connection_error;
    if (cache.slots[target.slot].framebuffer != target.framebuffer ||
        cache.slots[target.slot].command_sequence != target.sequence)
        return -ESTALE;
    const auto &slot = cache.slots[target.slot];
    if (slot.width != mode.hdisplay || slot.height != mode.vdisplay)
        return -EINVAL;

    uint32_t retired = 0;
    int result = ps4_present_hdmi(&output, cache.kms_fd, &mode, modeChanged,
                                  target.framebuffer, target.acquire.get(), cookie, &retired);
    if (result >= 0) {
        target = {};
        if (result == 1)
            cleanupError = ps4_collect_targets(&cache);
    }
    return result;
}

int waitForAcquireFence(int fenceFd, int timeoutMs) {
    using namespace std::chrono;
    if (fenceFd < 0 || timeoutMs <= 0)
        return -EINVAL;
    const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    pollfd event = {fenceFd, POLLIN, 0};
    for (;;) {
        const auto remaining = ceil<milliseconds>(deadline - steady_clock::now());
        if (remaining.count() <= 0)
            return -ETIMEDOUT;
        int status = poll(&event, 1, static_cast<int>(remaining.count()));
        if (status < 0) {
            if (errno == EINTR)
                continue;
            return -errno;
        }
        if (!status)
            return -ETIMEDOUT;
        if (event.revents & (POLLERR | POLLHUP | POLLNVAL) || !(event.revents & POLLIN))
            return -EIO;
        return 0;
    }
}

int dispatchTarget(ps4_target_cache &cache, ps4_hdmi &output, int &cleanupError) {
    cleanupError = 0;
    if (cache.display != &output.display || cache.kms_fd < 0)
        return -EINVAL;
    if (cache.event_error)
        return cache.event_error;
    uint32_t retired = 0;
    int result = ps4_dispatch_flips(&output.display, cache.kms_fd, &retired);
    if (result == -EPROTO)
        cache.event_error = result;
    if (result == 1)
        cleanupError = ps4_collect_targets(&cache);
    return result;
}

int64_t takeVsyncTimestamp(ps4_display &display) {
    return std::exchange(display.vsync_timestamp_ns, 0);
}

int waitForTarget(ps4_target_cache &cache, ps4_hdmi &output, uint64_t cookie,
                  int timeoutMs, int &cleanupError) {
    using namespace std::chrono;
    cleanupError = 0;
    if (cache.display != &output.display || cache.kms_fd < 0 || timeoutMs <= 0)
        return -EINVAL;
    if (cache.event_error)
        return cache.event_error;
    if (!output.display.pending || cookie != output.display.last_cookie)
        return -ESTALE;

    const auto deadline = steady_clock::now() + milliseconds(timeoutMs);
    pollfd event = {cache.kms_fd, POLLIN, 0};
    for (;;) {
        const auto remaining = ceil<milliseconds>(deadline - steady_clock::now());
        if (remaining.count() <= 0)
            return -ETIMEDOUT;
        int status = poll(&event, 1, static_cast<int>(remaining.count()));
        if (status < 0) {
            if (errno == EINTR)
                continue;
            return -errno;
        }
        if (!status)
            return -ETIMEDOUT;
        status = dispatchTarget(cache, output, cleanupError);
        if (status == 0 || status == -EINTR || status == -EAGAIN)
            continue;
        return status;
    }
}
}
