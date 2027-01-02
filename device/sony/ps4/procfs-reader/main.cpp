// SPDX-License-Identifier: Apache-2.0
// Gives Task Manager the CPU time and the memory of the running processes.
// It needs both services: without the second one it closes with an error.
#define LOG_TAG "ps4-procfs-reader"

#include <android-base/file.h>
#include <android-base/logging.h>
#include <binder/IPCThreadState.h>
#include <binder/IServiceManager.h>
#include <binder/ProcessState.h>
#include <cutils/multiuser.h>
#include <private/android_filesystem_config.h>
#include <unistd.h>

#include "com/android/desktop/serviceability/BnDesktopServiceabilityService.h"
#include "com/google/android/desktop/procfs_reader/BnProcfsReader.h"
#include "proc_stat.h"

using android::IPCThreadState;
using android::ProcessState;
using android::binder::Status;
using com::android::desktop::serviceability::BnDesktopServiceabilityService;
using com::android::desktop::serviceability::ProcessMemoryUsageInfo;
using com::google::android::desktop::procfs_reader::BnProcfsReader;
using com::google::android::desktop::procfs_reader::ProcessCpuUsage;

namespace {

constexpr size_t kMaxPids = 32768;

// SELinux lets only system apps find the services. Check the caller as well.
Status checkRequest(const std::vector<int32_t>& pids) {
    if (multiuser_get_app_id(IPCThreadState::self()->getCallingUid()) != AID_SYSTEM)
        return Status::fromExceptionCode(Status::EX_SECURITY);
    if (pids.size() > kMaxPids) return Status::fromExceptionCode(Status::EX_ILLEGAL_ARGUMENT);
    return Status::ok();
}

bool readProc(int32_t pid, const char* file, std::string* text) {
    return pid > 0 &&
           android::base::ReadFileToString("/proc/" + std::to_string(pid) + "/" + file, text);
}

class ProcfsReader : public BnProcfsReader {
    Status getCpuUsageInfo(const std::vector<int32_t>& pids,
                           std::vector<ProcessCpuUsage>* out) override {
        if (Status status = checkRequest(pids); !status.isOk()) return status;
        out->clear();
        out->reserve(pids.size());
        for (int32_t pid : pids) {
            std::string stat;
            ProcessCpuUsage usage;
            if (!readProc(pid, "stat", &stat) ||
                !ps4::parseProcStat(stat, &usage.userModeTimeJiffies, &usage.kernelModeTimeJiffies))
                continue;
            usage.pid = pid;
            out->push_back(std::move(usage));
        }
        return Status::ok();
    }
};

class DesktopServiceability : public BnDesktopServiceabilityService {
    // Android's own PSS needs the right to inspect every process and takes
    // long for a list that is refreshed every few seconds. Private memory is
    // cheap to read.
    Status getProcessMemoryUsage(const std::vector<int32_t>& pids,
                                 std::vector<ProcessMemoryUsageInfo>* out) override {
        if (Status status = checkRequest(pids); !status.isOk()) return status;
        static const int64_t kPageKb = sysconf(_SC_PAGESIZE) / 1024;
        out->assign(pids.size(), {});
        for (size_t i = 0; i < pids.size(); i++) {
            std::string statm;
            int64_t pages = 0;
            if (readProc(pids[i], "statm", &statm)) ps4::parseProcStatm(statm, &pages);
            (*out)[i].pid = pids[i];
            (*out)[i].pssKb = pages * kPageKb;
        }
        return Status::ok();
    }

    Status registerKeyboardEventListener(const android::sp<android::IBinder>&) override {
        return Status::fromExceptionCode(Status::EX_UNSUPPORTED_OPERATION);
    }
    Status unregisterKeyboardEventListener(const android::sp<android::IBinder>&) override {
        return Status::fromExceptionCode(Status::EX_UNSUPPORTED_OPERATION);
    }
};

bool add(const char* name, const android::sp<android::IBinder>& service) {
    const auto status =
            android::defaultServiceManager()->addService(android::String16(name), service);
    if (status != android::OK)
        LOG(ERROR) << "cannot register " << name << ": " << android::statusToString(status);
    return status == android::OK;
}

}  // namespace

int main(int, char** argv) {
    android::base::InitLogging(argv, android::base::LogdLogger(android::base::SYSTEM));
    // The memory service first: once the other one answers, Task Manager asks for it.
    if (!add("com.android.server.desktop.serviceability.IDesktopServiceabilityService/default",
             android::sp<DesktopServiceability>::make()) ||
        !add("com.google.android.desktop.procfs_reader.IProcfsReader/default",
             android::sp<ProcfsReader>::make()))
        return 1;
    ProcessState::self()->setThreadPoolMaxThreadCount(0);
    IPCThreadState::self()->joinThreadPool();
    return 1;
}
