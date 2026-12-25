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

    // BatteryManager.getIntProperty(BATTERY_PROPERTY_CAPACITY) reaches this
    // method directly and skips UpdateHealthInfo. With no battery the kernel
    // exposes no capacity node, so the default implementation reports 0 and
    // setup shows a low-battery warning on every boot. Report the same level
    // as getHealthInfo.
    ndk::ScopedAStatus getCapacity(int32_t* out) override {
        HealthInfo info;
        if (getHealthInfo(&info).isOk() && info.chargerAcOnline && !info.batteryPresent) {
            *out = info.batteryLevel;
            return ndk::ScopedAStatus::ok();
        }
        return Health::getCapacity(out);
    }
};

int main() {
    auto config = std::make_unique<healthd_config>();
    android::hardware::health::InitHealthdConfig(config.get());
    auto service = ndk::SharedRefBase::make<ConsoleHealth>("default", std::move(config));
    return std::make_shared<HalHealthLoop>(service, service)->StartLoop();
}
