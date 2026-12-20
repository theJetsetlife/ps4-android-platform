#include <android/binder_interface_utils.h>
#include <health-impl/Health.h>
#include <health/utils.h>

using aidl::android::hardware::health::HalHealthLoop;
using aidl::android::hardware::health::Health;
using aidl::android::hardware::health::HealthInfo;

class ConsoleHealth final : public Health {
  public:
    using Health::Health;

    void UpdateHealthInfo(HealthInfo* info) override {
        // Ruby gates setup on the numeric level even when no battery exists.
        // Keep the kernel's presence, charger state and status intact.
        if (info->chargerAcOnline && !info->batteryPresent) {
            info->batteryLevel = 100;
        }
    }
};

int main() {
    auto config = std::make_unique<healthd_config>();
    android::hardware::health::InitHealthdConfig(config.get());
    auto service = ndk::SharedRefBase::make<ConsoleHealth>("default", std::move(config));
    return std::make_shared<HalHealthLoop>(service, service)->StartLoop();
}
