#include "composer_client.h"
#include "../graphics/hotplug.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <log/log.h>
#include <poll.h>
#include <thread>
#include <unistd.h>

namespace ps4 {
namespace {
ndk::ScopedAStatus ok() { return ndk::ScopedAStatus::ok(); }
ndk::ScopedAStatus error(int code) { return ndk::ScopedAStatus::fromServiceSpecificError(code); }

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
// Retry a transient HDMI probe: first after kReprobeFirst, then doubling up
// to kReprobeMax. Startup retries for at most kStartupReprobe so the first
// registerCallback can already report the sink. The event loop stops timer
// retries kReprobeWindow after open or the last hotplug datagram and then
// waits for the next uevent: each probe is a forced connector detect (EDID
// read) under mutex_, which must not stall presents indefinitely.
constexpr milliseconds kReprobeFirst{50};
constexpr milliseconds kReprobeMax{1000};
constexpr milliseconds kStartupReprobe{2000};
constexpr milliseconds kReprobeWindow{30000};
}

ndk::ScopedAStatus ComposerClient::createLayer(int64_t in_display, int32_t in_bufferSlotCount, int64_t* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    if (in_bufferSlotCount < 0 || nextLayer_ == INT64_MAX) return error(c::IComposerClient::EX_BAD_PARAMETER);
    *_aidl_return = nextLayer_++;
    layers_.emplace(*_aidl_return, c::Composition::INVALID);
    display_.invalidateValidation();
    return ok();
}

ndk::ScopedAStatus ComposerClient::createVirtualDisplay(int32_t, int32_t, g::PixelFormat, int32_t, c::VirtualDisplay*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::destroyLayer(int64_t in_display, int64_t in_layer) {
    std::lock_guard lock(mutex_);
    // A disconnect clears layers_. Still erase a known layer if one remains,
    // so no entry can outlive its owner across a reconnect.
    if (in_display != kDisplay) return error(c::IComposerClient::EX_BAD_DISPLAY);
    if (!layers_.erase(in_layer))
        return error(connected_ ? c::IComposerClient::EX_BAD_LAYER : c::IComposerClient::EX_BAD_DISPLAY);
    display_.invalidateValidation();
    return ok();
}

ndk::ScopedAStatus ComposerClient::destroyVirtualDisplay(int64_t) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::executeCommands(const std::vector<c::DisplayCommand>& in_commands, std::vector<c::CommandResultPayload>* _aidl_return) {
    std::lock_guard lock(mutex_);
    for (size_t i = 0; i < in_commands.size(); ++i)
        execute(in_commands[i], static_cast<int32_t>(i), *_aidl_return);
    return ok();
}

ndk::ScopedAStatus ComposerClient::getActiveConfig(int64_t in_display, int32_t* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = display_.config.configId;
    return ok();
}

ndk::ScopedAStatus ComposerClient::getColorModes(int64_t in_display, std::vector<c::ColorMode>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = {c::ColorMode::NATIVE};
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDataspaceSaturationMatrix(g::Dataspace dataspace, std::vector<float>* result) {
    if (dataspace != g::Dataspace::SRGB_LINEAR) return error(c::IComposerClient::EX_BAD_PARAMETER);
    *result = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayAttribute(int64_t in_display, int32_t in_config, c::DisplayAttribute in_attribute, int32_t* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    if (in_config != display_.config.configId) return error(c::IComposerClient::EX_BAD_CONFIG);
    switch (in_attribute) {
    case c::DisplayAttribute::WIDTH: *_aidl_return = display_.config.width; break;
    case c::DisplayAttribute::HEIGHT: *_aidl_return = display_.config.height; break;
    case c::DisplayAttribute::VSYNC_PERIOD: *_aidl_return = display_.config.vsyncPeriod; break;
    case c::DisplayAttribute::CONFIG_GROUP: *_aidl_return = display_.config.configGroup; break;
    case c::DisplayAttribute::DPI_X:
    case c::DisplayAttribute::DPI_Y: *_aidl_return = -1; break;
    default: return error(c::IComposerClient::EX_BAD_PARAMETER);
    }
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayCapabilities(int64_t in_display, std::vector<c::DisplayCapability>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    _aidl_return->clear();
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayConfigs(int64_t in_display, std::vector<int32_t>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = {display_.config.configId};
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayConnectionType(int64_t in_display, c::DisplayConnectionType* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = c::DisplayConnectionType::EXTERNAL;
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayIdentificationData(int64_t display, c::DisplayIdentification* result) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    std::array<uint8_t, 4096> edid = {};
    size_t size = 0;
    if (ps4_read_edid(display_.cache.kms_fd, display_.output.connector, edid.data(), edid.size(), &size))
        return error(c::IComposerClient::EX_UNSUPPORTED);
    result->port = 0;
    result->data.assign(edid.begin(), edid.begin() + size);
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayName(int64_t in_display, std::string* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = "PS4 HDMI";
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayVsyncPeriod(int64_t in_display, int32_t* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = display_.config.vsyncPeriod;
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayedContentSample(int64_t, int64_t, int64_t, c::DisplayContentSample*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getDisplayedContentSamplingAttributes(int64_t, c::DisplayContentSamplingAttributes*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getDisplayPhysicalOrientation(int64_t in_display, g::Transform* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = g::Transform::NONE;
    return ok();
}

ndk::ScopedAStatus ComposerClient::getHdrCapabilities(int64_t in_display, c::HdrCapabilities* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    *_aidl_return = {};
    return ok();
}

ndk::ScopedAStatus ComposerClient::getMaxVirtualDisplayCount(int32_t* _aidl_return) {
    *_aidl_return = 0;
    return ok();
}

ndk::ScopedAStatus ComposerClient::getPerFrameMetadataKeys(int64_t in_display, std::vector<c::PerFrameMetadataKey>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    _aidl_return->clear();
    return ok();
}

ndk::ScopedAStatus ComposerClient::getReadbackBufferAttributes(int64_t, c::ReadbackBufferAttributes*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getReadbackBufferFence(int64_t, ::ndk::ScopedFileDescriptor*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getRenderIntents(int64_t in_display, c::ColorMode in_mode, std::vector<c::RenderIntent>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    if (in_mode != c::ColorMode::NATIVE) return error(c::IComposerClient::EX_BAD_PARAMETER);
    *_aidl_return = {c::RenderIntent::COLORIMETRIC};
    return ok();
}

ndk::ScopedAStatus ComposerClient::getSupportedContentTypes(int64_t in_display, std::vector<c::ContentType>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    _aidl_return->clear();
    return ok();
}

ndk::ScopedAStatus ComposerClient::getDisplayDecorationSupport(int64_t display, std::optional<g::DisplayDecorationSupport>* result) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    result->reset();
    return ok();
}

ndk::ScopedAStatus ComposerClient::registerCallback(const std::shared_ptr<c::IComposerCallback>& in_callback) {
    if (!in_callback) return error(c::IComposerClient::EX_BAD_PARAMETER);
    std::lock_guard delivery(hotplugMutex_);
    bool connected;
    {
        std::lock_guard lock(mutex_);
        callback_ = in_callback;
        connected = connected_;
        reportedSeq_ = hotplugSeq_;
    }
    if (connected) deliverHotplug(*in_callback, kDisplay, true);
    return ok();
}

ndk::ScopedAStatus ComposerClient::setActiveConfig(int64_t in_display, int32_t in_config) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    return in_config == display_.config.configId ? ok() : error(c::IComposerClient::EX_BAD_CONFIG);
}

ndk::ScopedAStatus ComposerClient::setActiveConfigWithConstraints(
        int64_t display, int32_t config, const c::VsyncPeriodChangeConstraints&,
        c::VsyncPeriodChangeTimeline* timeline) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    if (config != display_.config.configId) return error(c::IComposerClient::EX_BAD_CONFIG);
    timeline->newVsyncAppliedTimeNanos = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    timeline->refreshRequired = false;
    timeline->refreshTimeNanos = 0;
    return ok();
}

ndk::ScopedAStatus ComposerClient::setBootDisplayConfig(int64_t, int32_t) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::clearBootDisplayConfig(int64_t) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getPreferredBootDisplayConfig(int64_t, int32_t*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setAutoLowLatencyMode(int64_t display, bool) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setClientTargetSlotCount(int64_t in_display, int32_t in_clientTargetSlotCount) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    return display_.setClientTargetSlotCount(in_clientTargetSlotCount) ? error(c::IComposerClient::EX_BAD_PARAMETER) : ok();
}

ndk::ScopedAStatus ComposerClient::setColorMode(int64_t in_display, c::ColorMode in_mode, c::RenderIntent in_intent) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    return in_mode == c::ColorMode::NATIVE && in_intent == c::RenderIntent::COLORIMETRIC
            ? ok() : error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setContentType(int64_t display, c::ContentType type) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    return type == c::ContentType::NONE ? ok() : error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setDisplayedContentSamplingEnabled(int64_t, bool, c::FormatColorComponent, int64_t) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setPowerMode(int64_t in_display, c::PowerMode in_mode) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    switch (in_mode) {
    case c::PowerMode::OFF:
    case c::PowerMode::ON:
    case c::PowerMode::DOZE:
    case c::PowerMode::DOZE_SUSPEND:
    case c::PowerMode::ON_SUSPEND:
        break;
    default:
        return error(c::IComposerClient::EX_BAD_PARAMETER);
    }
    int status = display_.setPowerMode(in_mode);
    return status ? error(c::IComposerClient::EX_UNSUPPORTED) : ok();
}

ndk::ScopedAStatus ComposerClient::setReadbackBuffer(int64_t, const common::NativeHandle&, const ::ndk::ScopedFileDescriptor&) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setVsyncEnabled(int64_t in_display, bool in_enabled) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    vsync_ = in_enabled;
    return ok();
}

ndk::ScopedAStatus ComposerClient::setIdleTimerEnabled(int64_t, int32_t) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getOverlaySupport(c::OverlayProperties* result) {
    *result = {};
    return ok();
}

ndk::ScopedAStatus ComposerClient::getHdrConversionCapabilities(std::vector<g::HdrConversionCapability>* result) {
    result->clear();
    return ok();
}

ndk::ScopedAStatus ComposerClient::setHdrConversionStrategy(const g::HdrConversionStrategy&, g::Hdr*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::setRefreshRateChangedCallbackDebugEnabled(int64_t, bool) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getDisplayConfigurations(int64_t in_display, int32_t in_maxFrameIntervalNs, std::vector<c::DisplayConfiguration>* _aidl_return) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(in_display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    if (in_maxFrameIntervalNs < 0) return error(c::IComposerClient::EX_BAD_PARAMETER);
    *_aidl_return = {display_.config};
    return ok();
}

ndk::ScopedAStatus ComposerClient::notifyExpectedPresent(int64_t, const c::ClockMonotonicTimestamp&, int32_t) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getMaxLayerPictureProfiles(int64_t, int32_t*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::startHdcpNegotiation(int64_t, const drm::HdcpLevels&) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getLuts(int64_t, const std::vector<c::Buffer>&, std::vector<c::Luts>*) {
    return error(c::IComposerClient::EX_UNSUPPORTED);
}

ndk::ScopedAStatus ComposerClient::getDisplayKnownVsyncSample(int64_t display, c::VsyncSample* result) {
    std::lock_guard lock(mutex_);
    if (!hasDisplay(display)) return error(c::IComposerClient::EX_BAD_DISPLAY);
    uint64_t sequence = 0;
    int64_t timestamp = 0;
    int status = ps4_sample_vsync(display_.cache.kms_fd, display_.output.display.crtc, &sequence, &timestamp);
    if (status) return error(c::IComposerClient::EX_NO_RESOURCES);
    result->timestampNs = timestamp;
    result->vsyncPeriodNs = display_.config.vsyncPeriod;
    return ok();
}

int ComposerClient::initialize() {
    int status = mapper_.loadDeclaredAllocator();
    if (status) return status;
    hotplugFd_ = ps4_open_hotplug();
    if (hotplugFd_ < 0) return hotplugFd_;
    status = display_.open("/dev/dri/card0", 0, 0, *mapper_.get(), slots_.data(),
                           slots_.size(), 0, 0);
    if (status) return status;
    // A sink that is still settling opens headless. Give it a short, bounded
    // time here so registerCallback can report it; the event loop keeps
    // retrying afterwards. No other thread uses the display yet.
    const auto giveUp = Clock::now() + kStartupReprobe;
    for (auto delay = kReprobeFirst; display_.reprobePending() && Clock::now() < giveUp;
         delay = std::min(delay * 2, kReprobeMax)) {
        std::this_thread::sleep_for(std::min<Clock::duration>(delay, giveUp - Clock::now()));
        bool connected = false;
        display_.reprobe(connected);
    }
    connected_ = display_.output.connector != 0;
    events_ = std::thread(&ComposerClient::eventLoop, this);
    return 0;
}

ComposerClient::~ComposerClient() {
    stopping_ = true;
    if (events_.joinable()) events_.join();
    if (display_.close()) display_.abandon();
    if (hotplugFd_ >= 0) ::close(hotplugFd_);
}

uint64_t ComposerClient::applyHotplug(bool connected) {
    connected_ = connected;
    if (!connected) {
        vsync_ = false;
        // destroyLayer cannot reach these once SurfaceFlinger sees the
        // disconnect, and it creates new layers after a reconnect. Drop the
        // old layers, the staged target and the validation result.
        layers_.clear();
        target_ = PreparedTarget{};
        display_.invalidateValidation();
    }
    return ++hotplugSeq_;
}

void ComposerClient::eventLoop() {
    auto reprobeDelay = kReprobeFirst;
    auto reprobeAt = Clock::now();
    auto reprobeUntil = reprobeAt + kReprobeWindow;
    while (!stopping_) {
        pollfd fds[] = {{display_.cache.kms_fd, POLLIN, 0}, {hotplugFd_, POLLIN, 0}};
        int ready = poll(fds, 2, 20);
        if (ready < 0 && errno == EINTR) continue;
        std::shared_ptr<c::IComposerCallback> callback;
        bool changed = false, connected = false;
        uint64_t seq = 0;
        int64_t timestamp = 0;
        int32_t period = 0;
        int broken = 0;
        {
            std::lock_guard lock(mutex_);
            if (ready > 0 && (fds[0].revents & POLLIN)) {
                int cleanup = 0;
                display_.dispatch(cleanup);
            }
            // A transient probe error consumed its uevent. Retry on a timer
            // until the probe gives a definite answer or kReprobeWindow ends.
            const auto now = Clock::now();
            bool probed = false;
            int result = 0;
            // POLLERR reports a netlink overflow (ENOBUFS). Reading clears it
            // and dispatchHotplug reprobes, so the loop does not spin on it.
            // The socket also carries unrelated uevents. Only a datagram that
            // caused a probe may restart the window or postpone the timer.
            if (ready > 0 && (fds[1].revents & (POLLIN | POLLERR))) {
                result = display_.dispatchHotplug(hotplugFd_, connected, &probed);
                if (probed)
                    reprobeUntil = now + kReprobeWindow;
            }
            if (!probed && display_.reprobePending() && now >= reprobeAt && now < reprobeUntil) {
                result = display_.reprobe(connected);
                probed = true;
            }
            if (result == 1) {
                seq = applyHotplug(connected);
                changed = true;
            }
            if (!display_.reprobePending()) {
                reprobeDelay = kReprobeFirst;
            } else if (probed) {
                reprobeAt = now + reprobeDelay;
                reprobeDelay = std::min(reprobeDelay * 2, kReprobeMax);
            }
            display_.serviceVsync(vsync_, timestamp);
            period = display_.config.vsyncPeriod;
            callback = callback_;
            // Both errors are sticky and need a new DRM connection. An unread
            // event would also keep kms_fd readable and spin this loop.
            broken = display_.cache.event_error ? display_.cache.event_error
                                                : display_.cache.connection_error;
            // An error or hangup on the KMS fd without readable events would
            // also wake poll on every iteration.
            if (!broken && ready > 0 && (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) &&
                !(fds[0].revents & POLLIN))
                broken = -EIO;
        }
        // Restart the service: init then restarts SurfaceFlinger (onrestart),
        // which creates a client on a fresh DRM connection.
        LOG_ALWAYS_FATAL_IF(broken, "PS4 composer DRM connection failed (%d); restarting", broken);
        if (changed) {
            // registerCallback may have reported this state already; deliver
            // each newer event once, in order, to the current callback.
            std::lock_guard delivery(hotplugMutex_);
            {
                std::lock_guard lock(mutex_);
                callback = callback_;
            }
            if (callback && seq > reportedSeq_) {
                reportedSeq_ = seq;
                deliverHotplug(*callback, kDisplay, connected);
            }
        }
        if (callback && timestamp > 0 && period > 0)
            deliverVsync(timestamp, *callback, kDisplay, period);
    }
}

int ComposerClient::execute(const c::DisplayCommand &command, int32_t index,
                            std::vector<c::CommandResultPayload> &results) {
    using Payload = c::CommandResultPayload;
    const size_t start = results.size();
    auto fail = [&](int code) {
        results.resize(start);
        results.push_back(Payload::make<Payload::Tag::error>(
                c::CommandError{.commandIndex = index, .errorCode = code}));
        return -EINVAL;
    };
    if (!hasDisplay(command.display)) return fail(c::IComposerClient::EX_BAD_DISPLAY);
    if (command.virtualDisplayOutputBuffer || command.activeConfig)
        return fail(c::IComposerClient::EX_UNSUPPORTED);
    for (const auto &layer : command.layers) {
        if (layer.layerLifecycleBatchCommandType != c::LayerLifecycleBatchCommandType::MODIFY)
            return fail(c::IComposerClient::EX_UNSUPPORTED);
        auto it = layers_.find(layer.layer);
        if (it == layers_.end()) return fail(c::IComposerClient::EX_BAD_LAYER);
        if (layer.composition && it->second != layer.composition->composition) {
            it->second = layer.composition->composition;
            display_.invalidateValidation();
        }
        if (layer.displayFrame || layer.sourceCrop || layer.transform || layer.z ||
            layer.planeAlpha || layer.blendMode || layer.color || layer.dataspace ||
            layer.colorTransform || layer.brightness)
            display_.invalidateValidation();
    }
    if (command.clientTarget) {
        int status = display_.stageClientTarget(command.display, command, target_);
        if (status < 0) return fail(c::IComposerClient::EX_BAD_PARAMETER);
    }
    bool validate = command.validateDisplay || command.presentOrValidateDisplay;
    if (validate) {
        std::vector<c::ChangedCompositionLayer> layers;
        layers.reserve(layers_.size());
        for (const auto &[id, composition] : layers_)
            layers.push_back({.layer = id, .composition = composition});
        int status = display_.validateClientComposition(command.display, layers, results);
        if (status) return fail(c::IComposerClient::EX_UNSUPPORTED);
        if (command.presentOrValidateDisplay) {
            c::PresentOrValidate result;
            result.display = command.display;
            result.result = c::PresentOrValidate::Result::Validated;
            results.push_back(Payload::make<Payload::Tag::presentOrValidateResult>(result));
        }
    }
    if (command.acceptDisplayChanges) {
        if (display_.acceptDisplayChanges()) return fail(c::IComposerClient::EX_NOT_VALIDATED);
        for (auto &[id, composition] : layers_) {
            (void)id;
            composition = c::Composition::CLIENT;
        }
    }
    if (command.presentDisplay && !command.presentOrValidateDisplay) {
        if (cookie_ == UINT64_MAX) return fail(c::IComposerClient::EX_NO_RESOURCES);
        c::PresentFence fence;
        fence.display = command.display;
        int cleanup = 0;
        int status = display_.presentWithFence(target_, ++cookie_, kPresentTimeoutMs,
                                               fence.fence, cleanup);
        if (status) return fail(status == -EPIPE ? int(c::IComposerClient::EX_NOT_VALIDATED)
                                               : int(c::IComposerClient::EX_NO_RESOURCES));
        results.push_back(Payload::make<Payload::Tag::presentFence>(std::move(fence)));
    }
    return 0;
}

}
