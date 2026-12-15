#include "composer_target.h"
#include <cerrno>

namespace ps4 {
int deliverVsync(int64_t timestampNs,
                 aidl::android::hardware::graphics::composer3::IComposerCallback &callback,
                 int64_t displayId, int32_t periodNs) {
    if (timestampNs <= 0 || periodNs <= 0)
        return -EINVAL;
    return callback.onVsync(displayId, timestampNs, periodNs).isOk() ? 0 : -EIO;
}

int deliverHotplug(aidl::android::hardware::graphics::composer3::IComposerCallback &callback,
                   int64_t displayId, bool connected) {
    using aidl::android::hardware::graphics::common::DisplayHotplugEvent;
    const auto event = connected ? DisplayHotplugEvent::CONNECTED : DisplayHotplugEvent::DISCONNECTED;
    return callback.onHotplugEvent(displayId, event).isOk() ? 0 : -EIO;
}

}
