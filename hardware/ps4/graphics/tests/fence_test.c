#include "../fence.h"
#include <android/sync.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static int inputs[2];

int sync_merge(const char *name, int a, int b) {
    assert(name && a == inputs[0] && b == inputs[1]);
    errno = ENOTTY;
    return -1;
}

int main(void) {
    int fd = 42;
    assert(ps4_merge_fences(-2, -1, &fd) == -EINVAL && fd == 42);
    assert(ps4_merge_fences(-1, -1, NULL) == -EINVAL);
    assert(ps4_merge_fences(-1, -1, &fd) == 0 && fd == -1);
    assert(pipe(inputs) == 0);
    for (int i = 0; i < 3; ++i) {
        int a = i == 0 ? -1 : inputs[0];
        int b = i == 1 ? -1 : inputs[0];
        assert(ps4_merge_fences(a, b, &fd) == 0);
        assert(fd >= 0 && fd != inputs[0]);
        assert(fcntl(fd, F_GETFD) == FD_CLOEXEC);
        assert(close(fd) == 0);
    }
    fd = 42;
    assert(ps4_merge_fences(inputs[0], inputs[1], &fd) == -ENOTTY && fd == 42);
    assert(close(inputs[0]) == 0 && close(inputs[1]) == 0);
    assert(ps4_merge_fences(inputs[0], -1, &fd) == -EBADF && fd == 42);
}
