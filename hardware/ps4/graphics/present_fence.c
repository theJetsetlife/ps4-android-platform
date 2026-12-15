#include "present_fence.h"
#include <drm.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <unistd.h>

int ps4_completed_present_fence(int fd) {
    if (fd < 0)
        return -EINVAL;
    struct drm_syncobj_create create = {.flags = DRM_SYNCOBJ_CREATE_SIGNALED};
    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_CREATE, &create) < 0)
        return -errno;
    struct drm_syncobj_handle export = {
        .handle = create.handle,
        .flags = DRM_SYNCOBJ_HANDLE_TO_FD_FLAGS_EXPORT_SYNC_FILE,
        .fd = -1,
    };
    int result = ioctl(fd, DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD, &export) < 0 ? -errno : export.fd;
    struct drm_syncobj_destroy destroy = {.handle = create.handle};
    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_DESTROY, &destroy) < 0 && result >= 0) {
        int error = errno;
        close(result);
        return -error;
    }
    return result;
}
