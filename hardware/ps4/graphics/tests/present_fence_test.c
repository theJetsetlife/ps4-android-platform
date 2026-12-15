#include "../present_fence.h"
#include <drm.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int step, fail, pipefd[2], exported;

int __wrap_ioctl(int fd, unsigned long request, ...) {
    assert(fd == pipefd[0]);
    va_list args;
    va_start(args, request);
    void *arg = va_arg(args, void *);
    va_end(args);
    ++step;
    if (step == 1) {
        assert(request == DRM_IOCTL_SYNCOBJ_CREATE);
        struct drm_syncobj_create *create = arg;
        assert(create->flags == DRM_SYNCOBJ_CREATE_SIGNALED);
        if (fail == 1) { errno = EOPNOTSUPP; return -1; }
        create->handle = 42;
    } else if (step == 2) {
        assert(request == DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD);
        struct drm_syncobj_handle *handle = arg;
        assert(handle->handle == 42 && handle->flags == DRM_SYNCOBJ_HANDLE_TO_FD_FLAGS_EXPORT_SYNC_FILE);
        if (fail == 2) { errno = EIO; return -1; }
        exported = handle->fd = dup(pipefd[1]);
        assert(exported >= 0);
    } else {
        assert(step == 3 && request == DRM_IOCTL_SYNCOBJ_DESTROY);
        assert(((struct drm_syncobj_destroy *)arg)->handle == 42);
        if (fail == 3) { errno = EBUSY; return -1; }
    }
    return 0;
}

int main(void) {
    assert(!pipe(pipefd));
    assert(ps4_completed_present_fence(-1) == -EINVAL);
    fail = 1; step = 0;
    assert(ps4_completed_present_fence(pipefd[0]) == -EOPNOTSUPP && step == 1);
    fail = 2; step = 0;
    assert(ps4_completed_present_fence(pipefd[0]) == -EIO && step == 3);
    fail = 3; step = 0;
    assert(ps4_completed_present_fence(pipefd[0]) == -EBUSY && step == 3);
    assert(fcntl(exported, F_GETFD) < 0 && errno == EBADF);
    fail = 0; step = 0;
    int fence = ps4_completed_present_fence(pipefd[0]);
    assert(fence >= 0 && fence == exported && step == 3);
    close(fence);
    close(pipefd[0]);
    close(pipefd[1]);
}
