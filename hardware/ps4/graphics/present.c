#include "present.h"
#include <drm.h>
#include <errno.h>
#include <linux/sync_file.h>
#include <string.h>
#include <sys/ioctl.h>

int ps4_queue_flip(struct ps4_display *d, int fd, uint32_t fb, int fence,
                   uint64_t cookie) {
    if (!d || !d->crtc || !d->current || fd < 0 || !fb || fence < -1)
        return -EINVAL;
    if (d->pending)
        return -EBUSY;
    if (cookie <= d->last_cookie || fb == d->current)
        return -EINVAL;

    if (fence >= 0) {
        struct sync_file_info info = {0};
        if (ioctl(fence, SYNC_IOC_FILE_INFO, &info) < 0)
            return -errno;
        if (info.status <= 0)
            return info.status < 0 ? info.status : -EAGAIN;
    }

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
    *retired = d->current;
    d->current = d->pending;
    d->pending = 0;
    return 1;
}
