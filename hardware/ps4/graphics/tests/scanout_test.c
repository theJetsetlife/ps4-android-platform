#include "../scanout.h"
#include <assert.h>
#include <errno.h>
#include <drm.h>
#include <drm_fourcc.h>
#include <stdarg.h>

static int calls, failed, imported, closes;
static unsigned long fail_op;
/* Simulate a driver with fb_modifiers_not_supported. */
static int reject_modifiers, cap_value, cap_error, caps, plain_adds;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 9);
    ++calls;
    va_list ap;
    va_start(ap, op);
    if (op == DRM_IOCTL_PRIME_FD_TO_HANDLE) {
        struct drm_prime_handle *r = va_arg(ap, struct drm_prime_handle *);
        assert(!imported && r->fd == 13 && !r->flags);
        r->handle = 7;
        imported = op != fail_op;
    } else if (op == DRM_IOCTL_GEM_CLOSE) {
        struct drm_gem_close *r = va_arg(ap, struct drm_gem_close *);
        assert(imported && r->handle == 7);
        imported = 0;
        ++closes;
    } else if (op == DRM_IOCTL_MODE_ADDFB2) {
        struct drm_mode_fb_cmd2 *r = va_arg(ap, struct drm_mode_fb_cmd2 *);
        assert(r->handles[0] == 7 && !r->handles[1]);
        assert(r->width == 32 && r->height == 2 && r->pitches[0] == 256);
        assert(r->offsets[0] == 16 && r->pixel_format == DRM_FORMAT_XRGB8888);
        assert(!r->modifier[0] && !r->modifier[1]);
        if (r->flags == DRM_MODE_FB_MODIFIERS && reject_modifiers) {
            va_end(ap);
            errno = EINVAL;
            return -1;
        }
        assert(r->flags == DRM_MODE_FB_MODIFIERS || (!r->flags && reject_modifiers));
        plain_adds += !r->flags;
        r->fb_id = 25;
    } else if (op == DRM_IOCTL_GET_CAP) {
        struct drm_get_cap *r = va_arg(ap, struct drm_get_cap *);
        assert(r->capability == DRM_CAP_ADDFB2_MODIFIERS && !r->value);
        r->value = cap_value;
        ++caps;
        va_end(ap);
        errno = cap_error;
        return cap_error ? -1 : 0;
    } else {
        assert(op == DRM_IOCTL_MODE_RMFB && *va_arg(ap, uint32_t *) == 25);
    }
    va_end(ap);
    errno = EIO;
    return (failed || op == fail_op) ? -1 : 0;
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

    failed = 0;
    struct ps4_import_result result;
    assert(ps4_import_framebuffer(9, 13, &b, &result) == -EINVAL && calls == 4);
    b.handle = 0;
    fail_op = DRM_IOCTL_PRIME_FD_TO_HANDLE;
    assert(ps4_import_framebuffer(9, 13, &b, &result) == -EIO);
    assert(!result.framebuffer && !result.cleanup_error && !closes && calls == 5);
    fail_op = DRM_IOCTL_MODE_ADDFB2;
    assert(ps4_import_framebuffer(9, 13, &b, &result) == -EIO);
    assert(!result.framebuffer && !result.cleanup_error && closes == 1);
    fail_op = 0;
    for (int i = 0; i < 2; ++i) {
        assert(!ps4_import_framebuffer(9, 13, &b, &result));
        assert(result.framebuffer == 25 && !result.cleanup_error && !imported);
        assert(!ps4_remove_framebuffer(9, result.framebuffer));
    }
    assert(!b.handle && closes == 3);
    fail_op = DRM_IOCTL_GEM_CLOSE;
    assert(!ps4_import_framebuffer(9, 13, &b, &result));
    assert(result.framebuffer == 25 && result.cleanup_error == -EIO && closes == 4);

    /* Driver without modifier support: linear buffers use the implicit
     * layout. A reported capability or a failed query keeps -EINVAL. */
    fail_op = 0;
    reject_modifiers = 1;
    b.handle = 7;
    id = 42;
    cap_value = 1;
    assert(ps4_register_framebuffer(9, &b, &id) == -EINVAL && id == 42);
    assert(caps == 1 && !plain_adds);
    cap_value = 0;
    cap_error = EINVAL;
    assert(ps4_register_framebuffer(9, &b, &id) == -EINVAL && id == 42);
    assert(caps == 2 && !plain_adds);
    cap_error = 0;
    assert(!ps4_register_framebuffer(9, &b, &id) && id == 25);
    assert(caps == 3 && plain_adds == 1);
    b.handle = 0;
    assert(!ps4_import_framebuffer(9, 13, &b, &result));
    assert(result.framebuffer == 25 && !result.cleanup_error && !imported);
    assert(caps == 4 && plain_adds == 2 && closes == 5);
    b.handle = 7;
    b.modifier = DRM_FORMAT_MOD_INVALID;
    assert(ps4_register_framebuffer(9, &b, &id) == -EOPNOTSUPP && caps == 4);
    /* Errors other than -EINVAL never query the capability. */
    b.modifier = DRM_FORMAT_MOD_LINEAR;
    reject_modifiers = 0;
    failed = 1;
    assert(ps4_register_framebuffer(9, &b, &id) == -EIO && caps == 4);
}
