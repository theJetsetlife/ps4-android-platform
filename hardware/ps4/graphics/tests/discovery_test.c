#include "../present.h"
#include <assert.h>
#include <drm.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#include <string.h>

static const char *driver = "amdgpu";
static int two_hdmi;

static enum { FREE, BOUND, BUSY, UNPLUG, GROW, NONE, DENIED, RESIZE } scenario;

static int opening, opened_fd, master_error;

int __wrap_ioctl(int fd, unsigned long request, ...) {
    if (opening)
        opened_fd = fd;
    else
        assert(fd == 7);
    if (request == DRM_IOCTL_SET_MASTER) {
        assert(opening);
        errno = master_error;
        return master_error ? -1 : 0;
    }
    va_list args;
    va_start(args, request);
    if (request == DRM_IOCTL_VERSION) {
        struct drm_version *v = va_arg(args, struct drm_version *);
        size_t len = strlen(driver);
        memcpy(v->name, driver, len < v->name_len ? len : v->name_len);
        v->name_len = len;
    } else if (request == DRM_IOCTL_MODE_GETRESOURCES) {
        struct drm_mode_card_res *r = va_arg(args, struct drm_mode_card_res *);
        if (r->count_crtcs) {
            assert(!r->count_fbs && !r->count_encoders);
            uint32_t *ids = (void *)(uintptr_t)r->connector_id_ptr;
            uint32_t *crtcs = (void *)(uintptr_t)r->crtc_id_ptr;
            ids[0] = 11;
            ids[1] = 12;
            crtcs[0] = 42;
            crtcs[1] = 90;
            if (scenario == RESIZE)
                ++r->count_connectors;
        } else {
            r->count_connectors = r->count_crtcs = 2;
            r->count_fbs = r->count_encoders = 1;
        }
    } else if (request == DRM_IOCTL_MODE_GETCONNECTOR) {
        struct drm_mode_get_connector *s = va_arg(args, struct drm_mode_get_connector *);
        s->connection = scenario == NONE ? 2 : 1;
        s->connector_type = (s->connector_id == 12 || two_hdmi) ? DRM_MODE_CONNECTOR_HDMIA :
                                                   DRM_MODE_CONNECTOR_DisplayPort;
        if (!s->count_modes) {
            s->count_props = 4;
            s->count_modes = s->count_encoders = 1;
        } else {
            assert(!s->count_props && (s->connector_id == 12 || two_hdmi));
            s->encoder_id = 17;
            *(uint32_t *)(uintptr_t)s->encoders_ptr = 17;
            *(struct drm_mode_modeinfo *)(uintptr_t)s->modes_ptr =
                (struct drm_mode_modeinfo){.hdisplay = s->connector_id == 12 ? 1920 : 1280, .vdisplay = 1080,
                    .htotal = 2200, .vtotal = 1125, .clock = 148500};
            if (scenario == UNPLUG)
                s->connection = 2;
            if (scenario == GROW)
                ++s->count_modes;
        }
    } else if (request == DRM_IOCTL_MODE_GETENCODER) {
        struct drm_mode_get_encoder *e = va_arg(args, struct drm_mode_get_encoder *);
        assert(e->encoder_id == 17);
        e->possible_crtcs = 3;
        if (scenario == BOUND)
            e->crtc_id = 42;
        if (scenario == DENIED) {
            va_end(args);
            errno = EACCES;
            return -1;
        }
    } else {
        assert(request == DRM_IOCTL_MODE_GETCRTC && scenario != BOUND);
        struct drm_mode_crtc *c = va_arg(args, struct drm_mode_crtc *);
        c->mode_valid = c->crtc_id == 42 || scenario == BUSY;
    }
    va_end(args);
    return 0;
}

int main(void) {
    scenario = FREE;
    assert(ps4_probe_connection(7, 12) == 1);
    scenario = NONE;
    assert(ps4_probe_connection(7, 12) == 0);
    assert(ps4_probe_connection(7, 11) == -ENODEV);
    struct ps4_hdmi rejected = {.connector = 99};
    struct drm_mode_modeinfo untouched = {.clock = 123};
    driver = "virtio_gpu";
    assert(ps4_discover_amdgpu_hdmi(7, 1920, 1080, &rejected, &untouched) == -ENODEV);
    assert(rejected.connector == 99 && untouched.clock == 123);
    driver = "amdgpu";
    const int expected[] = {0, 0, -EBUSY, -EAGAIN, -EAGAIN, -ENODEV, -EACCES, -EAGAIN};
    for (scenario = FREE; scenario <= RESIZE; ++scenario) {
        struct ps4_hdmi output = {.connector = 99, .display.pending = 3};
        struct drm_mode_modeinfo mode = {.clock = 123};
        assert(ps4_discover_amdgpu_hdmi(7, 1920, 1080, &output, &mode) == expected[scenario]);
        if (expected[scenario]) {
            assert(output.connector == 99 && output.display.pending == 3 && mode.clock == 123);
        } else {
            assert(output.connector == 12 && !output.display.pending && mode.clock == 148500);
            assert(output.display.crtc == (scenario == BOUND ? 42u : 90u));
            assert(output.inherited_crtc == (scenario == BOUND));
        }
    }
    opening = 1;
    two_hdmi = 1;
    scenario = FREE;
    master_error = EACCES;
    assert(ps4_open_hdmi("/dev/null", 1920, 1080, &rejected, &untouched) == -EACCES);
    assert(rejected.connector == 99 && untouched.clock == 123);
    assert(fcntl(opened_fd, F_GETFD) == -1 && errno == EBADF);
    master_error = 0;
    two_hdmi = 0;
    int fd = ps4_open_hdmi("/dev/null", 0, 0, &rejected, &untouched);
    assert(fd >= 0 && fd == opened_fd && rejected.connector == 12);
    assert(fcntl(fd, F_GETFD) & FD_CLOEXEC);
    assert(fcntl(fd, F_GETFL) & O_NONBLOCK);
    assert(!close(fd));
}
