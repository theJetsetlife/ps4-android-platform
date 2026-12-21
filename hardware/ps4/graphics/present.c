#include "present.h"
#include <drm.h>
#include <errno.h>
#include <linux/sync_file.h>
#include <poll.h>
#include <unistd.h>
#include <string.h>
#include <sys/ioctl.h>

static int acquire_ready(int fence) {
    if (fence >= 0) {
        struct sync_file_info info = {0};
        if (ioctl(fence, SYNC_IOC_FILE_INFO, &info) < 0)
            return -errno;
        if (info.status <= 0)
            return info.status < 0 ? info.status : -EAGAIN;
    }

    return 0;
}

static int submit_flip(struct ps4_display *d, int fd, uint32_t fb, uint64_t cookie) {
    struct drm_mode_crtc_page_flip request = {
        .crtc_id = d->crtc, .fb_id = fb, .flags = DRM_MODE_PAGE_FLIP_EVENT,
        .user_data = cookie,
    };
    if (ioctl(fd, DRM_IOCTL_MODE_PAGE_FLIP, &request) < 0)
        return -errno;
    d->pending = fb;
    d->last_cookie = cookie;
    return 0;
}

int ps4_queue_flip(struct ps4_display *d, int fd, uint32_t fb, int fence,
                   uint64_t cookie) {
    if (!d || !d->crtc || !d->current || fd < 0 || !fb || fence < -1)
        return -EINVAL;
    if (d->pending)
        return -EBUSY;
    if (cookie <= d->last_cookie)
        return -EINVAL;

    int status = acquire_ready(fence);
    return status ? status : submit_flip(d, fd, fb, cookie);
}

int ps4_complete_flip(struct ps4_display *d, const void *event, uint32_t bytes,
                      uint32_t *retired) {
    struct drm_event header;
    if (!d || !event || !retired || bytes < sizeof(header))
        return -EINVAL;
    memcpy(&header, event, sizeof(header));
    if (header.length != bytes)
        return -EINVAL;
    if (header.type != DRM_EVENT_FLIP_COMPLETE)
        return 0;

    struct drm_event_vblank flip;
    if (bytes < sizeof(flip))
        return -EINVAL;
    memcpy(&flip, event, sizeof(flip));
    /* Older drivers leave crtc_id zero. The cookie must still match. */
    if (!d->pending || flip.user_data != d->last_cookie ||
        (flip.crtc_id && flip.crtc_id != d->crtc))
        return 0;
    if (flip.tv_usec >= 1000000)
        return -EPROTO;
    d->completed_flip_cookie = flip.user_data;
    d->completed_flip_timestamp_ns = (int64_t)flip.tv_sec * 1000000000 +
                                     (int64_t)flip.tv_usec * 1000;
    *retired = d->current == d->pending ? 0 : d->current;
    d->current = d->pending;
    d->pending = 0;
    return 1;
}

static int progressive_mode(const struct drm_mode_modeinfo *mode) {
    return mode && mode->hdisplay && mode->vdisplay && mode->clock &&
           mode->htotal >= mode->hdisplay && mode->vtotal >= mode->vdisplay &&
           mode->vscan <= 1 &&
           !(mode->flags & (DRM_MODE_FLAG_INTERLACE | DRM_MODE_FLAG_DBLSCAN |
                            DRM_MODE_FLAG_3D_MASK));
}

int ps4_vsync_period(const struct drm_mode_modeinfo *mode, int32_t *period_ns) {
    if (!period_ns || !progressive_mode(mode))
        return -EINVAL;
    uint64_t cycles_ns = (uint64_t)mode->htotal * mode->vtotal * 1000000;
    uint64_t period = (cycles_ns + mode->clock / 2) / mode->clock;
    if (!period || period > INT32_MAX)
        return -ERANGE;
    *period_ns = (int32_t)period;
    return 0;
}

int ps4_select_mode(const struct drm_mode_modeinfo *modes, uint32_t count,
                    uint32_t width, uint32_t height, uint32_t *index) {
    if (!modes || (!width != !height) || !index)
        return -EINVAL;
    uint32_t best = count;
    for (uint32_t i = 0; i < count; ++i) {
        const struct drm_mode_modeinfo *m = &modes[i];
        if (!progressive_mode(m) ||
            (width && (m->hdisplay != width || m->vdisplay != height)))
            continue;
        if (best != count) {
            const struct drm_mode_modeinfo *old = &modes[best];
            if ((old->type ^ m->type) & DRM_MODE_TYPE_PREFERRED) {
                if (old->type & DRM_MODE_TYPE_PREFERRED)
                    continue;
            } else {
                uint32_t area = (uint32_t)m->hdisplay * m->vdisplay;
                uint32_t old_area = (uint32_t)old->hdisplay * old->vdisplay;
                if (area < old_area)
                    continue;
                if (area == old_area &&
                    (uint64_t)m->clock * old->htotal * old->vtotal <=
                    (uint64_t)old->clock * m->htotal * m->vtotal)
                    continue;
            }
        }
        best = i;
    }
    if (best == count)
        return -ENOENT;
    *index = best;
    return 0;
}

int ps4_present_hdmi(struct ps4_hdmi *output, int fd,
                     const struct drm_mode_modeinfo *mode, int mode_changed,
                     uint32_t fb, int fence, uint64_t cookie, uint32_t *retired) {
    if (!output || !output->connector || !mode || !retired || !fb ||
        !output->display.crtc || fd < 0 || fence < -1)
        return -EINVAL;
    struct ps4_display *d = &output->display;
    if (d->pending)
        return -EBUSY;
    if (cookie <= d->last_cookie)
        return -EINVAL;
    uint32_t index;
    int status = ps4_select_mode(mode, 1, mode->hdisplay, mode->vdisplay, &index);
    if (status)
        return status;
    status = acquire_ready(fence);
    if (status)
        return status;

    /* A live boot-console route can leave HDMI vertically wrapped even
     * with a zero viewport origin. Start the first Android modeset from
     * a disabled CRTC, only once the new frame is ready. Never disable an
     * Android-owned framebuffer for a flip fallback or reconfiguration. */
    if (output->inherited_crtc && !d->current && !d->last_cookie) {
        struct drm_mode_crtc off = {.crtc_id = d->crtc};
        if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &off) < 0)
            return -errno;
        output->inherited_crtc = 0;
    }

    if (d->current && !mode_changed && !output->synchronous) {
        status = submit_flip(d, fd, fb, cookie);
        if (status != -EINVAL)
            return status;
        /* DRM also returns -EINVAL for per-frame reasons, such as a flip that
         * changes the framebuffer format or a failed atomic check. Fall back
         * to a modeset for this frame only and try an event flip again next
         * time, so one transient rejection does not disable flips. */
    }
    struct drm_mode_crtc request = {
        .set_connectors_ptr = (uintptr_t)&output->connector,
        .count_connectors = 1, .crtc_id = d->crtc, .fb_id = fb,
        .mode_valid = 1, .mode = *mode,
    };
    if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &request) < 0)
        return -errno;
    *retired = d->current == fb ? 0 : d->current;
    d->current = fb;
    d->last_cookie = cookie;
    return 1;
}

int ps4_dispatch_flips(struct ps4_display *d, int fd, uint32_t *retired) {
    if (!d || fd < 0 || !retired)
        return -EINVAL;
    struct pollfd p = {.fd = fd, .events = POLLIN};
    if (poll(&p, 1, 0) < 0)
        return -errno;
    if (!(p.revents & POLLIN)) {
        if (p.revents & POLLNVAL)
            return -EBADF;
        return p.revents & (POLLERR | POLLHUP) ? -EIO : -EAGAIN;
    }

    /* DRM returns complete records. Commit retirement only after validating
     * the entire batch. There can be only one outstanding flip. */
    unsigned char data[4096];
    ssize_t bytes = read(fd, data, sizeof(data));
    if (bytes < 0)
        return -errno;
    if (!bytes)
        return -EIO;
    struct ps4_display next = *d;
    uint32_t old = 0;
    int completed = 0;
    for (size_t offset = 0; offset < (size_t)bytes;) {
        struct drm_event header;
        size_t left = (size_t)bytes - offset;
        if (left < sizeof(header))
            return -EPROTO;
        memcpy(&header, data + offset, sizeof(header));
        if (header.length < sizeof(header) || header.length > left)
            return -EPROTO;
        if (header.type == DRM_EVENT_CRTC_SEQUENCE) {
            struct drm_event_crtc_sequence event;
            if (header.length < sizeof(event))
                return -EPROTO;
            memcpy(&event, data + offset, sizeof(event));
            if (next.vsync_pending && event.user_data == next.vsync_cookie) {
                if (!next.vsync_discard) {
                    if (event.time_ns <= 0)
                        return -EPROTO;
                    next.vsync_sequence = event.sequence;
                    next.vsync_timestamp_ns = event.time_ns;
                }
                next.vsync_pending = 0;
                next.vsync_discard = 0;
            }
        }
        int result = ps4_complete_flip(&next, data + offset, header.length, &old);
        if (result < 0)
            return -EPROTO;
        completed |= result;
        offset += header.length;
    }
    *d = next;
    if (completed)
        *retired = old;
    return completed;
}

int ps4_disable_hdmi(struct ps4_hdmi *output, int fd, uint32_t *retired) {
    if (!output || !output->connector || !output->display.crtc || fd < 0 || !retired)
        return -EINVAL;
    if (output->display.pending)
        return -EBUSY;
    /* Discovery can route to a CRTC that another client (fbcon or a boot
     * splash) left lit, before this output presented anything. Always turn
     * the CRTC off. This is idempotent for a CRTC that is already off. */
    struct drm_mode_crtc request = {.crtc_id = output->display.crtc};
    if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &request) < 0)
        return -errno;
    *retired = output->display.current;
    *output = (struct ps4_hdmi){0};
    return 0;
}

int ps4_sample_vsync(int fd, uint32_t crtc, uint64_t *sequence, int64_t *timestamp_ns) {
    if (fd < 0 || !crtc || !sequence || !timestamp_ns)
        return -EINVAL;
    struct drm_crtc_get_sequence sample = {.crtc_id = crtc};
    if (ioctl(fd, DRM_IOCTL_CRTC_GET_SEQUENCE, &sample) < 0)
        return -errno;
    if (!sample.active || sample.sequence_ns <= 0)
        return -EAGAIN;
    *sequence = sample.sequence;
    *timestamp_ns = sample.sequence_ns;
    return 0;
}

int ps4_arm_vsync(struct ps4_display *display, int fd, uint64_t cookie) {
    if (!display || !display->crtc || fd < 0 || !cookie)
        return -EINVAL;
    if (display->vsync_pending || display->vsync_timestamp_ns)
        return -EBUSY;
    struct drm_crtc_queue_sequence request = {
        .crtc_id = display->crtc,
        .flags = DRM_CRTC_SEQUENCE_RELATIVE | DRM_CRTC_SEQUENCE_NEXT_ON_MISS,
        .sequence = 1,
        .user_data = cookie,
    };
    if (ioctl(fd, DRM_IOCTL_CRTC_QUEUE_SEQUENCE, &request) < 0)
        return -errno;
    display->vsync_cookie = cookie;
    display->vsync_pending = 1;
    return 0;
}

void ps4_cancel_vsync(struct ps4_display *display) {
    display->vsync_timestamp_ns = 0;
    display->vsync_discard = display->vsync_pending;
}
