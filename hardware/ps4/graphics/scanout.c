#include "scanout.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/dma-buf.h>
#include <immintrin.h>
#include <drm.h>
#include <drm_fourcc.h>

static int validate_layout(const struct ps4_scanout_buffer *b) {
    if (!b || !b->width || !b->height)
        return -EINVAL;
    /* The 32-bit linear orders the DCE primary plane can scan out. The BGR
     * orders need the GRPH red and blue crossbars, which a kernel that
     * advertises them on the plane sets up at no cost; ADDFB2 rejects them on
     * a kernel that does not, and the caller converts instead. */
    if (b->modifier != DRM_FORMAT_MOD_LINEAR ||
        (b->format != DRM_FORMAT_XRGB8888 && b->format != DRM_FORMAT_ARGB8888 &&
         b->format != DRM_FORMAT_XBGR8888 && b->format != DRM_FORMAT_ABGR8888))
        return -EOPNOTSUPP;
    uint64_t row = (uint64_t)b->width * 4;
    if (b->pitch < row || b->offset > b->allocation_bytes)
        return -EINVAL;
    uint64_t available = b->allocation_bytes - b->offset;
    if (available < row || b->height - 1 > (available - row) / b->pitch)
        return -EINVAL;

    return 0;
}

static int add_framebuffer(int fd, const struct ps4_scanout_buffer *b,
                           uint32_t flags, uint32_t *framebuffer) {
    struct drm_mode_fb_cmd2 request = {
        .width = b->width, .height = b->height, .pixel_format = b->format,
        .handles = {b->handle}, .pitches = {b->pitch}, .offsets = {b->offset},
        .flags = flags,
        .modifier = {flags & DRM_MODE_FB_MODIFIERS ? b->modifier : 0},
    };
    if (ioctl(fd, DRM_IOCTL_MODE_ADDFB2, &request) < 0)
        return -errno;
    *framebuffer = request.fb_id;
    return 0;
}

/* Return 1 or 0 for the reported capability, or negative errno. */
static int modifiers_supported(int fd) {
    struct drm_get_cap cap = {.capability = DRM_CAP_ADDFB2_MODIFIERS};
    if (ioctl(fd, DRM_IOCTL_GET_CAP, &cap) < 0)
        return -errno;
    return cap.value != 0;
}

int ps4_register_framebuffer(int fd, const struct ps4_scanout_buffer *b,
                             uint32_t *framebuffer) {
    if (fd < 0 || !b || !framebuffer || !b->handle)
        return -EINVAL;
    int status = validate_layout(b);
    if (status)
        return status;
    status = add_framebuffer(fd, b, DRM_MODE_FB_MODIFIERS, framebuffer);
    /* Drivers that set fb_modifiers_not_supported (amdgpu legacy DCE and DC
     * before GFX9) reject the modifier flag with -EINVAL. Only then, and only
     * when the driver reports no modifier support, register a linear buffer
     * with the implicit layout. Non-linear modifiers are rejected above. */
    if (status == -EINVAL && b->modifier == DRM_FORMAT_MOD_LINEAR &&
        modifiers_supported(fd) == 0)
        status = add_framebuffer(fd, b, 0, framebuffer);
    return status;
}

int ps4_remove_framebuffer(int fd, uint32_t framebuffer) {
    if (fd < 0 || !framebuffer)
        return -EINVAL;
    return ioctl(fd, DRM_IOCTL_MODE_RMFB, &framebuffer) < 0 ? -errno : 0;
}

struct ps4_converter {
    int dma_fd;
    uint8_t *src, *dst;
    size_t src_len, dst_len;
    uint32_t src_offset, src_pitch, dst_pitch, width, height, dumb_handle;
};

static void swap_rb_scalar(const uint32_t *s, uint32_t *d, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t p = s[i];
        d[i] = (p & 0xff00ff00u) | ((p & 0xffu) << 16) | ((p >> 16) & 0xffu);
    }
}

/* The client target sits in write-combined memory, where ordinary loads are
 * uncached and an order of magnitude slower. Streaming loads read a whole
 * line at a time. The module builds for btver2, which has SSE4.1 and SSSE3. */
static void swap_rb_stream(const uint8_t *s, uint8_t *d, uint32_t n) {
    const __m128i shuffle = _mm_setr_epi8(2, 1, 0, 3, 6, 5, 4, 7, 10, 9, 8, 11, 14, 13, 12, 15);
    uint32_t i = 0;
    if (((uintptr_t)s & 15) == 0 && ((uintptr_t)d & 15) == 0) {
        for (; i + 4 <= n; i += 4) {
            __m128i v = _mm_stream_load_si128((__m128i *)(s + i * 4));
            _mm_stream_si128((__m128i *)(d + i * 4), _mm_shuffle_epi8(v, shuffle));
        }
    }
    swap_rb_scalar((const uint32_t *)(s + i * 4), (uint32_t *)(d + i * 4), n - i);
}

int ps4_converter_run(struct ps4_converter *c) {
    if (!c)
        return -EINVAL;
    struct dma_buf_sync sync = {.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
    if (ioctl(c->dma_fd, DMA_BUF_IOCTL_SYNC, &sync) < 0)
        return -errno;
    for (uint32_t y = 0; y < c->height; ++y) {
        const uint8_t *s = c->src + c->src_offset + (size_t)y * c->src_pitch;
        uint8_t *d = c->dst + (size_t)y * c->dst_pitch;
        swap_rb_stream(s, d, c->width);
    }
    _mm_sfence();
    sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
    if (ioctl(c->dma_fd, DMA_BUF_IOCTL_SYNC, &sync) < 0)
        return -errno;
    return 0;
}

int ps4_converter_destroy(int kms_fd, struct ps4_converter *c) {
    if (!c)
        return 0;
    int status = 0;
    if (c->src)
        munmap(c->src, c->src_len);
    if (c->dst)
        munmap(c->dst, c->dst_len);
    if (c->dumb_handle) {
        struct drm_mode_destroy_dumb destroy = {.handle = c->dumb_handle};
        if (kms_fd >= 0 && ioctl(kms_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy) < 0)
            status = -errno;
    }
    if (c->dma_fd >= 0)
        close(c->dma_fd);
    free(c);
    return status;
}

static int make_converter(int kms_fd, int dma_buf_fd, const struct ps4_scanout_buffer *layout,
                          struct ps4_import_result *result) {
    const uint32_t scanout_format =
        layout->format == DRM_FORMAT_ABGR8888 ? DRM_FORMAT_ARGB8888 : DRM_FORMAT_XRGB8888;
    uint64_t row = (uint64_t)layout->width * 4;
    if (layout->modifier != DRM_FORMAT_MOD_LINEAR || layout->pitch < row ||
        layout->offset > layout->allocation_bytes ||
        layout->allocation_bytes - layout->offset < row ||
        layout->height - 1 > (layout->allocation_bytes - layout->offset - row) / layout->pitch)
        return -EINVAL;

    struct ps4_converter *c = calloc(1, sizeof(*c));
    if (!c)
        return -ENOMEM;
    c->dma_fd = fcntl(dma_buf_fd, F_DUPFD_CLOEXEC, 3);
    if (c->dma_fd < 0) {
        int e = -errno;
        free(c);
        return e;
    }
    c->width = layout->width;
    c->height = layout->height;
    c->src_offset = layout->offset;
    c->src_pitch = layout->pitch;
    c->src_len = layout->allocation_bytes;

    int status = 0;
    struct drm_mode_create_dumb dumb = {.width = layout->width, .height = layout->height, .bpp = 32};
    if (ioctl(kms_fd, DRM_IOCTL_MODE_CREATE_DUMB, &dumb) < 0) {
        status = -errno;
        goto fail;
    }
    c->dumb_handle = dumb.handle;
    c->dst_pitch = dumb.pitch;
    c->dst_len = dumb.size;

    struct ps4_scanout_buffer scanout = {.handle = dumb.handle, .width = layout->width,
        .height = layout->height, .pitch = dumb.pitch, .offset = 0, .format = scanout_format,
        .modifier = DRM_FORMAT_MOD_LINEAR, .allocation_bytes = dumb.size};
    status = ps4_register_framebuffer(kms_fd, &scanout, &result->framebuffer);
    if (status)
        goto fail;

    struct drm_mode_map_dumb map = {.handle = dumb.handle};
    if (ioctl(kms_fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0) {
        status = -errno;
        goto fail_fb;
    }
    c->dst = mmap(NULL, c->dst_len, PROT_WRITE, MAP_SHARED, kms_fd, map.offset);
    if (c->dst == MAP_FAILED) {
        c->dst = NULL;
        status = -errno;
        goto fail_fb;
    }
    c->src = mmap(NULL, c->src_len, PROT_READ, MAP_SHARED, c->dma_fd, 0);
    if (c->src == MAP_FAILED) {
        c->src = NULL;
        status = -errno;
        goto fail_fb;
    }
    result->width = layout->width;
    result->height = layout->height;
    result->converter = c;
    return 0;

fail_fb:
    ps4_remove_framebuffer(kms_fd, result->framebuffer);
    result->framebuffer = 0;
fail:
    result->cleanup_error = ps4_converter_destroy(kms_fd, c);
    return status;
}

int ps4_import_framebuffer(int kms_fd, int dma_buf_fd,
                           const struct ps4_scanout_buffer *layout,
                           struct ps4_import_result *result) {
    if (!result)
        return -EINVAL;
    *result = (struct ps4_import_result){0};
    if (kms_fd < 0 || dma_buf_fd < 0 || !layout || layout->handle)
        return -EINVAL;
    int status = validate_layout(layout);
    if (status)
        return status;

    struct drm_prime_handle prime = {.fd = dma_buf_fd};
    if (ioctl(kms_fd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &prime) < 0)
        return -errno;

    struct ps4_scanout_buffer imported = *layout;
    imported.handle = prime.handle;
    status = ps4_register_framebuffer(kms_fd, &imported, &result->framebuffer);
    if (!status) {
        result->width = imported.width;
        result->height = imported.height;
    }

    /* ADDFB2 takes its own reference. Release the temporary GEM handle
     * before the next import can return the same handle number. */
    struct drm_gem_close close_request = {.handle = prime.handle};
    if (ioctl(kms_fd, DRM_IOCTL_GEM_CLOSE, &close_request) < 0)
        result->cleanup_error = -errno;

    /* ADDFB2 is the authoritative test of what the plane accepts. A kernel
     * whose primary plane advertises the BGR orders scans this buffer out
     * directly and no copy is needed; one that rejects it gets a converted
     * ARGB copy per frame instead. */
    if (status && (layout->format == DRM_FORMAT_ABGR8888 ||
                   layout->format == DRM_FORMAT_XBGR8888)) {
        *result = (struct ps4_import_result){0};
        return make_converter(kms_fd, dma_buf_fd, layout, result);
    }
    return status;
}
