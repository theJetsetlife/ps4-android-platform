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
    if (slot->converter) {
        int status = ps4_converter_destroy(slot->kms_fd, slot->converter);
        slot->converter = nullptr;
        if (status)
            slot->cleanup_error = status;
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
    *slot = {mapper, imported, display, fd, result.framebuffer, result.cleanup_error,
             result.width, result.height, 0, result.converter};
    if (status) {
        int cleanup = ps4_release_client_target(slot);
        slot->cleanup_error = result.cleanup_error ? result.cleanup_error : cleanup;
    }
    return status ? status : result.cleanup_error;
}

static bool in_use(const ps4_client_target &target) {
    return target.framebuffer && (target.framebuffer == target.display->current ||
                                  target.framebuffer == target.display->pending);
}

int ps4_collect_targets(ps4_target_cache *cache) {
    if (!cache)
        return -EINVAL;
    int status = ps4_release_client_target(&cache->scratch);
    for (auto &target : cache->displaced) {
        if (in_use(target))
            continue;
        int error = ps4_release_client_target(&target);
        if (!status)
            status = error;
    }
    return status;
}

int ps4_resolve_target(ps4_target_cache *cache, int32_t index, const native_handle *raw,
                       uint32_t *framebuffer) {
    if (!cache || !cache->slots || index < 0 || index >= cache->count || !framebuffer)
        return -EINVAL;
    if (cache->event_error)
        return cache->event_error;
    if (cache->connection_error)
        return cache->connection_error;
    auto &slot = cache->slots[index];
    if (!raw) {
        if (!slot.framebuffer)
            return -ENOENT;
        *framebuffer = slot.framebuffer;
        return 0;
    }
    int status = ps4_collect_targets(cache);
    if (status)
        return status;
    auto &next = cache->scratch;
    status = ps4_import_client_target(&next, cache->mapper, raw, cache->display, cache->kms_fd);
    if (status) {
        if (next.cleanup_error)
            cache->connection_error = next.cleanup_error;
        return status;
    }
    if (in_use(slot)) {
        // A single CRTC can hold one active framebuffer and one pending flip.
        auto &save = cache->displaced[cache->displaced[0].buffer ? 1 : 0];
        if (save.buffer)
            return -EBUSY;
        save = slot;
    } else {
        status = ps4_release_client_target(&slot);
        if (status)
            return status;
    }
    slot = next;
    next = {};
    *framebuffer = slot.framebuffer;
    return 0;
}

int ps4_convert_target(ps4_target_cache *cache, uint32_t framebuffer) {
    if (!cache || !framebuffer)
        return -EINVAL;
    auto convert = [&](ps4_client_target &t) {
        return t.framebuffer == framebuffer && t.converter ? ps4_converter_run(t.converter) : 1;
    };
    for (int32_t i = 0; i < cache->count; ++i) {
        int status = convert(cache->slots[i]);
        if (status <= 0)
            return status;
    }
    for (auto &t : cache->displaced) {
        int status = convert(t);
        if (status <= 0)
            return status;
    }
    return 0;
}

int ps4_clear_targets(ps4_target_cache *cache) {
    if (!cache || cache->count < 0 || (cache->count && !cache->slots))
        return -EINVAL;
    int status = ps4_collect_targets(cache);
    for (const auto &target : cache->displaced)
        if (!status && target.buffer)
            status = -EBUSY;
    for (int32_t i = 0; i < cache->count; ++i) {
        int error = ps4_release_client_target(&cache->slots[i]);
        if (!status)
            status = error;
    }
    return status;
}

int ps4_clear_closed_targets(ps4_target_cache *cache) {
    if (!cache || cache->count < 0 || (cache->count && !cache->slots))
        return -EINVAL;

    cache->connection_error = -ENODEV;
    cache->kms_fd = -1;
    // Closing the DRM file releases its framebuffer registrations. Any
    // remaining driver references belong to the kernel.
    cache->scratch.framebuffer = 0;
    cache->scratch.kms_fd = -1;
    for (auto &target : cache->displaced) {
        target.framebuffer = 0;
        target.kms_fd = -1;
    }
    for (int32_t i = 0; i < cache->count; ++i) {
        cache->slots[i].framebuffer = 0;
        cache->slots[i].kms_fd = -1;
    }
    return ps4_clear_targets(cache);
}
