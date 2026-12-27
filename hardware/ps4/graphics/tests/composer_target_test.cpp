#include "../composer_target.h"
#include "../composer_display.h"
#include "../hotplug.h"
#include <cstring>
#include <aidl/android/hardware/graphics/composer3/IComposerClient.h>
#include <cutils/native_handle.h>
#include <cstdlib>
#include <android/hardware/graphics/mapper/IMapper.h>
#include <cros_gralloc/cros_gralloc_handle.h>
#include <drm.h>
#include <drm_fourcc.h>
#include <linux/sync_file.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>

static void check(bool ok) {
    if (!ok)
        std::abort();
}

static int live, calls, plane;
native_handle_t *native_handle_create(int fds, int ints) {
    auto *h = static_cast<native_handle_t *>(
            std::calloc(1, sizeof(native_handle_t) + sizeof(int) * (fds + ints)));
    check(h != nullptr);
    h->version = sizeof(native_handle_t);
    h->numFds = fds;
    h->numInts = ints;
    ++live;
    return h;
}
int native_handle_delete(native_handle_t *h) {
    --live;
    std::free(h);
    return 0;
}

static AIMapper_Error acquire(const native_handle_t *raw, buffer_handle_t *out) {
    ++calls;
    check(raw->numFds == 1 && raw->numInts == 1);
    check(raw->data[0] == plane && raw->data[1] == 42);
    auto *h = new cros_gralloc_handle{};
    h->version = sizeof(native_handle_t);
    h->numFds = h->num_planes = 1;
    h->numInts = (sizeof(*h) - sizeof(native_handle_t)) / sizeof(int) - 1;
    h->fds[0] = dup(plane);
    h->magic = 0xABCDDCBA;
    h->format = DRM_FORMAT_ABGR8888;
    h->width = 1920;
    h->height = 1080;
    h->strides[0] = 7680;
    h->total_size = h->sizes[0] = 7680 * 1080;
    *out = h;
    return AIMAPPER_ERROR_NONE;
}

static int freed, ready, sets, flips, kms[2], activeFd;
static uint64_t queuedVsync;
static int disableError;
static bool autoVsync;
static uint32_t nextFb = 77;

static AIMapper_Error release(buffer_handle_t buffer) {
    auto *h = static_cast<const cros_gralloc_handle *>(buffer);
    check(!close(h->fds[0]));
    delete h;
    ++freed;
    return AIMAPPER_ERROR_NONE;
}

extern "C" int __wrap_ioctl(int fd, unsigned long op, ...) {
    va_list args;
    va_start(args, op);
    if (op == SYNC_IOC_FILE_INFO) {
        check(fd != kms[0] && fcntl(fd, F_GETFD) == FD_CLOEXEC);
        va_arg(args, sync_file_info *)->status = ready;
    } else {
        check(fd == activeFd);
        if (op == DRM_IOCTL_PRIME_FD_TO_HANDLE)
            va_arg(args, drm_prime_handle *)->handle = 4;
        else if (op == DRM_IOCTL_MODE_ADDFB2)
            va_arg(args, drm_mode_fb_cmd2 *)->fb_id = nextFb++;
        else if (op == DRM_IOCTL_CRTC_QUEUE_SEQUENCE) {
            auto *request = va_arg(args, drm_crtc_queue_sequence *);
            check(request->crtc_id == 7 && request->sequence == 1);
            queuedVsync = request->user_data;
            if (autoVsync) {
                drm_event_crtc_sequence event = {};
                event.base.type = DRM_EVENT_CRTC_SEQUENCE;
                event.base.length = sizeof(event);
                event.user_data = queuedVsync;
                event.time_ns = 123456789;
                check(write(kms[1], &event, sizeof(event)) == sizeof(event));
            }
        } else if (op == DRM_IOCTL_SYNCOBJ_CREATE) {
            auto *create = va_arg(args, drm_syncobj_create *);
            check(create->flags == DRM_SYNCOBJ_CREATE_SIGNALED);
            create->handle = 42;
        } else if (op == DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD) {
            auto *handle = va_arg(args, drm_syncobj_handle *);
            check(handle->handle == 42);
            handle->fd = dup(kms[1]);
            check(handle->fd >= 0);
        } else if (op == DRM_IOCTL_SYNCOBJ_DESTROY) {
            check(va_arg(args, drm_syncobj_destroy *)->handle == 42);
        } else if (op == DRM_IOCTL_MODE_SETCRTC) {
            auto *request = va_arg(args, drm_mode_crtc *);
            if (!request->mode_valid && disableError) {
                va_end(args);
                errno = disableError;
                return -1;
            }
            ++sets;
        } else if (op == DRM_IOCTL_MODE_PAGE_FLIP) {
            auto *flip = va_arg(args, drm_mode_crtc_page_flip *);
            check(flip->fb_id == 78 && flip->user_data == 2);
            ++flips;
        } else
            check(op == DRM_IOCTL_GEM_CLOSE || op == DRM_IOCTL_MODE_RMFB);
    }
    va_end(args);
    return 0;
}

static int plugState = 1, hotplugResult;
int ps4_read_hotplug(int fd, const char *card) {
    check(fd == 90 && !strcmp(card, "simulated"));
    return hotplugResult;
}

int ps4_probe_connection(int fd, uint32_t connector) {
    check(fd == activeFd && connector == 3);
    return plugState;
}

int ps4_open_kms(const char *) {
    return activeFd = dup(kms[0]);
}

static uint32_t refreshedConnector = 3;
static uint32_t pixelClock = 148500;
static int discoverError;

int ps4_discover_hdmi(int fd, uint32_t width, uint32_t height, ps4_hdmi *output,
                     drm_mode_modeinfo *mode) {
    check(fd == activeFd && width == 1920 && height == 1080);
    if (discoverError)
        return discoverError;
    if (!plugState)
        return -ENODEV;
    output->connector = refreshedConnector;
    output->display.crtc = 7;
    mode->hdisplay = width;
    mode->vdisplay = height;
    mode->htotal = 2200;
    mode->vtotal = 1125;
    mode->clock = pixelClock;
    return 0;
}

int main() {
    int waitPipe[2];
    check(pipe(waitPipe) == 0);
    ndk::ScopedFileDescriptor retainedAcquire;
    retainedAcquire.set(dup(waitPipe[0]));
    const int retainedAcquireFd = retainedAcquire.get();
    check(retainedAcquireFd >= 0);
    check(waitForAcquireFence(retainedAcquireFd, 1) == -ETIMEDOUT);
    check(retainedAcquire.get() == retainedAcquireFd &&
          fcntl(retainedAcquireFd, F_GETFD) >= 0);
    check(write(waitPipe[1], "x", 1) == 1);
    check(!waitForAcquireFence(retainedAcquireFd, 100));
    check(retainedAcquire.get() == retainedAcquireFd &&
          fcntl(retainedAcquireFd, F_GETFD) >= 0);
    retainedAcquire.set(-1);
    close(waitPipe[0]);
    close(waitPipe[1]);

    ps4_target_cache cache = {};
    check(!pipe(kms));
    activeFd = kms[0];
    ps4_hdmi hdmi = {};
    hdmi.connector = 3;
    hdmi.display.crtc = 7;
    AIMapper mapper = {};
    mapper.version = AIMAPPER_VERSION_5;
    mapper.v5.importBuffer = acquire;
    mapper.v5.freeBuffer = release;
    ps4_client_target slots[2] = {};
    cache.mapper = &mapper;
    cache.slots = slots;
    cache.display = &hdmi.display;
    cache.kms_fd = kms[0];
    cache.count = 2;
    ps4::PreparedTarget out;
    int pipefd[2];
    check(pipe(pipefd) == 0);
    {
        aidl::android::hardware::graphics::composer3::Buffer b;
        b.slot = -1;
        check(ps4::prepareTarget(cache, b, out) == -EINVAL && !calls);
        b.slot = 0;
        b.handle.emplace();
        check(ps4::prepareTarget(cache, b, out) == -EINVAL && !calls);
        plane = pipefd[0];
        b.handle->fds.emplace_back(plane);
        b.handle->ints.push_back(42);
        b.fence.set(pipefd[1]);
        check(ps4::prepareTarget(cache, b, out) == 0 && !live);
        check(out.framebuffer == 77 && out.acquire.get() != pipefd[1]);
        check(fcntl(plane, F_GETFD) >= 0 && fcntl(pipefd[1], F_GETFD) >= 0);
        int previous = out.acquire.get();
        b.handle.reset();
        b.slot = 1;
        check(ps4::prepareTarget(cache, b, out) == -ENOENT && !live);
        check(out.acquire.get() == previous && calls == 1);
    }
    int saved = out.acquire.get();
    check(fcntl(saved, F_GETFD) == FD_CLOEXEC);
    drm_mode_modeinfo mode = {};
    mode.hdisplay = 1920;
    mode.vdisplay = 1080;
    mode.htotal = 2200;
    mode.vtotal = 1125;
    check(!ps4::takeVsyncTimestamp(hdmi.display));
    hdmi.display.vsync_timestamp_ns = 123456789;
    check(ps4::takeVsyncTimestamp(hdmi.display) == 123456789);
    check(!ps4::takeVsyncTimestamp(hdmi.display));
    mode.clock = 148500;
    using namespace aidl::android::hardware::graphics::composer3;
    DisplayConfiguration config;
    check(!ps4::describeMode(mode, 5, 1, config));
    check(config.configId == 5 && config.configGroup == 1 && config.width == 1920 &&
          config.height == 1080 && config.vsyncPeriod == 16666667 &&
          config.hdrOutputType == OutputType::SDR && !config.dpi && !config.vrrConfig);
    check(ps4::describeMode(mode, -1, 1, config) == -EINVAL && config.configId == 5);
    int cleanup = 0;
    auto submit = [&](uint64_t cookie) {
        return ps4::presentTarget(out, cache, hdmi, mode, false, cookie, cleanup);
    };
    mode.hdisplay = 1280;
    check(submit(1) == -EINVAL && !sets && out.acquire.get() == saved);
    mode.hdisplay = 1920;
    check(submit(1) == -EAGAIN && !sets && out.acquire.get() == saved);
    ready = 1;
    check(submit(1) == 1 && !cleanup && sets == 1 && !out.framebuffer);
    check(out.acquire.get() == -1 && fcntl(saved, F_GETFD) == -1 && errno == EBADF);
    aidl::android::hardware::graphics::composer3::Buffer b;
    b.slot = 0;
    check(ps4::prepareTarget(cache, b, out) == 0 && calls == 1);
    ps4::PreparedTarget stale = std::move(out);
    check(!ps4::prepareTarget(cache, b, out) && out.framebuffer == stale.framebuffer);
    check(ps4::presentTarget(stale, cache, hdmi, mode, false, 2, cleanup) == -ESTALE);
    stale = std::move(out);
    check(submit(2) == -EINVAL && !flips);
    b.handle.emplace();
    plane = dup(kms[0]);
    b.handle->fds.emplace_back(plane);
    b.handle->ints.push_back(42);
    check(!ps4::prepareTarget(cache, b, out) && calls == 2);
    check(ps4::presentTarget(stale, cache, hdmi, mode, false, 2, cleanup) == -ESTALE);
    check(!submit(2) && flips == 1 && !freed);
    check(ps4::dispatchTarget(cache, hdmi, cleanup) == -EAGAIN && !freed);
    drm_event_vblank event = {};
    event.base.type = DRM_EVENT_FLIP_COMPLETE;
    event.base.length = sizeof(event);
    event.user_data = 1;
    check(write(kms[1], &event, sizeof(event)) == sizeof(event));
    check(ps4::waitForTarget(cache, hdmi, 1, 5, cleanup) == -ESTALE);
    check(ps4::waitForTarget(cache, hdmi, 2, 5, cleanup) == -ETIMEDOUT);
    check(!freed && hdmi.display.pending == 78 && hdmi.display.current == 77);
    check(ps4::dispatchTarget(cache, hdmi, cleanup) == -EAGAIN);
    event.user_data = 2;
    check(write(kms[1], &event, sizeof(event)) == sizeof(event));
    check(ps4::waitForTarget(cache, hdmi, 2, 100, cleanup) == 1 && !cleanup && freed == 1);
    check(ps4::waitForTarget(cache, hdmi, 2, 100, cleanup) == -ESTALE);
    uint32_t retired = 0;
    check(!ps4_disable_hdmi(&hdmi, kms[0], &retired) && retired == 78);
    check(!ps4_clear_targets(&cache) && freed == 2 && !live);
    ps4::ComposerDisplay headless;
    plugState = 0;
    check(!headless.open("simulated", 1920, 1080, mapper, slots, 2, 5, 1));
    check(!headless.output.connector && !headless.probeConnection());
    bool firstConnection = false;
    hotplugResult = 1;
    check(!headless.dispatchHotplug(90, firstConnection) && !firstConnection);
    plugState = 1;
    check(headless.dispatchHotplug(90, firstConnection) == 1 && firstConnection);
    check(headless.output.connector == 3 && headless.config.configId == 5);
    check(!headless.close());
    {
        // A sink that is still settling opens headless and is reprobed
        // without another uevent until discovery gives a definite answer.
        ps4::ComposerDisplay settling;
        discoverError = -EAGAIN;
        check(!settling.open("simulated", 1920, 1080, mapper, slots, 2, 5, 1));
        check(!settling.output.connector && settling.reprobePending());
        bool now = false;
        discoverError = -ENODATA;
        check(settling.reprobe(now) == -ENODATA && settling.reprobePending() && !now);
        discoverError = -EBUSY;
        check(settling.reprobe(now) == -EBUSY && settling.reprobePending() && !now);
        discoverError = 0;
        check(settling.reprobe(now) == 1 && now && !settling.reprobePending());
        check(settling.output.connector == 3 && settling.config.configId == 5);
        // Connector status "unknown" consumes the uevent but stays pending.
        plugState = -EAGAIN;
        bool probed = false;
        check(settling.dispatchHotplug(90, now, &probed) == -EAGAIN && probed &&
              settling.reprobePending());
        // An unrelated uevent neither probes nor clears the pending retry.
        hotplugResult = 0;
        check(!settling.dispatchHotplug(90, now, &probed) && !probed &&
              settling.reprobePending());
        hotplugResult = 1;
        plugState = 1;
        check(!settling.reprobe(now) && !settling.reprobePending());
        plugState = 0;
        check(settling.dispatchHotplug(90, now) == 1 && !now);
        // The connector reports a sink before discovery can see it.
        plugState = 1;
        discoverError = -ENODEV;
        check(settling.reprobe(now) == -EAGAIN && settling.reprobePending() && !now);
        discoverError = 0;
        check(settling.reprobe(now) == 1 && now && !settling.reprobePending());
        // A definite failure is not retried.
        // The failed open dups its own KMS fd; restore the settling one.
        const int settlingFd = activeFd;
        discoverError = -EIO;
        check(ps4::ComposerDisplay().open("simulated", 1920, 1080, mapper, slots, 2, 5, 1) == -EIO);
        discoverError = 0;
        activeFd = settlingFd;
        check(!settling.close() && !settling.reprobePending());
    }
    hotplugResult = 0;
    ps4::ComposerDisplay display;
    check(!display.open("simulated", 1920, 1080, mapper, slots, 2, 5, 1));
    const int opened = display.cache.kms_fd;
    bool connected = true;
    check(!display.dispatchHotplug(90, connected) && connected);
    hotplugResult = 1;
    plugState = 0;
    check(display.dispatchHotplug(90, connected) == 1 && !connected);
    check(!display.dispatchHotplug(90, connected));
    hotplugResult = -ENOBUFS;
    plugState = 1;
    refreshedConnector = 9;
    check(display.dispatchHotplug(90, connected) == -EXDEV && !connected);
    refreshedConnector = 3;
    pixelClock = 148352;
    check(display.dispatchHotplug(90, connected) == 1 && connected);
    check(display.probeConnection() == 1);
    check(display.config.configId == 5 && display.config.vsyncPeriod != 16666667 &&
          display.mode.clock == pixelClock && display.cache.display == &display.output.display);
    pixelClock = 148500;
    DisplayCommand command;
    command.display = 4;
    check(display.stageClientTarget(4, command, out) == 0);
    check(display.setClientTargetSlotCount(3) == -EINVAL);
    check(!display.setClientTargetSlotCount(0) && display.cache.count == 0);
    check(!display.setClientTargetSlotCount(1) && display.cache.count == 1);
    std::vector<CommandResultPayload> results;
    check(display.stageClientTargetCommand(7, 3, command, out, results) == -ENODEV);
    check(results.size() == 1);
    const auto &error = results[0].get<CommandResultPayload::Tag::error>();
    check(error.commandIndex == 3 && error.errorCode == IComposerClient::EX_BAD_DISPLAY);
    std::vector<CommandResultPayload> validation;
    ChangedCompositionLayer layers[] = {
        {.layer = 10, .composition = Composition::CLIENT},
        {.layer = 11, .composition = Composition::DEVICE},
        {.layer = 12, .composition = Composition::CURSOR},
    };
    check(!display.validateClientComposition(4, layers, validation) && validation.size() == 2);
    const auto &changes = validation.back().get<CommandResultPayload::Tag::changedCompositionTypes>();
    check(changes.display == 4 && changes.layers.size() == 2 &&
          changes.layers[0].layer == 11 && changes.layers[0].composition == Composition::CLIENT &&
          changes.layers[1].layer == 12);
    layers[2].composition = Composition::SIDEBAND;
    check(display.validateClientComposition(4, layers, validation) == -EOPNOTSUPP &&
          validation.size() == 2);
    check(!display.appendClientTargetProperty(4, results) && results.size() == 2);
    const auto &property = results.back().get<CommandResultPayload::Tag::clientTargetProperty>();
    check(property.display == 4 && property.brightness == 1.0f &&
          property.dimmingStage == DimmingStage::LINEAR &&
          property.clientTargetProperty.dataspace == aidl::android::hardware::graphics::common::Dataspace::SRGB &&
          property.clientTargetProperty.pixelFormat == aidl::android::hardware::graphics::common::PixelFormat::RGBA_8888);
    auto &target = command.clientTarget.emplace();
    target.buffer = std::move(b);
    target.dataspace = aidl::android::hardware::graphics::common::Dataspace::DISPLAY_P3;
    int before = calls;
    check(display.prepare(target, out) == -EOPNOTSUPP && calls == before);
    target.dataspace = aidl::android::hardware::graphics::common::Dataspace::SRGB;
    target.hdrSdrRatio = 2.0f;
    check(display.prepare(target, out) == -EOPNOTSUPP && calls == before);
    target.hdrSdrRatio = 1.0f;
    check(display.stageClientTargetCommand(4, 4, command, out, results) == 1 && results.size() == 2);
    const uint64_t generation = out.sequence;
    check(!display.close() && freed == 3);
    check(fcntl(opened, F_GETFD) < 0 && errno == EBADF);
    check(!display.open("simulated", 1920, 1080, mapper, slots, 2, 5, 1));
    check(display.stageClientTarget(4, command, out) == 1 && out.sequence > generation);
    int64_t timestamp;
    check(display.serviceVsync(true, timestamp) == -EAGAIN && !queuedVsync);
    check(display.present(out, 1, cleanup) == -EPIPE);
    check(display.acceptDisplayChanges() == -EPIPE);
    layers[2].composition = Composition::CLIENT;
    check(!display.validateClientComposition(4, layers, validation));
    check(display.present(out, 1, cleanup) == -EPIPE && out.framebuffer);
    check(!display.acceptDisplayChanges());
    check(display.present(out, 1, cleanup) == 1 && !cleanup);
    display.invalidateValidation();
    check(display.acceptDisplayChanges() == -EPIPE);
    check(display.setClientTargetSlotCount(0) == -EBUSY && display.cache.count == 2);
    check(!display.serviceVsync(true, timestamp) && queuedVsync == 1 && !timestamp);
    drm_event_crtc_sequence vsync = {};
    vsync.base.type = DRM_EVENT_CRTC_SEQUENCE;
    vsync.base.length = sizeof(vsync);
    vsync.user_data = queuedVsync;
    vsync.time_ns = 123456789;
    check(write(kms[1], &vsync, sizeof(vsync)) == sizeof(vsync));
    check(!display.dispatch(cleanup));
    check(!display.serviceVsync(true, timestamp) && queuedVsync == 2 &&
          timestamp == vsync.time_ns);
    check(!display.serviceVsync(false, timestamp) && !timestamp);
    check(!display.serviceVsync(true, timestamp) && queuedVsync == 2);
    vsync.user_data = queuedVsync;
    check(write(kms[1], &vsync, sizeof(vsync)) == sizeof(vsync));
    check(!display.dispatch(cleanup));
    check(!display.serviceVsync(true, timestamp) && queuedVsync == 3 && !timestamp);
    check(display.dispatch(cleanup) == -EAGAIN);
    check(display.setPowerMode(PowerMode::DOZE) == -EOPNOTSUPP);
    check(!display.setPowerMode(PowerMode::OFF));
    check(!display.output.display.current && display.output.connector == 3);
    check(!display.serviceVsync(true, timestamp) && !timestamp);
    check(display.present(out, 2, cleanup) == -EAGAIN);
    check(!display.setPowerMode(PowerMode::ON));
    check(!display.validateClientComposition(4, {}, validation));
    ClientTarget cached;
    cached.buffer.slot = target.buffer.slot;
    check(display.prepare(cached, out) == 0);
    check(display.present(out, 2, cleanup) == 1);
    pixelClock = 148352;
    refreshedConnector = 9;
    check(display.refreshMode(1920, 1080, 6, 1) == -EXDEV && display.config.configId == 5);
    refreshedConnector = 3;
    check(!display.refreshMode(1920, 1080, 6, 1) && display.config.configId == 6 &&
          display.config.vsyncPeriod != 16666667);
    check(!display.prepare(cached, out));
    check(display.present(out, 3, cleanup) == -EPIPE);
    check(!display.validateClientComposition(4, {}, validation));
    check(display.present(out, 3, cleanup) == 1);
    check(!display.refreshMode(1920, 1080, 6, 1));
    check(!display.prepare(cached, out));
    check(!display.validateClientComposition(4, {}, validation));
    autoVsync = true;
    ndk::ScopedFileDescriptor fence;
    int acquirePipe[2];
    check(pipe(acquirePipe) == 0);
    ClientTarget delayed;
    delayed.buffer.slot = 0;
    delayed.buffer.fence.set(acquirePipe[0]);
    check(!display.prepare(delayed, out));
    const int submittedSets = sets;
    const int submittedFlips = flips;
    ready = 0;
    check(display.presentWithFence(out, 4, 10, fence, cleanup) == -ETIMEDOUT);
    check(sets == submittedSets && flips == submittedFlips && out.framebuffer && fence.get() < 0);
    check(write(acquirePipe[1], "x", 1) == 1);
    ready = 1;
    check(!display.presentWithFence(out, 4, 100, fence, cleanup));
    check(fence.get() >= 0 && !cleanup && !out.framebuffer);
    {
        // Nothing staged since the last present keeps the frame on screen:
        // no flip or modeset, one observed vblank, then a present fence.
        const int beforeSets = sets, beforeFlips = flips;
        const uint64_t beforeVsync = queuedVsync;
        display.invalidateValidation();
        ndk::ScopedFileDescriptor retained;
        check(display.presentWithFence(out, 5, 100, retained, cleanup) == -EPIPE &&
              retained.get() < 0);
        check(!display.validateClientComposition(4, {}, validation));
        check(!display.presentWithFence(out, 5, 100, retained, cleanup));
        check(retained.get() >= 0 && !cleanup && queuedVsync > beforeVsync);
        check(sets == beforeSets && flips == beforeFlips && !out.framebuffer);
    }
    close(acquirePipe[1]);
    autoVsync = false;

    disableError = EIO;
    check(display.close() == -EIO && freed == 3);
    check(fcntl(display.cache.kms_fd, F_GETFD) >= 0);
    disableError = 0;
    check(!display.close() && freed == 4);
    check(!display.open("simulated", 1920, 1080, mapper, slots, 2, 5, 1));
    {
        // Nothing is scanned out yet, so an empty target has no frame to keep.
        decltype(out) none;
        ndk::ScopedFileDescriptor noFence;
        check(!display.validateClientComposition(4, {}, validation));
        check(display.presentWithFence(none, 1, 100, noFence, cleanup) == -EINVAL &&
              noFence.get() < 0);
    }
    check(display.stageClientTarget(4, command, out) == 1);
    check(!display.validateClientComposition(4, {}, validation));
    check(display.present(out, 1, cleanup) == 1);
    display.output.display.pending = display.output.display.current;
    drm_event_vblank completed = {};
    completed.base.type = DRM_EVENT_FLIP_COMPLETE;
    completed.base.length = sizeof(completed);
    completed.user_data = display.output.display.last_cookie;
    check(write(kms[1], &completed, sizeof(completed)) == sizeof(completed));
    check(!display.drainPendingFlip(100, cleanup) && !display.output.display.pending);
    check(!display.close() && freed == 5);

    check(!display.open("simulated", 1920, 1080, mapper, slots, 2, 5, 1));
    check(display.stageClientTarget(4, command, out) == 1);
    check(!display.validateClientComposition(4, {}, validation));
    check(display.present(out, 1, cleanup) == 1);
    display.output.display.pending = display.output.display.current;
    drm_event malformed = {};
    malformed.type = DRM_EVENT_FLIP_COMPLETE;
    check(write(kms[1], &malformed, sizeof(malformed)) == sizeof(malformed));
    check(display.dispatch(cleanup) == -EPROTO && freed == 5);
    check(display.dispatch(cleanup) == -EPROTO);
    check(display.prepare(target, out) == -EPROTO);
    check(display.serviceVsync(true, timestamp) == -EPROTO && !timestamp);
    check(display.close() == -EPROTO && freed == 5);
    check(!display.abandon() && freed == 6);
    close(kms[0]);
    close(kms[1]);
}
