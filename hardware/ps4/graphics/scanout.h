#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Borrow a GEM handle from the allocator on the same DRM file description.
 * The modifier must explicitly describe linear storage. Use DRM FourCC values.
 * If the driver rejects the modifier flag and reports no
 * DRM_CAP_ADDFB2_MODIFIERS support, the linear buffer is registered with the
 * implicit layout instead. */
struct ps4_scanout_buffer {
    uint32_t handle, width, height, pitch, offset, format;
    uint64_t modifier, allocation_bytes;
};

/* Return zero or negative errno. Only success transfers a framebuffer ID. */
int ps4_register_framebuffer(int fd, const struct ps4_scanout_buffer *buffer,
                             uint32_t *framebuffer);
/* Serialize imports on a dedicated KMS file description without other GEM
 * users. Both fds are borrowed. Layout.handle must be zero. Registration
 * status and temporary handle cleanup status are independent. On cleanup
 * error retire any returned framebuffer and reopen the display connection. */
struct ps4_import_result {
    uint32_t framebuffer;
    int cleanup_error;
    uint32_t width, height;
};
struct native_handle;
/* Borrow a mapper-imported Android 17 r1 Minigbm handle. Keep the buffer
 * alive through retirement. Same serialization and cleanup rules as below. */
int ps4_import_minigbm(int kms_fd, const struct native_handle *buffer,
                       struct ps4_import_result *result);

int ps4_import_framebuffer(int kms_fd, int dma_buf_fd,
                           const struct ps4_scanout_buffer *layout,
                           struct ps4_import_result *result);

/* Call after the last display using this framebuffer has retired it. */
int ps4_remove_framebuffer(int fd, uint32_t framebuffer);

#ifdef __cplusplus
}
#endif
