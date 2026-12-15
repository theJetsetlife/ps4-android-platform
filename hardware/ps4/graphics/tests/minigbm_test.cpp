#include "../scanout.h"
#include <assert.h>
#include <cros_gralloc/cros_gralloc_handle.h>
#include <drm.h>
#include <drm_fourcc.h>
#include <errno.h>
#include <stdarg.h>

static int calls;
static uint32_t format;

extern "C" int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 7);
    va_list args;
    va_start(args, op);
    if (calls % 3 == 0) {
        assert(op == DRM_IOCTL_PRIME_FD_TO_HANDLE);
        auto *p = va_arg(args, drm_prime_handle *);
        assert(p->fd == 12);
        p->handle = 5;
    } else if (calls % 3 == 1) {
        assert(op == DRM_IOCTL_MODE_ADDFB2);
        auto *r = va_arg(args, drm_mode_fb_cmd2 *);
        assert(r->handles[0] == 5 && r->pixel_format == format);
        assert(r->width == 8 && r->height == 2 && r->pitches[0] == 64);
        assert(r->offsets[0] == 16 && r->modifier[0] == DRM_FORMAT_MOD_LINEAR);
        r->fb_id = 54;
    } else {
        assert(op == DRM_IOCTL_GEM_CLOSE && va_arg(args, drm_gem_close *)->handle == 5);
    }
    va_end(args);
    ++calls;
    return 0;
}

int main() {
    cros_gralloc_handle h = {};
    h.version = sizeof(native_handle_t);
    h.numFds = h.num_planes = 1;
    h.numInts = (sizeof(h) - sizeof(native_handle_t)) / sizeof(int) - 1;
    h.fds[0] = 12;
    h.magic = 0xABCDDCBA;
    h.format = format = DRM_FORMAT_ABGR8888;
    h.width = 8;
    h.height = 2;
    h.strides[0] = 64;
    h.offsets[0] = 16;
    h.sizes[0] = 128;
    h.total_size = 144;
    ps4_import_result r;
    assert(!ps4_import_minigbm(7, &h, &r) && r.framebuffer == 54 && !r.cleanup_error);
    h.format = format = DRM_FORMAT_XBGR8888;
    h.numFds++;
    h.numInts--;
    h.fds[1] = 13;
    h.reserved_region_size = 4096;
    h.total_size += 4096;
    assert(!ps4_import_minigbm(7, &h, &r) && r.framebuffer == 54);
    h.total_size--;
    assert(ps4_import_minigbm(7, &h, &r) == -EINVAL && !r.framebuffer);
    h.sizes[0] = 95;
    assert(ps4_import_minigbm(7, &h, &r) == -EINVAL);
    h.sizes[0] = 96;
    h.format_modifier = DRM_FORMAT_MOD_INVALID;
    assert(ps4_import_minigbm(7, &h, &r) == -EOPNOTSUPP);
    h.format_modifier = DRM_FORMAT_MOD_LINEAR;
    h.num_planes = 2;
    assert(ps4_import_minigbm(7, &h, &r) == -EOPNOTSUPP);
    h.num_planes = 1;
    h.magic = 0;
    assert(ps4_import_minigbm(7, &h, &r) == -EINVAL);
    native_handle_t short_handle = {sizeof(native_handle_t), 1, 0, {}};
    assert(ps4_import_minigbm(7, &short_handle, &r) == -EINVAL);
    assert(calls == 6);
}
