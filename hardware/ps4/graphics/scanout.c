#include "scanout.h"
#include <errno.h>
#include <sys/ioctl.h>
#include <drm.h>
#include <drm_fourcc.h>

static int validate_layout(const struct ps4_scanout_buffer *b) {
    if (!b || !b->width || !b->height)
        return -EINVAL;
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
    return status;
}
