#include "composer_target.h"
#include <cerrno>

namespace ps4 {
int deliverVsync(ps4_display &display,
                 aidl::android::hardware::graphics::composer3::IComposerCallback &callback,
                 int64_t displayId, int32_t periodNs) {
    if (periodNs <= 0)
        return -EINVAL;
    const int64_t timestamp = std::exchange(display.vsync_timestamp_ns, 0);
    if (!timestamp)
        return 0;
    return callback.onVsync(displayId, timestamp, periodNs).isOk() ? 1 : -EIO;
}
}
