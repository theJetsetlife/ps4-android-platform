#include "../present.h"
#include <drm.h>
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <string.h>

static int scenario, calls;

int __wrap_ioctl(int fd, unsigned long op, ...) {
    assert(fd == 9);
    va_list args;
    va_start(args, op);
    void *arg = va_arg(args, void *);
    va_end(args);
    ++calls;
    if (op == DRM_IOCTL_MODE_OBJ_GETPROPERTIES) {
        struct drm_mode_obj_get_properties *p = arg;
        assert(p->obj_id == 3 && p->obj_type == DRM_MODE_OBJECT_CONNECTOR);
        if (p->props_ptr) {
            uint32_t *ids = (void *)(uintptr_t)p->props_ptr;
            uint64_t *values = (void *)(uintptr_t)p->prop_values_ptr;
            ids[0] = 7;
            values[0] = 12;
            if (scenario == 1) p->count_props = 2;
        } else {
            p->count_props = 1;
        }
    } else if (op == DRM_IOCTL_MODE_GETPROPERTY) {
        struct drm_mode_get_property *p = arg;
        assert(p->prop_id == 7);
        strcpy(p->name, "EDID");
        p->flags = DRM_MODE_PROP_BLOB;
    } else {
        assert(op == DRM_IOCTL_MODE_GETPROPBLOB);
        struct drm_mode_get_blob *b = arg;
        assert(b->blob_id == 12);
        b->length = scenario == 2 ? 100 : 128;
        if (b->data) memset((void *)(uintptr_t)b->data, 0x5a, b->length);
    }
    return 0;
}

int main(void) {
    uint8_t data[128] = {0};
    size_t size = 0;
    assert(ps4_read_edid(-1, 3, data, sizeof(data), &size) == -EINVAL);
    assert(ps4_read_edid(9, 3, data, 64, &size) == -ENOSPC && !size);
    scenario = 1; calls = 0;
    assert(ps4_read_edid(9, 3, data, sizeof(data), &size) == -EAGAIN && calls == 2);
    scenario = 2;
    assert(ps4_read_edid(9, 3, data, sizeof(data), &size) == -ENODATA && !size);
    scenario = 0;
    assert(!ps4_read_edid(9, 3, data, sizeof(data), &size));
    assert(size == 128 && data[0] == 0x5a && data[127] == 0x5a);
}
