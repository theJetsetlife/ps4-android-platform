#include "../scanout.h"
#include <assert.h>
#include <errno.h>
#include <drm.h>
#include <drm_fourcc.h>
#include <stdarg.h>

static int calls, failed;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 9);
    ++calls;
    va_list ap;
    va_start(ap, op);
    if (op == DRM_IOCTL_MODE_ADDFB2) {
        struct drm_mode_fb_cmd2 *r = va_arg(ap, struct drm_mode_fb_cmd2 *);
        assert(r->handles[0] == 7 && !r->handles[1]);
        assert(r->width == 32 && r->height == 2 && r->pitches[0] == 256);
        assert(r->offsets[0] == 16 && r->pixel_format == DRM_FORMAT_XRGB8888);
        assert(r->flags == DRM_MODE_FB_MODIFIERS && !r->modifier[0]);
        r->fb_id = 25;
    } else {
        assert(op == DRM_IOCTL_MODE_RMFB && *va_arg(ap, uint32_t *) == 25);
    }
    va_end(ap);
    errno = EIO;
    return failed ? -1 : 0;
}

int main(void) {
    struct ps4_scanout_buffer b = {7, 32, 2, 256, 16, DRM_FORMAT_XRGB8888, 0, 399};
    uint32_t id = 42;
    assert(ps4_register_framebuffer(9, &b, &id) == -EINVAL);
    b.allocation_bytes++;
    b.width = UINT32_MAX;
    assert(ps4_register_framebuffer(9, &b, &id) == -EINVAL);
    b.width = 32;
    b.modifier = DRM_FORMAT_MOD_INVALID;
    assert(ps4_register_framebuffer(9, &b, &id) == -EOPNOTSUPP);
    b.modifier = DRM_FORMAT_MOD_LINEAR;
    assert(!calls && id == 42);
    failed = 1;
    assert(ps4_register_framebuffer(9, &b, &id) == -EIO && id == 42);
    failed = 0;
    assert(!ps4_register_framebuffer(9, &b, &id) && id == 25);
    assert(!ps4_remove_framebuffer(9, id));
    failed = 1;
    assert(ps4_remove_framebuffer(9, id) == -EIO && calls == 4);
}
