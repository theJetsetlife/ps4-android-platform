#include "fence.h"
#include <errno.h>
#include <fcntl.h>
#include <android/sync.h>

int ps4_merge_fences(int acquire, int release, int *out_fd) {
    if (!out_fd || acquire < -1 || release < -1)
        return -EINVAL;
    if (acquire == -1 && release == -1) {
        *out_fd = -1;
        return 0;
    }
    int fd;
    if (acquire == -1 || release == -1 || acquire == release)
        fd = fcntl(acquire == -1 ? release : acquire, F_DUPFD_CLOEXEC, 0);
    else
        fd = sync_merge("ps4-composition", acquire, release);
    if (fd < 0)
        return -errno;
    *out_fd = fd;
    return 0;
}
