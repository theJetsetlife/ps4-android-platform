#include "scanout.h"
#include <cros_gralloc/cros_gralloc_handle.h>
#include <errno.h>
#include <string.h>

int ps4_import_minigbm(int fd, const native_handle_t *buffer, ps4_import_result *result) {
    if (!result)
        return -EINVAL;
    *result = {};
    constexpr int words = (sizeof(cros_gralloc_handle) - sizeof(native_handle_t)) / sizeof(int);
    if (fd < 0 || !buffer || buffer->version != sizeof(native_handle_t) ||
        (buffer->numFds != 1 && buffer->numFds != 2) ||
        buffer->numInts != words - buffer->numFds)
        return -EINVAL;

    cros_gralloc_handle h;
    memcpy(&h, buffer, sizeof(h));
    // Android 17 r1 cros_gralloc_helpers.h, cros_gralloc_magic.
    if (h.magic != 0xABCDDCBA || h.fds[0] < 0)
        return -EINVAL;
    if (h.num_planes != 1)
        return -EOPNOTSUPP;
    if (h.numFds != 1 + (h.reserved_region_size != 0) ||
        (h.numFds == 2 && h.fds[1] < 0) || h.total_size <= h.reserved_region_size)
        return -EINVAL;

    const uint64_t end = uint64_t(h.offsets[0]) + h.sizes[0];
    if (!h.sizes[0] || end > h.total_size - h.reserved_region_size)
        return -EINVAL;
    ps4_scanout_buffer layout = {};
    layout.width = h.width;
    layout.height = h.height;
    layout.pitch = h.strides[0];
    layout.offset = h.offsets[0];
    layout.format = h.format;
    layout.modifier = h.format_modifier;
    layout.allocation_bytes = end;
    return ps4_import_framebuffer(fd, h.fds[0], &layout, result);
}
