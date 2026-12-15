#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Export a signaled DRM sync object as a sync_file. Call only after the
 * corresponding scanout has completed. Returns an owned fd or negative errno. */
int ps4_completed_present_fence(int kms_fd);

#ifdef __cplusplus
}
#endif
