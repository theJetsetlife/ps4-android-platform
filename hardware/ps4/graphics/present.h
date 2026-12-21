#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Single display event thread. Initialize crtc and current to the existing
 * mode's CRTC and framebuffer. Zero all other fields. */
struct ps4_display {
    uint32_t crtc, current, pending;
    uint64_t last_cookie;
    uint64_t completed_flip_cookie;
    int64_t completed_flip_timestamp_ns;
    uint64_t vsync_cookie, vsync_sequence;
    int64_t vsync_timestamp_ns;
    int vsync_pending;
    int vsync_discard;
};

/* Use a strictly increasing, connection-wide event cookie. The acquire fence
 * is borrowed. Retry -EAGAIN after it signals. -1 means already ready. */
int ps4_queue_flip(struct ps4_display *display, int kms_fd,
                   uint32_t framebuffer, int acquire_fence, uint64_t cookie);

struct drm_mode_modeinfo;

/* Rounded nanosecond period of a supported DRM timing for Composer3. */
int ps4_vsync_period(const struct drm_mode_modeinfo *mode, int32_t *period_ns);

/* Read the latest kernel vblank sample. Return -EAGAIN before a valid
 * sample is available. Both outputs are written only on success. */
int ps4_sample_vsync(int kms_fd, uint32_t crtc, uint64_t *sequence, int64_t *timestamp_ns);

/* Arm one event for the next refresh. Use a unique nonzero cookie across
 * the connection. The flip reader records completion in the display. */
int ps4_arm_vsync(struct ps4_display *display, int kms_fd, uint64_t cookie);

/* Discard a ready sample and suppress the outstanding event when it arrives.
 * The pending request still occupies its slot until read or output teardown. */
void ps4_cancel_vsync(struct ps4_display *display);

/* Choose a progressive timing for the exact requested size. Zero width and
 * height select the sink's preferred mode, then largest size, then highest
 * refresh rate. Pass both dimensions or neither. */
int ps4_select_mode(const struct drm_mode_modeinfo *modes, uint32_t count,
                    uint32_t width, uint32_t height, uint32_t *index);

/* The caller supplies a verified connector/CRTC routing and matching buffer.
 * Initialize display.crtc and zero the remaining state before the first call.
 * Keep this state bound to one connector. Return 1 for a synchronous modeset
 * (retired is zero when no framebuffer is retired), 0 for a queued flip, or negative errno.
 * A flip rejected with -EINVAL falls back to a modeset for that frame only.
 * Set synchronous to force a modeset on every frame; present never sets it. */
struct ps4_hdmi {
    struct ps4_display display;
    uint32_t connector;
    int synchronous;
    int inherited_crtc; /* Existing encoder route discovered at takeover. */
};

/* Probe at startup or after teardown. Retry -EAGAIN on topology change.
 * Both outputs are replaced only on success. */
int ps4_discover_hdmi(int fd, uint32_t width, uint32_t height,
                      struct ps4_hdmi *output, struct drm_mode_modeinfo *mode);

/* Physical PS4 path. Verify the DRM driver on the same fd used for KMS. */
int ps4_discover_amdgpu_hdmi(int fd, uint32_t width, uint32_t height,
                            struct ps4_hdmi *output, struct drm_mode_modeinfo *mode);

/* Open a dedicated AMDGPU primary node and assume DRM master. On success,
 * return the owned fd. On failure, return negative errno and preserve outputs. */
int ps4_open_kms(const char *node);

int ps4_open_hdmi(const char *node, uint32_t width, uint32_t height,
                  struct ps4_hdmi *output, struct drm_mode_modeinfo *mode);

/* Read the connector EDID property into caller-owned storage. */
int ps4_read_edid(int fd, uint32_t connector, uint8_t *data, size_t capacity, size_t *size);

/* Refresh sink status after a DRM hotplug notification. This may block.
 * Return 1 if connected, 0 if disconnected, or negative errno. */
int ps4_probe_connection(int kms_fd, uint32_t connector);

int ps4_present_hdmi(struct ps4_hdmi *output, int kms_fd,
                     const struct drm_mode_modeinfo *mode, int mode_changed,
                     uint32_t framebuffer, int acquire_fence, uint64_t cookie,
                     uint32_t *retired);

/* Sole reader on a dedicated flip-event fd. Consume one available batch.
 * Return 1 on retirement, 0 for unrelated records, -EAGAIN if empty.
 * A malformed batch (-EPROTO) requires connection recovery. */
int ps4_dispatch_flips(struct ps4_display *display, int fd, uint32_t *retired);

/* Release this output after draining its pending flip. The CRTC is always
 * turned off, including one still lit by a previous DRM client before the
 * first present. On success the returned framebuffer (if nonzero) can be
 * removed. */
int ps4_disable_hdmi(struct ps4_hdmi *output, int fd, uint32_t *retired);

/* Dispatch a single event from a caller-owned event loop. */
int ps4_complete_flip(struct ps4_display *display, const void *event,
                      uint32_t bytes, uint32_t *retired);

#ifdef __cplusplus
}
#endif
