// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <aidl/android/hardware/oemlock/BnOemLock.h>
#include <mutex>
#include <string>

namespace aidl::android::hardware::oemlock {

// PS4 Android OEM Lock AIDL HAL.
//
// Persists OEM unlock eligibility (separate from actual bootloader lock state
// stored by ps4-abl in misc) into /dev/block/by-name/desktop_security_persist
// as a CRC32-verified 512-byte record (magic "POEM", version 1).
//
// Note: OemLockService in system_server also mirrors user unlock eligibility
// into PersistentDataBlockService (/dev/block/by-name/frp_persist), which
// ps4-abl cryptographically verifies via SHA-256 before allowing
// `fastboot flashing unlock`.
class Ps4OemLock : public BnOemLock {
  public:
    explicit Ps4OemLock(std::string persist_path = "/dev/block/by-name/desktop_security_persist");

    ::ndk::ScopedAStatus getName(std::string* out_name) override;
    ::ndk::ScopedAStatus isOemUnlockAllowedByCarrier(bool* out_allowed) override;
    ::ndk::ScopedAStatus isOemUnlockAllowedByDevice(bool* out_allowed) override;
    ::ndk::ScopedAStatus setOemUnlockAllowedByCarrier(
            bool in_allowed, const std::vector<uint8_t>& in_signature,
            OemLockSecureStatus* _aidl_return) override;
    ::ndk::ScopedAStatus setOemUnlockAllowedByDevice(bool in_allowed) override;

  private:
    bool loadLocked();
    bool saveLocked();

    std::mutex mutex_;
    std::string persist_path_;
    bool loaded_ = false;
    // PS4 console hardware has no cellular carrier lock; default carrier-allowed = true.
    bool allowed_by_carrier_ = true;
    // Device owner must explicitly enable OEM unlocking in Developer Options.
    bool allowed_by_device_ = false;
};

}  // namespace aidl::android::hardware::oemlock
