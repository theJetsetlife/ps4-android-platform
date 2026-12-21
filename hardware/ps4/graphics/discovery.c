#include "present.h"
#include <drm.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

static int route(int fd, const struct drm_mode_get_connector *sink,
                 const uint32_t *encoders, const uint32_t *crtcs,
                 uint32_t count, uint32_t *selected, int *inherited) {
    uint32_t possible = 0;
    for (uint32_t i = 0; i < sink->count_encoders; ++i) {
        struct drm_mode_get_encoder e = {.encoder_id = encoders[i]};
        if (ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &e) < 0)
            return errno == ENOENT ? -EAGAIN : -errno;
        possible |= e.possible_crtcs;
        if (e.encoder_id == sink->encoder_id && e.crtc_id) {
            for (uint32_t j = 0; j < count; ++j) {
                if (crtcs[j] == e.crtc_id && (e.possible_crtcs & (1u << j))) {
                    *inherited = 1;
                    *selected = e.crtc_id;
                    return 0;
                }
            }
            return -EAGAIN;
        }
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (!(possible & (1u << i)))
            continue;
        struct drm_mode_crtc c = {.crtc_id = crtcs[i]};
        if (ioctl(fd, DRM_IOCTL_MODE_GETCRTC, &c) < 0)
            return errno == ENOENT ? -EAGAIN : -errno;
        if (!c.mode_valid && !c.fb_id) {
            *selected = crtcs[i];
            return 0;
        }
    }
    return possible ? -EBUSY : -ENODEV;
}

static int probe(int fd, uint32_t id, const uint32_t *crtcs, uint32_t count,
                 uint32_t width, uint32_t height, struct ps4_hdmi *output,
                 struct drm_mode_modeinfo *mode) {
    enum { CONNECTED = 1 }; /* DRM connector_status_connected */
    struct drm_mode_get_connector s = {.connector_id = id};
    if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &s) < 0)
        return errno == ENOENT ? -EAGAIN : -errno;
    if (s.connector_type != DRM_MODE_CONNECTOR_HDMIA || s.connection != CONNECTED)
        return -ENODEV;
    uint32_t nm = s.count_modes, ne = s.count_encoders;
    if (!nm || !ne)
        return -ENODATA;
    struct drm_mode_modeinfo *modes = calloc(nm, sizeof(*modes));
    uint32_t *encoders = calloc(ne, sizeof(*encoders));
    int result = -ENOMEM;
    if (!modes || !encoders)
        goto done;
    s.modes_ptr = (uintptr_t)modes;
    s.encoders_ptr = (uintptr_t)encoders;
    s.count_props = 0;
    if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &s) < 0) {
        result = errno == ENOENT ? -EAGAIN : -errno;
        goto done;
    }
    if (s.connection != CONNECTED || nm != s.count_modes || ne != s.count_encoders) {
        result = -EAGAIN;
        goto done;
    }
    uint32_t index, crtc;
    int inherited = 0;
    result = ps4_select_mode(modes, nm, width, height, &index);
    if (!result)
        result = route(fd, &s, encoders, crtcs, count, &crtc, &inherited);
    if (!result) {
        *output = (struct ps4_hdmi){
            .connector = id, .display.crtc = crtc, .inherited_crtc = inherited,
        };
        *mode = modes[index];
    }
done:
    free(modes);
    free(encoders);
    return result;
}

int ps4_discover_hdmi(int fd, uint32_t width, uint32_t height,
                      struct ps4_hdmi *output, struct drm_mode_modeinfo *mode) {
    if (fd < 0 || (!width != !height) || !output || !mode)
        return -EINVAL;
    struct drm_mode_card_res r = {0};
    if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r) < 0)
        return -errno;
    uint32_t nc = r.count_crtcs, ns = r.count_connectors;
    if (!nc || !ns)
        return -ENODEV;
    uint32_t crtcs[32]; /* possible_crtcs is a 32-bit index mask. */
    if (nc > 32)
        return -EOVERFLOW;
    uint32_t *ids = calloc(ns, sizeof(*ids));
    if (!ids)
        return -ENOMEM;
    r.crtc_id_ptr = (uintptr_t)crtcs;
    r.connector_id_ptr = (uintptr_t)ids;
    r.count_fbs = r.count_encoders = 0;
    int result = -ENODEV;
    if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &r) < 0)
        result = -errno;
    else if (nc != r.count_crtcs || ns != r.count_connectors)
        result = -EAGAIN;
    else {
        for (uint32_t i = 0; i < ns; ++i) {
            int status = probe(fd, ids[i], crtcs, nc, width, height, output, mode);
            if (!status) {
                result = 0;
                break;
            }
            switch (status) {
            case -ENODEV:
                continue;
            case -ENOENT:
            case -ENODATA:
            case -EBUSY:
                if (result == -ENODEV)
                    result = status;
                continue;
            default:
                // Preserve actual ioctl errors and restart on topology changes.
                result = status;
                break;
            }
            break;
        }
    }
    free(ids);
    return result;
}

static int require_amdgpu(int fd) {
    static const char expected[] = "amdgpu";
    char name[sizeof(expected)] = {0};
    struct drm_version version = {.name_len = sizeof(name), .name = name};
    if (ioctl(fd, DRM_IOCTL_VERSION, &version) < 0)
        return -errno;
    if (version.name_len != sizeof(expected) - 1 ||
        memcmp(name, expected, sizeof(expected) - 1))
        return -ENODEV;
    return 0;
}

int ps4_discover_amdgpu_hdmi(int fd, uint32_t width, uint32_t height,
                            struct ps4_hdmi *output, struct drm_mode_modeinfo *mode) {
    if (fd < 0 || (!width != !height) || !output || !mode)
        return -EINVAL;
    int status = require_amdgpu(fd);
    return status ? status : ps4_discover_hdmi(fd, width, height, output, mode);
}

int ps4_open_kms(const char *node) {
    if (!node || !*node)
        return -EINVAL;
    int fd = open(node, O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
        return -errno;
    int status = require_amdgpu(fd);
    if (!status && ioctl(fd, DRM_IOCTL_SET_MASTER, NULL) < 0)
        status = -errno;
    if (status) {
        close(fd);
        return status;
    }
    return fd;
}

int ps4_open_hdmi(const char *node, uint32_t width, uint32_t height,
                  struct ps4_hdmi *output, struct drm_mode_modeinfo *mode) {
    if ((!width != !height) || !output || !mode)
        return -EINVAL;
    int fd = ps4_open_kms(node);
    if (fd < 0)
        return fd;
    int status = ps4_discover_hdmi(fd, width, height, output, mode);
    if (status) {
        close(fd);
        return status;
    }
    return fd;
}

int ps4_probe_connection(int fd, uint32_t connector) {
    enum { CONNECTED = 1, DISCONNECTED = 2 };
    if (fd < 0 || !connector)
        return -EINVAL;
    struct drm_mode_get_connector sink = {.connector_id = connector};
    if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &sink) < 0)
        return errno == ENOENT ? 0 : -errno;
    if (sink.connector_type != DRM_MODE_CONNECTOR_HDMIA)
        return -ENODEV;
    if (sink.connection == CONNECTED)
        return 1;
    return sink.connection == DISCONNECTED ? 0 : -EAGAIN;
}

int ps4_read_edid(int fd, uint32_t connector, uint8_t *data, size_t capacity, size_t *size) {
    if (fd < 0 || !connector || !data || !size)
        return -EINVAL;
    struct drm_mode_obj_get_properties props = {
        .obj_id = connector, .obj_type = DRM_MODE_OBJECT_CONNECTOR,
    };
    if (ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &props) < 0)
        return -errno;
    uint32_t count = props.count_props;
    if (!count) return -ENODATA;
    if (count > 256) return -EOVERFLOW;
    uint32_t ids[256];
    uint64_t values[256];
    props.props_ptr = (uintptr_t)ids;
    props.prop_values_ptr = (uintptr_t)values;
    if (ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &props) < 0)
        return -errno;
    if (props.count_props != count) return -EAGAIN;
    for (uint32_t i = 0; i < count; ++i) {
        struct drm_mode_get_property property = {.prop_id = ids[i]};
        if (ioctl(fd, DRM_IOCTL_MODE_GETPROPERTY, &property) < 0)
            return -errno;
        if (strncmp(property.name, "EDID", sizeof(property.name)) ||
            !(property.flags & DRM_MODE_PROP_BLOB))
            continue;
        if (!values[i] || values[i] > UINT32_MAX) return -ENODATA;
        struct drm_mode_get_blob blob = {.blob_id = (uint32_t)values[i]};
        if (ioctl(fd, DRM_IOCTL_MODE_GETPROPBLOB, &blob) < 0) return -errno;
        if (!blob.length || blob.length % 128) return -ENODATA;
        if (blob.length > capacity) return -ENOSPC;
        uint32_t length = blob.length;
        blob.data = (uintptr_t)data;
        if (ioctl(fd, DRM_IOCTL_MODE_GETPROPBLOB, &blob) < 0) return -errno;
        if (blob.length != length) return -EAGAIN;
        *size = length;
        return 0;
    }
    return -ENODATA;
}
