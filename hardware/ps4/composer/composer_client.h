#pragma once

#include <aidl/android/hardware/graphics/composer3/BnComposerClient.h>
#include "../graphics/composer_display.h"
#include "../graphics/mapper_library.h"
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace ps4 {
namespace c = aidl::android::hardware::graphics::composer3;
namespace g = aidl::android::hardware::graphics::common;
namespace common = aidl::android::hardware::common;
namespace drm = aidl::android::hardware::drm;

class ComposerClient final : public c::BnComposerClient {
public:
    // onClosed runs after the destructor has released the DRM master, the
    // hotplug socket and the mapper, so a successor client can open them.
    explicit ComposerClient(std::function<void()> onClosed = {})
        : closed_{std::move(onClosed)} {}
    ~ComposerClient() override;
    int initialize();
    ndk::ScopedAStatus createLayer(int64_t in_display, int32_t in_bufferSlotCount, int64_t* _aidl_return) override;
    ndk::ScopedAStatus createVirtualDisplay(int32_t in_width, int32_t in_height, g::PixelFormat in_formatHint, int32_t in_outputBufferSlotCount, c::VirtualDisplay* _aidl_return) override;
    ndk::ScopedAStatus destroyLayer(int64_t in_display, int64_t in_layer) override;
    ndk::ScopedAStatus destroyVirtualDisplay(int64_t in_display) override;
    ndk::ScopedAStatus executeCommands(const std::vector<c::DisplayCommand>& in_commands, std::vector<c::CommandResultPayload>* _aidl_return) override;
    ndk::ScopedAStatus getActiveConfig(int64_t in_display, int32_t* _aidl_return) override;
    ndk::ScopedAStatus getColorModes(int64_t in_display, std::vector<c::ColorMode>* _aidl_return) override;
    ndk::ScopedAStatus getDataspaceSaturationMatrix(g::Dataspace in_dataspace, std::vector<float>* _aidl_return) override;
    ndk::ScopedAStatus getDisplayAttribute(int64_t in_display, int32_t in_config, c::DisplayAttribute in_attribute, int32_t* _aidl_return) override;
    ndk::ScopedAStatus getDisplayCapabilities(int64_t in_display, std::vector<c::DisplayCapability>* _aidl_return) override;
    ndk::ScopedAStatus getDisplayConfigs(int64_t in_display, std::vector<int32_t>* _aidl_return) override;
    ndk::ScopedAStatus getDisplayConnectionType(int64_t in_display, c::DisplayConnectionType* _aidl_return) override;
    ndk::ScopedAStatus getDisplayIdentificationData(int64_t in_display, c::DisplayIdentification* _aidl_return) override;
    ndk::ScopedAStatus getDisplayName(int64_t in_display, std::string* _aidl_return) override;
    ndk::ScopedAStatus getDisplayVsyncPeriod(int64_t in_display, int32_t* _aidl_return) override;
    ndk::ScopedAStatus getDisplayedContentSample(int64_t in_display, int64_t in_maxFrames, int64_t in_timestamp, c::DisplayContentSample* _aidl_return) override;
    ndk::ScopedAStatus getDisplayedContentSamplingAttributes(int64_t in_display, c::DisplayContentSamplingAttributes* _aidl_return) override;
    ndk::ScopedAStatus getDisplayPhysicalOrientation(int64_t in_display, g::Transform* _aidl_return) override;
    ndk::ScopedAStatus getHdrCapabilities(int64_t in_display, c::HdrCapabilities* _aidl_return) override;
    ndk::ScopedAStatus getMaxVirtualDisplayCount(int32_t* _aidl_return) override;
    ndk::ScopedAStatus getPerFrameMetadataKeys(int64_t in_display, std::vector<c::PerFrameMetadataKey>* _aidl_return) override;
    ndk::ScopedAStatus getReadbackBufferAttributes(int64_t in_display, c::ReadbackBufferAttributes* _aidl_return) override;
    ndk::ScopedAStatus getReadbackBufferFence(int64_t in_display, ::ndk::ScopedFileDescriptor* _aidl_return) override;
    ndk::ScopedAStatus getRenderIntents(int64_t in_display, c::ColorMode in_mode, std::vector<c::RenderIntent>* _aidl_return) override;
    ndk::ScopedAStatus getSupportedContentTypes(int64_t in_display, std::vector<c::ContentType>* _aidl_return) override;
    ndk::ScopedAStatus getDisplayDecorationSupport(int64_t in_display, std::optional<g::DisplayDecorationSupport>* _aidl_return) override;
    ndk::ScopedAStatus registerCallback(const std::shared_ptr<c::IComposerCallback>& in_callback) override;
    ndk::ScopedAStatus setActiveConfig(int64_t in_display, int32_t in_config) override;
    ndk::ScopedAStatus setActiveConfigWithConstraints(int64_t in_display, int32_t in_config, const c::VsyncPeriodChangeConstraints& in_vsyncPeriodChangeConstraints, c::VsyncPeriodChangeTimeline* _aidl_return) override;
    ndk::ScopedAStatus setBootDisplayConfig(int64_t in_display, int32_t in_config) override;
    ndk::ScopedAStatus clearBootDisplayConfig(int64_t in_display) override;
    ndk::ScopedAStatus getPreferredBootDisplayConfig(int64_t in_display, int32_t* _aidl_return) override;
    ndk::ScopedAStatus setAutoLowLatencyMode(int64_t in_display, bool in_on) override;
    ndk::ScopedAStatus setClientTargetSlotCount(int64_t in_display, int32_t in_clientTargetSlotCount) override;
    ndk::ScopedAStatus setColorMode(int64_t in_display, c::ColorMode in_mode, c::RenderIntent in_intent) override;
    ndk::ScopedAStatus setContentType(int64_t in_display, c::ContentType in_type) override;
    ndk::ScopedAStatus setDisplayedContentSamplingEnabled(int64_t in_display, bool in_enable, c::FormatColorComponent in_componentMask, int64_t in_maxFrames) override;
    ndk::ScopedAStatus setPowerMode(int64_t in_display, c::PowerMode in_mode) override;
    ndk::ScopedAStatus setReadbackBuffer(int64_t in_display, const common::NativeHandle& in_buffer, const ::ndk::ScopedFileDescriptor& in_releaseFence) override;
    ndk::ScopedAStatus setVsyncEnabled(int64_t in_display, bool in_enabled) override;
    ndk::ScopedAStatus setIdleTimerEnabled(int64_t in_display, int32_t in_timeoutMs) override;
    ndk::ScopedAStatus getOverlaySupport(c::OverlayProperties* _aidl_return) override;
    ndk::ScopedAStatus getHdrConversionCapabilities(std::vector<g::HdrConversionCapability>* _aidl_return) override;
    ndk::ScopedAStatus setHdrConversionStrategy(const g::HdrConversionStrategy& in_conversionStrategy, g::Hdr* _aidl_return) override;
    ndk::ScopedAStatus setRefreshRateChangedCallbackDebugEnabled(int64_t in_display, bool in_enabled) override;
    ndk::ScopedAStatus getDisplayConfigurations(int64_t in_display, int32_t in_maxFrameIntervalNs, std::vector<c::DisplayConfiguration>* _aidl_return) override;
    ndk::ScopedAStatus notifyExpectedPresent(int64_t in_display, const c::ClockMonotonicTimestamp& in_expectedPresentTime, int32_t in_frameIntervalNs) override;
    ndk::ScopedAStatus getMaxLayerPictureProfiles(int64_t in_display, int32_t* _aidl_return) override;
    ndk::ScopedAStatus startHdcpNegotiation(int64_t in_display, const drm::HdcpLevels& in_levels) override;
    ndk::ScopedAStatus getLuts(int64_t in_display, const std::vector<c::Buffer>& in_buffers, std::vector<c::Luts>* _aidl_return) override;
    ndk::ScopedAStatus getDisplayKnownVsyncSample(int64_t in_display, c::VsyncSample* _aidl_return) override;
private:
    struct ClosedNotifier {
        std::function<void()> notify;
        ~ClosedNotifier() { if (notify) notify(); }
    };
    static constexpr int64_t kDisplay = 0;
    bool hasDisplay(int64_t id) const { return id == kDisplay && connected_; }
    void ensureFallbackConfig();
    void rememberReportedMode();
    void eventLoop();
    void wakeEventLoop();
    // Apply a probed connection change under mutex_. Returns true if a refresh
    // callback should be sent to SurfaceFlinger after releasing mutex_.
    bool applyHotplug(bool connected);
    int execute(const c::DisplayCommand &command, int32_t index,
                std::vector<c::CommandResultPayload> &results,
                std::unique_lock<std::mutex> &lock);
    // Declared first so it is destroyed last, after every other member.
    ClosedNotifier closed_;
    // Serializes onHotplugEvent delivery (IComposerCallback contract). Lock
    // order: hotplugMutex_ before mutex_; never hold mutex_ across Binder.
    // executeCommands unlocks mutex_ while awaiting GPU acquire fences, then
    // waits for scanout completion before returning a valid present fence.
    std::mutex hotplugMutex_;
    std::mutex mutex_;
    MapperLibrary mapper_;
    ComposerDisplay display_;
    std::array<ps4_client_target, 64> slots_ = {};
    PreparedTarget target_;
    std::map<int64_t, c::Composition> layers_;
    std::shared_ptr<c::IComposerCallback> callback_;
    std::thread events_;
    std::atomic<bool> stopping_ = false;
    bool connected_ = false;
    bool physicalConnected_ = false;
    bool headlessValidated_ = false;
    c::PowerMode powerMode_ = c::PowerMode::ON;
    int64_t lastSyntheticVsyncNs_ = 0;
    uint64_t hotplugSeq_ = 0;     // guarded by mutex_
    // Mode SurfaceFlinger last loaded, guarded by mutex_.
    int32_t reportedWidth_ = 0;
    int32_t reportedHeight_ = 0;
    int32_t reportedPeriod_ = 0;
    uint64_t reportedSeq_ = 0;    // guarded by hotplugMutex_
    bool vsync_ = false;
    int hotplugFd_ = -1;
    int wakeupFd_ = -1;
    int64_t nextLayer_ = 1;
    uint64_t cookie_ = 0;
    static constexpr int kPresentTimeoutMs = 1000;
};

}
