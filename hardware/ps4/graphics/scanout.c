#include "scanout.h"
#include <errno.h>
#include <sys/ioctl.h>
#include <drm.h>
#include <drm_fourcc.h>

int ps4_register_framebuffer(int fd, const struct ps4_scanout_buffer *b,
                             uint32_t *framebuffer) {
    if (fd < 0 || !b || !framebuffer || !b->handle || !b->width || !b->height)
        return -EINVAL;
    if (b->modifier != DRM_FORMAT_MOD_LINEAR ||
        (b->format != DRM_FORMAT_XRGB8888 && b->format != DRM_FORMAT_ARGB8888))
        return -EOPNOTSUPP;
    uint64_t row = (uint64_t)b->width * 4;
    if (b->pitch < row || b->offset > b->allocation_bytes)
        return -EINVAL;
    uint64_t available = b->allocation_bytes - b->offset;
    if (available < row || b->height - 1 > (available - row) / b->pitch)
        return -EINVAL;

    struct drm_mode_fb_cmd2 request = {
        .width = b->width, .height = b->height, .pixel_format = b->format,
        .handles = {b->handle}, .pitches = {b->pitch}, .offsets = {b->offset},
        .flags = DRM_MODE_FB_MODIFIERS, .modifier = {b->modifier},
    };
    if (ioctl(fd, DRM_IOCTL_MODE_ADDFB2, &request) < 0)
        return -errno;
    *framebuffer = request.fb_id;
    return 0;
}

int ps4_remove_framebuffer(int fd, uint32_t framebuffer) {
    if (fd < 0 || !framebuffer)
        return -EINVAL;
    return ioctl(fd, DRM_IOCTL_MODE_RMFB, &framebuffer) < 0 ? -errno : 0;
}
