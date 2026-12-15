#include "composer_target.h"
#include <aidlcommonsupport/NativeHandle.h>
#include <cerrno>
#include <fcntl.h>
#include <memory>

namespace ps4 {
int prepareTarget(ps4_target_cache &cache,
                  const aidl::android::hardware::graphics::composer3::Buffer &command,
                  PreparedTarget &out) {
    if (command.slot < 0 || command.slot >= cache.count)
        return -EINVAL;
    PreparedTarget next;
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
    if (!status)
        out = std::move(next);
    return status;
}
}
