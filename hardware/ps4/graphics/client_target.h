#pragma once
#include "present.h"

struct AIMapper;
struct native_handle;

#ifdef __cplusplus
extern "C" {
#endif

/* One zero-initialized slot per client target. Do not copy live slots.
 * Borrow mapper, display and KMS connection until release succeeds. */
struct ps4_client_target {
    const struct AIMapper *mapper;
    const struct native_handle *buffer;
    const struct ps4_display *display;
    int kms_fd;
    uint32_t framebuffer;
    int cleanup_error;
};

/* raw is borrowed during import. On any error, release a populated slot
 * before reuse. A GEM cleanup error requires reopening the connection. */
int ps4_import_client_target(struct ps4_client_target *slot, const struct AIMapper *mapper,
                             const struct native_handle *raw, const struct ps4_display *display,
                             int kms_fd);

/* Run on the display thread. Retains ownership while queued or displayed. */
int ps4_release_client_target(struct ps4_client_target *slot);

#ifdef __cplusplus
}
#endif
