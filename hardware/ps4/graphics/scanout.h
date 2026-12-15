#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Borrow a GEM handle from the allocator on the same DRM file description.
 * The modifier must explicitly describe linear storage. Use DRM FourCC values. */
struct ps4_scanout_buffer {
    uint32_t handle, width, height, pitch, offset, format;
    uint64_t modifier, allocation_bytes;
};

/* Return zero or negative errno. Only success transfers a framebuffer ID. */
int ps4_register_framebuffer(int fd, const struct ps4_scanout_buffer *buffer,
                             uint32_t *framebuffer);
/* Call after the last display using this framebuffer has retired it. */
int ps4_remove_framebuffer(int fd, uint32_t framebuffer);

#ifdef __cplusplus
}
#endif
