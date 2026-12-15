#include "../present.h"
#include <assert.h>
#include <drm.h>
#include <errno.h>
#include <linux/sync_file.h>
#include <stdarg.h>

static int status, reject, flips;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    va_list args;
    va_start(args, op);
    if (op == SYNC_IOC_FILE_INFO) {
        assert(fd == 4);
        struct sync_file_info *info = va_arg(args, struct sync_file_info *);
        assert(!info->num_fences && !info->sync_fence_info);
        info->status = status;
    } else {
        assert(op == DRM_IOCTL_MODE_PAGE_FLIP && fd == 3);
        struct drm_mode_crtc_page_flip *r =
                va_arg(args, struct drm_mode_crtc_page_flip *);
        assert(r->crtc_id == 7 && r->fb_id == 12 && r->user_data == 99);
        assert(r->flags == DRM_MODE_PAGE_FLIP_EVENT && !r->reserved);
        ++flips;
    }
    va_end(args);
    errno = EIO;
    return reject ? -1 : 0;
}

int main(void) {
    struct ps4_display d = {.crtc = 7, .current = 11};
    assert(ps4_queue_flip(&d, 3, 12, 4, 99) == -EAGAIN);
    status = -ECANCELED;
    assert(ps4_queue_flip(&d, 3, 12, 4, 99) == -ECANCELED);
    assert(!flips);
    reject = 1;
    assert(ps4_queue_flip(&d, 3, 12, 4, 99) == -EIO && !flips);
    assert(ps4_queue_flip(&d, 3, 12, -1, 99) == -EIO && flips == 1);
    assert(d.current == 11 && !d.pending && !d.last_cookie);

    reject = 0;
    status = 1;
    assert(!ps4_queue_flip(&d, 3, 12, 4, 99));
    assert(ps4_queue_flip(&d, 3, 13, -1, 100) == -EBUSY && flips == 2);
    uint32_t retired = 0;
    struct drm_event_vblank e = {
        .base = {.type = DRM_EVENT_VBLANK, .length = sizeof(e)},
        .user_data = 99, .crtc_id = 7,
    };
    assert(!ps4_complete_flip(&d, &e, sizeof(e), &retired));
    e.base.type = DRM_EVENT_FLIP_COMPLETE;
    assert(ps4_complete_flip(&d, &e, sizeof(e)-1, &retired) == -EINVAL);
    e.crtc_id = 8;
    assert(!ps4_complete_flip(&d, &e, sizeof(e), &retired));
    e.crtc_id = 0;
    e.user_data = 98;
    assert(!ps4_complete_flip(&d, &e, sizeof(e), &retired));
    assert(!retired && d.current == 11 && d.pending == 12);
    e.user_data = 99;
    e.tv_usec = 1000000;
    assert(ps4_complete_flip(&d, &e, sizeof(e), &retired) == -EPROTO);
    assert(!d.completed_flip_cookie && !retired && d.pending == 12);
    e.tv_sec = 5;
    e.tv_usec = 125;
    assert(ps4_complete_flip(&d, &e, sizeof(e), &retired) == 1);
    assert(retired == 11 && d.current == 12 && !d.pending);
    assert(d.completed_flip_cookie == 99 && d.completed_flip_timestamp_ns == INT64_C(5000125000));
    assert(!ps4_complete_flip(&d, &e, sizeof(e), &retired));
    assert(ps4_queue_flip(&d, 3, 11, -1, 99) == -EINVAL);
}
