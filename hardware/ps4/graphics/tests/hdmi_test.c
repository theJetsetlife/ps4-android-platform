#include "../present.h"
#include <assert.h>
#include <drm.h>
#include <errno.h>
#include <linux/sync_file.h>
#include <stdarg.h>

static int sets, flips, flip_error, set_error, disables, disable_error;
static int sample_active, sample_error;
static int64_t sample_timestamp;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    if (op == SYNC_IOC_FILE_INFO) {
        assert(fd == 5);
        errno = EINVAL;
        return -1;
    }
    assert(fd == 3);
    va_list ap;
    va_start(ap, op);
    if (op == DRM_IOCTL_CRTC_GET_SEQUENCE) {
        struct drm_crtc_get_sequence *r = va_arg(ap, struct drm_crtc_get_sequence *);
        assert(r->crtc_id == 7);
        r->active = sample_active;
        r->sequence = UINT64_C(1) << 40;
        r->sequence_ns = sample_timestamp;
        errno = sample_error;
    } else if (op == DRM_IOCTL_MODE_SETCRTC) {
        struct drm_mode_crtc *r = va_arg(ap, struct drm_mode_crtc *);
        if (!r->mode_valid) {
            assert(!r->count_connectors && !r->fb_id && r->crtc_id == 7);
            ++disables;
            va_end(ap);
            errno = disable_error;
            return errno ? -1 : 0;
        }
        assert(r->count_connectors == 1 && r->crtc_id == 7);
        assert(*(uint32_t *)(uintptr_t)r->set_connectors_ptr == 8);
        assert(r->mode_valid && r->mode.hdisplay == 1920 && r->fb_id);
        ++sets;
        errno = set_error;
    } else {
        assert(op == DRM_IOCTL_MODE_PAGE_FLIP);
        ++flips;
        errno = flip_error;
    }
    va_end(ap);
    return errno ? -1 : 0;
}

int main(void) {
    uint64_t sequence = 9;
    int64_t timestamp = 9;
    assert(ps4_sample_vsync(3, 7, &sequence, &timestamp) == -EAGAIN);
    sample_active = 1;
    assert(ps4_sample_vsync(3, 7, &sequence, &timestamp) == -EAGAIN);
    sample_error = EOPNOTSUPP;
    assert(ps4_sample_vsync(3, 7, &sequence, &timestamp) == -EOPNOTSUPP);
    assert(sequence == 9 && timestamp == 9);
    sample_error = 0;
    sample_timestamp = INT64_C(123456789000);
    assert(!ps4_sample_vsync(3, 7, &sequence, &timestamp));
    assert(sequence == (UINT64_C(1) << 40) && timestamp == sample_timestamp);

    struct drm_mode_modeinfo m[3] = {
        {.hdisplay = 1920, .vdisplay = 1080, .clock = 148500,
         .htotal = 2200, .vtotal = 1125},
    };
    m[1] = m[2] = m[0];
    m[1].clock = 148352;
    m[1].type = DRM_MODE_TYPE_PREFERRED;
    m[2].flags = DRM_MODE_FLAG_INTERLACE;
    m[2].type = DRM_MODE_TYPE_PREFERRED;
    int32_t period = 0;
    assert(!ps4_vsync_period(&m[0], &period) && period == 16666667);
    assert(!ps4_vsync_period(&m[1], &period) && period == 16683294);
    assert(ps4_vsync_period(&m[2], &period) == -EINVAL && period == 16683294);
    struct drm_mode_modeinfo slow = m[0];
    slow.clock = 1;
    assert(ps4_vsync_period(&slow, &period) == -ERANGE);
    uint32_t i = 42;
    assert(ps4_select_mode(m, 3, 1280, 720, &i) == -ENOENT && i == 42);
    assert(!ps4_select_mode(m, 3, 1920, 1080, &i) && i == 1);
    m[1].hdisplay = 1280;
    m[1].vdisplay = 720;
    assert(!ps4_select_mode(m, 3, 0, 0, &i) && i == 1);
    assert(!ps4_select_mode(m, 3, 1920, 1080, &i) && i == 0);
    assert(ps4_select_mode(m, 3, 0, 1080, &i) == -EINVAL);
    m[1].type = 0;
    assert(!ps4_select_mode(m, 3, 0, 0, &i) && i == 0);
    assert(!ps4_select_mode(m, 3, 1920, 1080, &i) && i == 0);

    struct ps4_hdmi h = {.display.crtc = 7, .connector = 8};
    uint32_t old = 42;
    assert(ps4_present_hdmi(&h, 3, m, 0, 10, -1, 1, &old) == 1);
    assert(!old && sets == 1 && !flips && h.display.current == 10 && !disables);
    assert(ps4_present_hdmi(&h, 3, m, 0, 11, 5, 2, &old) == -EINVAL);
    assert(!flips && sets == 1);
    flip_error = EBUSY;
    assert(ps4_present_hdmi(&h, 3, m, 0, 11, -1, 2, &old) == -EBUSY);
    assert(flips == 1 && sets == 1);
    flip_error = EINVAL;
    set_error = EIO;
    assert(ps4_present_hdmi(&h, 3, m, 0, 11, -1, 2, &old) == -EIO);
    assert(!h.synchronous && h.display.current == 10 && !old);
    set_error = 0;
    assert(ps4_present_hdmi(&h, 3, m, 0, 11, -1, 2, &old) == 1);
    assert(!h.synchronous && old == 10 && flips == 3 && sets == 3);
    /* A rejected flip falls back for one frame only. The next frame tries
     * an event flip again. */
    assert(ps4_present_hdmi(&h, 3, m, 0, 12, -1, 3, &old) == 1);
    assert(!h.synchronous && old == 11 && flips == 4 && sets == 4);
    /* A caller-forced synchronous output never submits a flip. */
    h.synchronous = 1;
    flip_error = 0;
    assert(ps4_present_hdmi(&h, 3, m, 0, 12, -1, 4, &old) == 1);
    assert(!old && flips == 4 && sets == 5);
    h.synchronous = 0;
    h.display.last_cookie = 3; /* Reuse the original cookie sequence. */
    assert(ps4_present_hdmi(&h, 3, m, 1, 13, -1, 4, &old) == 1);
    assert(old == 12 && flips == 4);
    assert(!ps4_present_hdmi(&h, 3, m, 0, 14, -1, 5, &old));
    assert(h.display.pending == 14 && h.display.current == 13);
    assert(ps4_present_hdmi(&h, 3, m, 1, 15, -1, 6, &old) == -EBUSY);
    struct drm_event_vblank event = {
        .base = {DRM_EVENT_FLIP_COMPLETE, sizeof(event)}, .user_data = 5,
    };
    assert(ps4_complete_flip(&h.display, &event, sizeof(event), &old) == 1 && old == 13);
    assert(ps4_present_hdmi(&h, 3, m, 0, 14, 5, 6, &old) == -EINVAL);
    assert(!ps4_present_hdmi(&h, 3, m, 0, 14, -1, 6, &old));
    event.user_data = 6;
    assert(ps4_complete_flip(&h.display, &event, sizeof(event), &old) == 1);
    assert(!old && h.display.current == 14 && !h.display.pending);
    flip_error = EINVAL;
    assert(ps4_present_hdmi(&h, 3, m, 0, 14, -1, 7, &old) == 1);
    assert(!old && h.display.current == 14 && !h.synchronous);
    flip_error = 0;
    assert(!ps4_present_hdmi(&h, 3, m, 0, 15, -1, 8, &old));
    assert(h.display.pending == 15 && h.display.current == 14);

    struct ps4_hdmi boot = {.display.crtc = 7, .connector = 8, .inherited_crtc = 1};
    int prior = sets;
    old = 42;
    assert(ps4_present_hdmi(&boot, 3, m, 0, 16, 5, 1, &old) == -EINVAL);
    assert(!disables && boot.inherited_crtc && sets == prior);
    disable_error = EBUSY;
    assert(ps4_present_hdmi(&boot, 3, m, 0, 16, -1, 1, &old) == -EBUSY);
    assert(disables == 1 && boot.inherited_crtc && !boot.display.current && old == 42);
    disable_error = 0;
    set_error = EIO;
    assert(ps4_present_hdmi(&boot, 3, m, 0, 16, -1, 1, &old) == -EIO);
    assert(disables == 2 && !boot.inherited_crtc && !boot.display.last_cookie && old == 42);
    set_error = 0;
    assert(ps4_present_hdmi(&boot, 3, m, 0, 16, -1, 1, &old) == 1);
    assert(!old && boot.display.current == 16 && sets == prior + 2);
    assert(!ps4_present_hdmi(&boot, 3, m, 0, 17, -1, 2, &old));
    assert(disables == 2 && boot.display.pending == 17);
}
