#include "../present.h"
#include <assert.h>
#include <drm.h>
#include <errno.h>
#include <stdarg.h>
#include <unistd.h>

static int failure, calls;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 7);
    va_list args;
    va_start(args, op);
    if (op == DRM_IOCTL_CRTC_QUEUE_SEQUENCE) {
        struct drm_crtc_queue_sequence *q = va_arg(args, struct drm_crtc_queue_sequence *);
        assert(q->crtc_id == 42 && q->sequence == 1 && (q->user_data == 20 || q->user_data == 22));
        assert(q->flags == (DRM_CRTC_SEQUENCE_RELATIVE | DRM_CRTC_SEQUENCE_NEXT_ON_MISS));
        va_end(args);
        return 0;
    }
    assert(op == DRM_IOCTL_MODE_SETCRTC);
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
    assert(!ps4_arm_vsync(d, 7, 20));
    assert(ps4_arm_vsync(d, 7, 21) == -EBUSY);
    struct drm_event_crtc_sequence vsync = {
        .base = {DRM_EVENT_CRTC_SEQUENCE, sizeof(vsync)}, .user_data = 19,
        .time_ns = 123456789, .sequence = 88,
    };
    assert(write(fds[1], &vsync, sizeof(vsync)) == sizeof(vsync));
    assert(!ps4_dispatch_flips(d, fds[0], &old) && d->vsync_pending);
    vsync.user_data = 20;
    assert(write(fds[1], &vsync, sizeof(vsync)) == sizeof(vsync));
    events[2] = events[1];
    assert(write(fds[1], events, sizeof(events)) == sizeof(events));
    assert(ps4_dispatch_flips(d, fds[0], &old) == 1);
    assert(old == 100 && !d->pending && d->current == 101);
    assert(!d->vsync_pending && d->vsync_timestamp_ns == vsync.time_ns && d->vsync_sequence == 88);
    ps4_cancel_vsync(d);
    assert(!d->vsync_timestamp_ns);
    assert(!ps4_arm_vsync(d, 7, 22));
    vsync.user_data = 22;
    ps4_cancel_vsync(d);
    assert(ps4_arm_vsync(d, 7, 21) == -EBUSY);
    assert(write(fds[1], &vsync, sizeof(vsync)) == sizeof(vsync));
    assert(!ps4_dispatch_flips(d, fds[0], &old));
    assert(!d->vsync_pending && !d->vsync_timestamp_ns);
    close(fds[1]);
    assert(ps4_dispatch_flips(d, fds[0], &old) == -EIO);
    close(fds[0]);
    failure = EACCES;
    assert(ps4_disable_hdmi(&h, 7, &old) == -EACCES);
    assert(old == 100 && h.connector == 3 && d->current == 101);
    failure = 0;
    assert(!ps4_disable_hdmi(&h, 7, &old));
    assert(old == 101 && !h.connector && !d->current && calls == 2);
    /* A CRTC still lit by fbcon before the first present is turned off. */
    h = (struct ps4_hdmi){.connector = 3, .display.crtc = 42};
    old = 17;
    assert(!ps4_disable_hdmi(&h, 7, &old));
    assert(!old && !h.connector && !h.display.crtc && calls == 3);
}
