#include "composer_client.h"
#include <aidl/android/hardware/graphics/composer3/BnComposer.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

namespace ps4 {
class Composer final : public c::BnComposer {
public:
    ndk::ScopedAStatus createClient(std::shared_ptr<c::IComposerClient> *result) override {
        std::lock_guard lock(mutex_);
        if (!client_.expired())
            return ndk::ScopedAStatus::fromServiceSpecificError(c::IComposer::EX_NO_RESOURCES);
        auto client = ndk::SharedRefBase::make<ComposerClient>();
        if (client->initialize())
            return ndk::ScopedAStatus::fromServiceSpecificError(c::IComposer::EX_NO_RESOURCES);
        *result = client;
        client_ = client;
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus getCapabilities(std::vector<c::Capability> *result) override {
        result->clear();
        return ndk::ScopedAStatus::ok();
    }

private:
    std::mutex mutex_;
    std::weak_ptr<ComposerClient> client_;
};
}

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(4);
    auto service = ndk::SharedRefBase::make<ps4::Composer>();
    const std::string instance = std::string(ps4::c::IComposer::descriptor) + "/default";
    if (AServiceManager_addService(service->asBinder().get(), instance.c_str()) != STATUS_OK)
        return 1;
    ABinderProcess_joinThreadPool();
    return 1;
}
