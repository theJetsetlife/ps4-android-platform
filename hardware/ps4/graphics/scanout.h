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
struct ps4_converter;
struct ps4_import_result {
    uint32_t framebuffer;
    int cleanup_error;
    uint32_t width, height;
    /* Set when the buffer is RGBA-ordered and the framebuffer is a separate
     * scanout buffer that ps4_converter_run() fills from it. */
    struct ps4_converter *converter;
};
struct native_handle;
/* Borrow a mapper-imported Android 17 r1 Minigbm handle. Keep the buffer
 * alive through retirement. Same serialization and cleanup rules as below. */
int ps4_import_minigbm(int kms_fd, const struct native_handle *buffer,
                       struct ps4_import_result *result);

int ps4_import_framebuffer(int kms_fd, int dma_buf_fd,
                           const struct ps4_scanout_buffer *layout,
                           struct ps4_import_result *result);

/* The legacy DCE8 primary plane scans out ARGB8888/XRGB8888 only, while the
 * client target is RGBA-ordered (DRM ABGR8888/XBGR8888) because Skia's GL
 * backend cannot wrap BGRA hardware buffers. An RGBA-ordered import therefore
 * allocates a scanout buffer, registers it, and returns a converter that
 * swaps the red and blue channels from the client target into it. Run the
 * converter after the client target's acquire fence signals and before the
 * flip. Destroy it after the framebuffer is removed. */
int ps4_converter_run(struct ps4_converter *converter);
int ps4_converter_destroy(int kms_fd, struct ps4_converter *converter);

/* Call after the last display using this framebuffer has retired it. */
int ps4_remove_framebuffer(int fd, uint32_t framebuffer);

#ifdef __cplusplus
}
#endif
