#include "composer_client.h"
#include <aidl/android/hardware/graphics/composer3/BnComposer.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <chrono>
#include <condition_variable>

namespace ps4 {
class Composer final : public c::BnComposer {
public:
    ndk::ScopedAStatus createClient(std::shared_ptr<c::IComposerClient> *result) override {
        std::lock_guard create(createMutex_);
        {
            // The previous client's strong references can drop (Binder death
            // of SurfaceFlinger) before its destructor has closed the DRM
            // master fd. Wait for that teardown instead of failing, which
            // would make SurfaceFlinger abort.
            std::unique_lock lock(lifetime_->mutex);
            if (!lifetime_->closed.wait_for(lock, kTeardownTimeout,
                                            [&] { return !lifetime_->active; }))
                return ndk::ScopedAStatus::fromServiceSpecificError(c::IComposer::EX_NO_RESOURCES);
            lifetime_->active = true;
        }
        auto client = ndk::SharedRefBase::make<ComposerClient>([lifetime = lifetime_] {
            std::lock_guard lock(lifetime->mutex);
            lifetime->active = false;
            lifetime->closed.notify_all();
        });
        // On failure the client is destroyed here and clears active.
        if (client->initialize())
            return ndk::ScopedAStatus::fromServiceSpecificError(c::IComposer::EX_NO_RESOURCES);
        *result = client;
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus getCapabilities(std::vector<c::Capability> *result) override {
        result->clear();
        return ndk::ScopedAStatus::ok();
    }

private:
    // Set from client construction until its destructor has released the
    // DRM master, hotplug socket and mapper.
    struct Lifetime {
        std::mutex mutex;
        std::condition_variable closed;
        bool active = false;
    };
    static constexpr std::chrono::seconds kTeardownTimeout{3};
    std::mutex createMutex_;
    std::shared_ptr<Lifetime> lifetime_ = std::make_shared<Lifetime>();
};
}

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(4);
    // Without a started pool only the main thread serves Binder. A
    // createClient waiting for the previous client's teardown would then
    // block the thread that must process the release and run the destructor.
    ABinderProcess_startThreadPool();
    auto service = ndk::SharedRefBase::make<ps4::Composer>();
    const std::string instance = std::string(ps4::c::IComposer::descriptor) + "/default";
    if (AServiceManager_addService(service->asBinder().get(), instance.c_str()) != STATUS_OK)
        return 1;
    ABinderProcess_joinThreadPool();
    return 1;
}
