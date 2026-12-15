#include "../client_target.h"
#include "../scanout.h"
#include <assert.h>
#include <drm.h>
#include <stdarg.h>
#include <errno.h>
#include <stddef.h>
#include <android/hardware/graphics/mapper/IMapper.h>

static native_handle_t raw = {}, imported = {};
static uint32_t fb = 77;
static int imports, frees, removes, registration, removal, gem;
static AIMapper_Error import_error, free_error;

static AIMapper_Error acquire(const native_handle_t *handle, buffer_handle_t *out) {
    assert(handle == &raw);
    ++imports;
    if (!import_error)
        *out = &imported;
    return import_error;
}

static AIMapper_Error release(buffer_handle_t handle) {
    assert(handle == &imported);
    ++frees;
    return free_error;
}

int ps4_import_minigbm(int fd, const native_handle *buffer, ps4_import_result *result) {
    assert(fd == 9 && buffer == &imported);
    result->framebuffer = registration ? 0 : fb;
    result->cleanup_error = gem;
    return registration;
}

int ps4_remove_framebuffer(int fd, uint32_t framebuffer) {
    assert(fd == 9 && framebuffer >= 77);
    ++removes;
    return removal;
}

extern "C" int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 9);
    va_list args;
    va_start(args, op);
    if (op == DRM_IOCTL_MODE_SETCRTC) {
        auto *r = va_arg(args, drm_mode_crtc *);
        assert(r->crtc_id == 7 && r->fb_id == (r->mode_valid ? 101u : 0u));
    } else {
        assert(op == DRM_IOCTL_MODE_PAGE_FLIP);
        auto *r = va_arg(args, drm_mode_crtc_page_flip *);
        assert(r->crtc_id == 7 && r->fb_id == 102 && r->user_data == 2);
    }
    va_end(args);
    return 0;
}

int main() {
    AIMapper mapper = {};
    mapper.version = AIMAPPER_VERSION_5;
    mapper.v5.importBuffer = acquire;
    mapper.v5.freeBuffer = release;
    ps4_display display = {};
    ps4_client_target target = {};
    auto load = [&]() { return ps4_import_client_target(&target, &mapper, &raw, &display, 9); };
    auto drop = [&]() { return ps4_release_client_target(&target); };

    import_error = AIMAPPER_ERROR_NO_RESOURCES;
    assert(load() == -ENOMEM && !target.buffer && !frees);
    import_error = AIMAPPER_ERROR_NONE;
    assert(!load() && target.framebuffer == 77);
    assert(load() == -EBUSY && imports == 2);
    display.pending = 77;
    assert(drop() == -EBUSY);
    display.pending = 0;
    display.current = 77;
    assert(drop() == -EBUSY && !removes && !frees);
    display.current = 88;
    removal = -EIO;
    assert(drop() == -EIO && target.framebuffer == 77 && !frees);
    removal = 0;
    free_error = AIMAPPER_ERROR_BAD_BUFFER;
    assert(drop() == -EINVAL && !target.framebuffer && target.buffer);
    free_error = AIMAPPER_ERROR_NONE;
    assert(!drop() && !drop() && removes == 2 && frees == 2);

    mapper.version = AIMAPPER_VERSION_6;
    registration = -EOPNOTSUPP;
    assert(load() == registration && !target.buffer && frees == 3);
    free_error = AIMAPPER_ERROR_NO_RESOURCES;
    assert(load() == registration && target.buffer && target.cleanup_error == -ENOMEM);
    free_error = AIMAPPER_ERROR_NONE;
    assert(!drop() && frees == 5);
    registration = 0;
    gem = -EIO;
    assert(load() == -EIO && target.cleanup_error == gem && target.framebuffer == 77);
    assert(!drop() && removes == 3 && frees == 6);

    gem = 0;
    ps4_client_target slots[2] = {};
    ps4_target_cache cache = {};
    cache.mapper = &mapper;
    ps4_hdmi hdmi = {};
    hdmi.connector = 8;
    hdmi.display.crtc = 7;
    cache.display = &hdmi.display;
    drm_mode_modeinfo mode = {};
    mode.hdisplay = 1920;
    mode.vdisplay = 1080;
    mode.htotal = 2200;
    mode.vtotal = 1125;
    mode.clock = 148500;
    uint32_t retired = 0;
    cache.kms_fd = 9;
    cache.count = 2;
    cache.slots = slots;
    uint32_t out = 999;
    auto resolve = [&](int i, const native_handle *handle) {
        return ps4_resolve_target(&cache, i, handle, &out);
    };
    assert(resolve(-1, &raw) == -EINVAL && resolve(2, &raw) == -EINVAL);
    assert(resolve(0, nullptr) == -ENOENT && out == 999);
    fb = 101;
    assert(!resolve(0, &raw) && out == 101);
    int before = imports;
    assert(!resolve(0, nullptr) && out == 101 && imports == before);
    assert(ps4_present_hdmi(&hdmi, 9, &mode, 0, out, -1, 1, &retired) == 1);
    fb = 102;
    assert(!resolve(0, &raw) && out == 102);
    assert(!ps4_present_hdmi(&hdmi, 9, &mode, 0, out, -1, 2, &retired));
    fb = 103;
    assert(!resolve(0, &raw) && out == 103 && removes == 3);
    registration = -EINVAL;
    assert(resolve(0, &raw) == -EINVAL);
    assert(!resolve(0, nullptr) && out == 103);
    registration = 0;
    drm_event_vblank event = {};
    event.base.type = DRM_EVENT_FLIP_COMPLETE;
    event.base.length = sizeof(event);
    event.crtc_id = 7;
    event.user_data = 2;
    assert(ps4_complete_flip(&hdmi.display, &event, sizeof(event), &retired) == 1);
    assert(retired == 101);
    removal = -EIO;
    assert(ps4_collect_targets(&cache) == -EIO);
    removal = 0;
    assert(!ps4_collect_targets(&cache) && removes == 5);
    assert(ps4_clear_targets(&cache) == -EBUSY && removes == 6);
    assert(!ps4_disable_hdmi(&hdmi, 9, &retired) && retired == 102);
    assert(!ps4_clear_targets(&cache) && removes == 7);
    assert(!ps4_clear_targets(&cache) && removes == 7);

    fb = 104;
    gem = -EIO;
    assert(resolve(1, &raw) == -EIO && cache.connection_error == -EIO);
    before = imports;
    assert(resolve(1, &raw) == -EIO && imports == before);
    assert(!ps4_clear_targets(&cache) && removes == 8);
    cache.connection_error = 0;
    gem = 0;
    assert(!resolve(1, &raw));
    hdmi.display.pending = out;
    free_error = AIMAPPER_ERROR_NO_RESOURCES;
    assert(ps4_clear_closed_targets(&cache) == -ENOMEM);
    assert(!slots[1].framebuffer && slots[1].buffer && removes == 8);
    assert(resolve(1, &raw) == -ENODEV);
    free_error = AIMAPPER_ERROR_NONE;
    assert(!ps4_clear_closed_targets(&cache) && !slots[1].buffer && removes == 8);
}
