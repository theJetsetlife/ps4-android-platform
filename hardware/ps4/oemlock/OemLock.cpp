// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "android.hardware.oemlock-service.ps4"

#include "OemLock.h"

#include <android-base/logging.h>
#include <android-base/unique_fd.h>
#include <cstdint>
#include <cstring>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

namespace aidl::android::hardware::oemlock {

namespace {

constexpr uint32_t kMagic = 0x4d454f50u;  // "POEM"
constexpr uint32_t kVersion = 1u;
constexpr uint32_t kFlagCarrierAllowed = 1u << 0;
constexpr uint32_t kFlagDeviceAllowed = 1u << 1;
constexpr size_t kRecordSize = 512;

uint32_t crc32_ieee(const uint8_t* data, size_t len) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void put_le32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xffu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xffu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xffu);
}

}  // namespace

Ps4OemLock::Ps4OemLock(std::string persist_path) : persist_path_(std::move(persist_path)) {
    std::lock_guard<std::mutex> lock(mutex_);
    loadLocked();
}

bool Ps4OemLock::loadLocked() {
    ::android::base::unique_fd fd(open(persist_path_.c_str(), O_RDONLY | O_CLOEXEC));
    if (!fd.ok()) {
        PLOG(WARNING) << "Cannot open " << persist_path_ << " for read; using defaults";
        loaded_ = false;
        return false;
    }
    uint8_t buf[kRecordSize];
    ssize_t n = TEMP_FAILURE_RETRY(pread(fd.get(), buf, sizeof(buf), 0));
    if (n != static_cast<ssize_t>(sizeof(buf))) {
        PLOG(WARNING) << "Short read from " << persist_path_;
        loaded_ = false;
        return false;
    }
    if (le32(buf) != kMagic || le32(buf + 4) != kVersion ||
        crc32_ieee(buf, kRecordSize - 4) != le32(buf + kRecordSize - 4)) {
        LOG(INFO) << "No valid POEM record in " << persist_path_
                  << "; defaulting to carrier=true, device=false";
        allowed_by_carrier_ = true;
        allowed_by_device_ = false;
        loaded_ = true;
        return true;
    }
    uint32_t flags = le32(buf + 8);
    allowed_by_carrier_ = (flags & kFlagCarrierAllowed) != 0;
    allowed_by_device_ = (flags & kFlagDeviceAllowed) != 0;
    loaded_ = true;
    LOG(INFO) << "Loaded OEM lock eligibility: carrier=" << allowed_by_carrier_
              << " device=" << allowed_by_device_;
    return true;
}

bool Ps4OemLock::saveLocked() {
    ::android::base::unique_fd fd(open(persist_path_.c_str(), O_RDWR | O_CLOEXEC));
    if (!fd.ok()) {
        PLOG(ERROR) << "Cannot open " << persist_path_ << " for write";
        return false;
    }
    uint8_t buf[kRecordSize];
    memset(buf, 0, sizeof(buf));
    put_le32(buf + 0, kMagic);
    put_le32(buf + 4, kVersion);
    uint32_t flags = 0;
    if (allowed_by_carrier_) flags |= kFlagCarrierAllowed;
    if (allowed_by_device_) flags |= kFlagDeviceAllowed;
    put_le32(buf + 8, flags);
    put_le32(buf + kRecordSize - 4, crc32_ieee(buf, kRecordSize - 4));

    ssize_t n = TEMP_FAILURE_RETRY(pwrite(fd.get(), buf, sizeof(buf), 0));
    if (n != static_cast<ssize_t>(sizeof(buf))) {
        PLOG(ERROR) << "Failed writing POEM record to " << persist_path_;
        return false;
    }
    if (fdatasync(fd.get()) != 0) {
        PLOG(ERROR) << "fdatasync failed on " << persist_path_;
        return false;
    }
    loaded_ = true;
    return true;
}

::ndk::ScopedAStatus Ps4OemLock::getName(std::string* out_name) {
    *out_name = "ps4-oemlock-v1";
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Ps4OemLock::isOemUnlockAllowedByCarrier(bool* out_allowed) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!loaded_) loadLocked();
    *out_allowed = allowed_by_carrier_;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Ps4OemLock::isOemUnlockAllowedByDevice(bool* out_allowed) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!loaded_) loadLocked();
    *out_allowed = allowed_by_device_;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Ps4OemLock::setOemUnlockAllowedByCarrier(
        bool in_allowed, const std::vector<uint8_t>& in_signature,
        OemLockSecureStatus* _aidl_return) {
    (void)in_signature;
    std::lock_guard<std::mutex> lock(mutex_);
    bool prev = allowed_by_carrier_;
    allowed_by_carrier_ = in_allowed;
    if (!saveLocked()) {
        allowed_by_carrier_ = prev;
        *_aidl_return = OemLockSecureStatus::FAILED;
        return ::ndk::ScopedAStatus::ok();
    }
    *_aidl_return = OemLockSecureStatus::OK;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus Ps4OemLock::setOemUnlockAllowedByDevice(bool in_allowed) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool prev = allowed_by_device_;
    allowed_by_device_ = in_allowed;
    if (!saveLocked()) {
        allowed_by_device_ = prev;
        return ::ndk::ScopedAStatus::fromExceptionCodeWithMessage(
                EX_SERVICE_SPECIFIC, "Failed to persist OEM unlock eligibility");
    }
    LOG(INFO) << "Persisted OEM unlock allowed by device: " << in_allowed;
    return ::ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::oemlock
