#include "../composer_target.h"
#include <cutils/native_handle.h>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>

static void check(bool ok) {
    if (!ok)
        std::abort();
}

static int live, calls, plane;
native_handle_t *native_handle_create(int fds, int ints) {
    auto *h = static_cast<native_handle_t *>(
            std::calloc(1, sizeof(native_handle_t) + sizeof(int) * (fds + ints)));
    check(h != nullptr);
    h->version = sizeof(native_handle_t);
    h->numFds = fds;
    h->numInts = ints;
    ++live;
    return h;
}
int native_handle_delete(native_handle_t *h) {
    --live;
    std::free(h);
    return 0;
}

int ps4_resolve_target(ps4_target_cache *, int32_t index, const native_handle *raw,
                       uint32_t *fb) {
    ++calls;
    if (raw) {
        check(raw->numFds == 1 && raw->numInts == 1);
        check(raw->data[0] == plane && raw->data[1] == 42);
    }
    if (index != 0)
        return -ENOENT;
    *fb = 77;
    return 0;
}

int main() {
    ps4_target_cache cache = {};
    cache.count = 2;
    ps4::PreparedTarget out;
    int pipefd[2];
    check(pipe(pipefd) == 0);
    {
        aidl::android::hardware::graphics::composer3::Buffer b;
        b.slot = -1;
        check(ps4::prepareTarget(cache, b, out) == -EINVAL && !calls);
        b.slot = 0;
        b.handle.emplace();
        check(ps4::prepareTarget(cache, b, out) == -EINVAL && !calls);
        plane = pipefd[0];
        b.handle->fds.emplace_back(plane);
        b.handle->ints.push_back(42);
        b.fence.set(pipefd[1]);
        check(ps4::prepareTarget(cache, b, out) == 0 && !live);
        check(out.framebuffer == 77 && out.acquire.get() != pipefd[1]);
        check(fcntl(plane, F_GETFD) >= 0 && fcntl(pipefd[1], F_GETFD) >= 0);
        int previous = out.acquire.get();
        b.slot = 1;
        check(ps4::prepareTarget(cache, b, out) == -ENOENT && !live);
        check(out.acquire.get() == previous && calls == 2);
    }
    int saved = out.acquire.get();
    check(fcntl(saved, F_GETFD) == FD_CLOEXEC);
    aidl::android::hardware::graphics::composer3::Buffer cached;
    cached.slot = 0;
    check(ps4::prepareTarget(cache, cached, out) == 0 && calls == 3);
    check(out.acquire.get() == -1 && fcntl(saved, F_GETFD) == -1 && errno == EBADF);
}
