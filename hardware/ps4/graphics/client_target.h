#pragma once
#include "present.h"

struct AIMapper;
struct native_handle;
struct ps4_converter;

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
    uint32_t width, height;
    uint64_t command_sequence;
    /* Non-null when framebuffer is a scanout copy of the client target. */
    struct ps4_converter *converter;
};

/* raw is borrowed during import. On any error, release a populated slot
 * before reuse. A GEM cleanup error requires reopening the connection. */
int ps4_import_client_target(struct ps4_client_target *slot, const struct AIMapper *mapper,
                             const struct native_handle *raw, const struct ps4_display *display,
                             int kms_fd);

/* Run on the display thread. Retains ownership while queued or displayed. */
int ps4_release_client_target(struct ps4_client_target *slot);

/* Zero-initialize once per display connection. Only the display thread
 * may access this cache. The caller supplies storage for count empty slots.
 * Keep acquire fences per command, outside this cache. */
struct ps4_target_cache {
    const struct AIMapper *mapper;
    const struct ps4_display *display;
    int kms_fd;
    int32_t count;
    struct ps4_client_target *slots;
    struct ps4_client_target displaced[2];
    struct ps4_client_target scratch;
    int connection_error;
    int event_error;
    uint64_t command_sequence;
};

/* Null raw reuses the cached handle. Consume the framebuffer before the next
 * slot update. A connection_error requires teardown before further imports. */
int ps4_resolve_target(struct ps4_target_cache *cache, int32_t slot,
                       const struct native_handle *raw, uint32_t *framebuffer);
/* Fill the scanout buffer behind framebuffer from its client target. A
 * framebuffer without a converter needs no work. Display thread only. */
int ps4_convert_target(struct ps4_target_cache *cache, uint32_t framebuffer);
/* Collect displaced targets after retirement. Clear after display disable.
 * Keep storage alive and retry clear on failure. */
int ps4_collect_targets(struct ps4_target_cache *cache);
int ps4_clear_targets(struct ps4_target_cache *cache);
// Call only after closing the last fd for the old DRM file description.
// Discard its framebuffer IDs without issuing DRM ioctls. Retry on mapper
// cleanup failure. Reinitialize the cache before binding a new connection.
int ps4_clear_closed_targets(struct ps4_target_cache *cache);

#ifdef __cplusplus
}
#endif
