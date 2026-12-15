#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Single display event thread. Initialize crtc and current to the existing
 * mode's CRTC and framebuffer. Zero all other fields. */
struct ps4_display {
    uint32_t crtc, current, pending;
    uint64_t last_cookie;
};

/* Use a strictly increasing, connection-wide event cookie. The acquire fence
 * is borrowed. Retry -EAGAIN after it signals. -1 means already ready. */
int ps4_queue_flip(struct ps4_display *display, int kms_fd,
                   uint32_t framebuffer, int acquire_fence, uint64_t cookie);

/* Dispatch one complete DRM event. Return 1 and the retired framebuffer on
 * completion, 0 for unrelated events, or negative errno for invalid input. */
int ps4_complete_flip(struct ps4_display *display, const void *event,
                      uint32_t bytes, uint32_t *retired);

#ifdef __cplusplus
}
#endif
