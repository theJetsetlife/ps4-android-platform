#define _GNU_SOURCE
#include "../scanout.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <drm.h>
#include <drm_fourcc.h>
#include <linux/dma-buf.h>

#define W 6
#define H 3
#define SRC_PITCH 32
#define DST_PITCH 64

static int syncs, dumb_created, dumb_destroyed, rmfb, gem_closed;
static uint32_t added_format, direct_format;
/* Whether the mocked kernel's primary plane advertises the BGR orders. */
static int plane_accepts_bgr;

#define PRIME_HANDLE 7

static int is_bgr(uint32_t f) {
    return f == DRM_FORMAT_ABGR8888 || f == DRM_FORMAT_XBGR8888;
}

int __wrap_ioctl(int fd, unsigned long op, ...) {
    (void)fd;
    va_list ap;
    va_start(ap, op);
    if (op == DMA_BUF_IOCTL_SYNC) {
        struct dma_buf_sync *s = va_arg(ap, struct dma_buf_sync *);
        assert(s->flags & DMA_BUF_SYNC_READ);
        ++syncs;
    } else if (op == DRM_IOCTL_MODE_CREATE_DUMB) {
        struct drm_mode_create_dumb *r = va_arg(ap, struct drm_mode_create_dumb *);
        assert(r->width == W && r->height == H && r->bpp == 32);
        r->handle = 5;
        r->pitch = DST_PITCH;
        r->size = DST_PITCH * H;
        ++dumb_created;
    } else if (op == DRM_IOCTL_MODE_MAP_DUMB) {
        struct drm_mode_map_dumb *r = va_arg(ap, struct drm_mode_map_dumb *);
        assert(r->handle == 5);
        r->offset = 0;
    } else if (op == DRM_IOCTL_PRIME_FD_TO_HANDLE) {
        va_arg(ap, struct drm_prime_handle *)->handle = PRIME_HANDLE;
    } else if (op == DRM_IOCTL_GEM_CLOSE) {
        assert(va_arg(ap, struct drm_gem_close *)->handle == PRIME_HANDLE);
        ++gem_closed;
    } else if (op == DRM_IOCTL_MODE_ADDFB2) {
        struct drm_mode_fb_cmd2 *r = va_arg(ap, struct drm_mode_fb_cmd2 *);
        if (r->handles[0] == PRIME_HANDLE) {
            /* The imported buffer itself. A plane that does not advertise the
             * BGR orders makes the kernel reject it, exactly as ADDFB2 does. */
            if (is_bgr(r->pixel_format) && !plane_accepts_bgr) {
                va_end(ap);
                errno = EINVAL;
                return -1;
            }
            direct_format = r->pixel_format;
            r->fb_id = 42;
        } else {
            assert(r->handles[0] == 5 && r->pitches[0] == DST_PITCH && !r->offsets[0]);
            added_format = r->pixel_format;
            r->fb_id = 31;
        }
    } else if (op == DRM_IOCTL_GET_CAP) {
        struct drm_get_cap *r = va_arg(ap, struct drm_get_cap *);
        r->value = 0;
    } else if (op == DRM_IOCTL_MODE_DESTROY_DUMB) {
        assert(va_arg(ap, struct drm_mode_destroy_dumb *)->handle == 5);
        ++dumb_destroyed;
    } else if (op == DRM_IOCTL_MODE_RMFB) {
        uint32_t id = *va_arg(ap, uint32_t *);
        assert(id == 31 || id == 42);
        ++rmfb;
    } else {
        assert(!"unexpected ioctl");
    }
    va_end(ap);
    return 0;
}

/* A plane that advertises the BGR orders scans the buffer out as it is:
 * no dumb buffer, no mapping and no per-frame copy. */
static void check_direct(uint32_t format) {
    plane_accepts_bgr = 1;
    int src = memfd_create("src", 0), kms = memfd_create("kms", 0);
    assert(src >= 0 && kms >= 0);
    assert(!ftruncate(src, SRC_PITCH * H + 16));
    struct ps4_scanout_buffer layout = {.width = W, .height = H, .pitch = SRC_PITCH, .offset = 16,
        .format = format, .modifier = DRM_FORMAT_MOD_LINEAR,
        .allocation_bytes = SRC_PITCH * H + 16};
    struct ps4_import_result r;
    int dumb_before = dumb_created;
    assert(!ps4_import_framebuffer(kms, src, &layout, &r));
    assert(r.framebuffer == 42 && !r.converter && !r.cleanup_error);
    assert(direct_format == format && r.width == W && r.height == H);
    assert(dumb_created == dumb_before && gem_closed == 1);
    assert(!ps4_remove_framebuffer(kms, r.framebuffer) && rmfb == 1);
    /* Releasing a target that has no converter is a no-op. */
    assert(!ps4_converter_destroy(kms, r.converter));
    close(src);
    close(kms);
    rmfb = gem_closed = 0;
    direct_format = 0;
    plane_accepts_bgr = 0;
}

static void check(uint32_t format, uint32_t expected_format) {
    int src = memfd_create("src", 0), kms = memfd_create("kms", 0);
    assert(src >= 0 && kms >= 0);
    assert(!ftruncate(src, SRC_PITCH * H + 16) && !ftruncate(kms, DST_PITCH * H));
    uint8_t *s = mmap(NULL, SRC_PITCH * H + 16, PROT_READ | PROT_WRITE, MAP_SHARED, src, 0);
    assert(s != MAP_FAILED);
    /* Source bytes are R,G,B,A in memory, starting 16 bytes in. */
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x) {
            uint8_t *p = s + 16 + y * SRC_PITCH + x * 4;
            p[0] = 10 + x; p[1] = 20 + y; p[2] = 30 + x + y; p[3] = 200;
        }
    struct ps4_scanout_buffer layout = {.width = W, .height = H, .pitch = SRC_PITCH, .offset = 16,
        .format = format, .modifier = DRM_FORMAT_MOD_LINEAR,
        .allocation_bytes = SRC_PITCH * H + 16};
    struct ps4_import_result r;
    assert(!ps4_import_framebuffer(kms, src, &layout, &r));
    assert(r.framebuffer == 31 && r.converter && !r.cleanup_error);
    assert(added_format == expected_format && r.width == W && r.height == H);
    assert(!ps4_converter_run(r.converter) && syncs == 2);

    uint8_t *d = mmap(NULL, DST_PITCH * H, PROT_READ, MAP_SHARED, kms, 0);
    assert(d != MAP_FAILED);
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x) {
            const uint8_t *q = d + y * DST_PITCH + x * 4;
            /* B,G,R,A in memory is ARGB8888 */
            assert(q[0] == 30 + x + y && q[1] == 20 + y && q[2] == 10 + x && q[3] == 200);
        }
    assert(gem_closed == 1);
    assert(!ps4_remove_framebuffer(kms, r.framebuffer) && rmfb == 1);
    assert(!ps4_converter_destroy(kms, r.converter) && dumb_destroyed == 1);
    munmap(d, DST_PITCH * H);
    munmap(s, SRC_PITCH * H + 16);
    close(src);
    close(kms);
    syncs = rmfb = dumb_destroyed = gem_closed = 0;
}

int main(void) {
    check_direct(DRM_FORMAT_ABGR8888);
    check_direct(DRM_FORMAT_XBGR8888);
    check(DRM_FORMAT_ABGR8888, DRM_FORMAT_ARGB8888);
    check(DRM_FORMAT_XBGR8888, DRM_FORMAT_XRGB8888);
    /* A layout that does not fit its allocation is refused before any ioctl. */
    struct ps4_scanout_buffer bad = {.width = W, .height = H, .pitch = SRC_PITCH,
        .format = DRM_FORMAT_ABGR8888, .modifier = DRM_FORMAT_MOD_LINEAR,
        .allocation_bytes = SRC_PITCH};
    struct ps4_import_result r;
    int before = dumb_created;
    assert(ps4_import_framebuffer(9, 9, &bad, &r) == -EINVAL && dumb_created == before);
    return 0;
}
