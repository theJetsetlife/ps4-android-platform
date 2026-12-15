#include "client_target.h"
#include "scanout.h"
#include <errno.h>
#include <stddef.h>
#include <android/hardware/graphics/mapper/IMapper.h>

static int mapper_status(AIMapper_Error error) {
    switch (error) {
        case AIMAPPER_ERROR_NONE: return 0;
        case AIMAPPER_ERROR_NO_RESOURCES: return -ENOMEM;
        case AIMAPPER_ERROR_UNSUPPORTED: return -EOPNOTSUPP;
        case AIMAPPER_ERROR_BAD_BUFFER:
        case AIMAPPER_ERROR_BAD_DESCRIPTOR:
        case AIMAPPER_ERROR_BAD_VALUE: return -EINVAL;
        default: return -EIO;
    }
}

int ps4_release_client_target(ps4_client_target *slot) {
    if (!slot)
        return -EINVAL;
    if (!slot->buffer)
        return 0;
    if (slot->framebuffer) {
        const auto &display = *slot->display;
        if (display.current == slot->framebuffer || display.pending == slot->framebuffer)
            return -EBUSY;
        int status = ps4_remove_framebuffer(slot->kms_fd, slot->framebuffer);
        if (status)
            return status;
        slot->framebuffer = 0;
    }
    int status = mapper_status(slot->mapper->v5.freeBuffer(slot->buffer));
    if (!status)
        *slot = {};
    return status;
}

int ps4_import_client_target(ps4_client_target *slot, const AIMapper *mapper,
                             const native_handle *raw, const ps4_display *display, int fd) {
    if (!slot || !mapper || !raw || !display || fd < 0)
        return -EINVAL;
    if (slot->buffer)
        return -EBUSY;
    slot->cleanup_error = 0;
    if (mapper->version < AIMAPPER_VERSION_5)
        return -EOPNOTSUPP;
    buffer_handle_t imported = nullptr;
    int status = mapper_status(mapper->v5.importBuffer(raw, &imported));
    if (status || !imported)
        return status ? status : -EIO;

    ps4_import_result result = {};
    status = ps4_import_minigbm(fd, imported, &result);
    *slot = {mapper, imported, display, fd, result.framebuffer, result.cleanup_error};
    if (status) {
        int cleanup = ps4_release_client_target(slot);
        slot->cleanup_error = result.cleanup_error ? result.cleanup_error : cleanup;
    }
    return status ? status : result.cleanup_error;
}
