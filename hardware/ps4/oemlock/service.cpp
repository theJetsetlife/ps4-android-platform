// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "android.hardware.oemlock-service.ps4"

#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include "OemLock.h"

using aidl::android::hardware::oemlock::Ps4OemLock;

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto oemlock = ndk::SharedRefBase::make<Ps4OemLock>();

    const std::string instance = std::string() + Ps4OemLock::descriptor + "/default";
    binder_status_t status =
            AServiceManager_addService(oemlock->asBinder().get(), instance.c_str());
    CHECK_EQ(status, STATUS_OK);

    ABinderProcess_joinThreadPool();
    return -1;
}
