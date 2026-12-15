#include "../present.h"
#include <assert.h>
#include <drm.h>
#include <errno.h>
#include <stdarg.h>
#include <unistd.h>

static int failure, calls;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 7 && op == DRM_IOCTL_MODE_SETCRTC);
    va_list args;
    va_start(args, op);
    struct drm_mode_crtc *c = va_arg(args, struct drm_mode_crtc *);
    assert(c->crtc_id == 42 && !c->fb_id && !c->mode_valid && !c->count_connectors);
    va_end(args);
    ++calls;
    errno = failure;
    return failure ? -1 : 0;
}

int main(void) {
    int fds[2];
    assert(!pipe(fds));
    struct ps4_hdmi h = {.connector = 3, .display = {
        .crtc = 42, .current = 100, .pending = 101, .last_cookie = 9}};
    uint32_t old = 17;
    struct ps4_display *d = &h.display;
    assert(ps4_disable_hdmi(&h, 7, &old) == -EBUSY && !calls);
    assert(ps4_dispatch_flips(d, fds[0], &old) == -EAGAIN);
    struct drm_event_vblank events[3] = {
        {.base = {DRM_EVENT_FLIP_COMPLETE, sizeof(events[0])}, .user_data = 8},
        {.base = {DRM_EVENT_FLIP_COMPLETE, sizeof(events[0])}, .user_data = 9,
         .crtc_id = 42},
        {.base = {DRM_EVENT_VBLANK, 0}},
    };
    assert(write(fds[1], events, sizeof(events)) == sizeof(events));
    assert(ps4_dispatch_flips(d, fds[0], &old) == -EPROTO);
    assert(old == 17 && d->current == 100 && d->pending == 101);
    events[2] = events[1];
    assert(write(fds[1], events, sizeof(events)) == sizeof(events));
    assert(ps4_dispatch_flips(d, fds[0], &old) == 1);
    assert(old == 100 && !d->pending && d->current == 101);
    close(fds[1]);
    assert(ps4_dispatch_flips(d, fds[0], &old) == -EIO);
    close(fds[0]);
    failure = EACCES;
    assert(ps4_disable_hdmi(&h, 7, &old) == -EACCES);
    assert(old == 100 && h.connector == 3 && d->current == 101);
    failure = 0;
    assert(!ps4_disable_hdmi(&h, 7, &old));
    assert(old == 101 && !h.connector && !d->current && calls == 2);
}
