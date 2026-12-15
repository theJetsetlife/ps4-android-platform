#include "../client_target.h"
#include "../scanout.h"
#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <android/hardware/graphics/mapper/IMapper.h>

static native_handle_t raw = {}, imported = {};
static int imports, frees, removes, registration, removal, gem;
static AIMapper_Error import_error, free_error;

static AIMapper_Error acquire(const native_handle_t *handle, buffer_handle_t *out) {
    assert(handle == &raw);
    ++imports;
    if (!import_error)
        *out = &imported;
    return import_error;
}

static AIMapper_Error release(buffer_handle_t handle) {
    assert(handle == &imported);
    ++frees;
    return free_error;
}

int ps4_import_minigbm(int fd, const native_handle *buffer, ps4_import_result *result) {
    assert(fd == 9 && buffer == &imported);
    result->framebuffer = registration ? 0 : 77;
    result->cleanup_error = gem;
    return registration;
}

int ps4_remove_framebuffer(int fd, uint32_t framebuffer) {
    assert(fd == 9 && framebuffer == 77);
    ++removes;
    return removal;
}

int main() {
    AIMapper mapper = {};
    mapper.version = AIMAPPER_VERSION_5;
    mapper.v5.importBuffer = acquire;
    mapper.v5.freeBuffer = release;
    ps4_display display = {};
    ps4_client_target target = {};
    auto load = [&]() { return ps4_import_client_target(&target, &mapper, &raw, &display, 9); };
    auto drop = [&]() { return ps4_release_client_target(&target); };

    import_error = AIMAPPER_ERROR_NO_RESOURCES;
    assert(load() == -ENOMEM && !target.buffer && !frees);
    import_error = AIMAPPER_ERROR_NONE;
    assert(!load() && target.framebuffer == 77);
    assert(load() == -EBUSY && imports == 2);
    display.pending = 77;
    assert(drop() == -EBUSY);
    display.pending = 0;
    display.current = 77;
    assert(drop() == -EBUSY && !removes && !frees);
    display.current = 88;
    removal = -EIO;
    assert(drop() == -EIO && target.framebuffer == 77 && !frees);
    removal = 0;
    free_error = AIMAPPER_ERROR_BAD_BUFFER;
    assert(drop() == -EINVAL && !target.framebuffer && target.buffer);
    free_error = AIMAPPER_ERROR_NONE;
    assert(!drop() && !drop() && removes == 2 && frees == 2);

    mapper.version = AIMAPPER_VERSION_6;
    registration = -EOPNOTSUPP;
    assert(load() == registration && !target.buffer && frees == 3);
    free_error = AIMAPPER_ERROR_NO_RESOURCES;
    assert(load() == registration && target.buffer && target.cleanup_error == -ENOMEM);
    free_error = AIMAPPER_ERROR_NONE;
    assert(!drop() && frees == 5);
    registration = 0;
    gem = -EIO;
    assert(load() == -EIO && target.cleanup_error == gem && target.framebuffer == 77);
    assert(!drop() && removes == 3 && frees == 6);
}
