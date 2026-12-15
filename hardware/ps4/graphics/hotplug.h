#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Return the owned nonblocking kernel uevent fd, or negative errno. */
int ps4_open_hotplug(void);

/* Consume one datagram. Return 1 for a DRM hotplug on card (e.g. "card0"),
 * 0 for an unrelated event, or negative errno. Reprobe after -ENOBUFS. */
int ps4_read_hotplug(int fd, const char *card);

/* Parse a complete, authenticated kernel uevent payload. */
int ps4_match_hotplug(const void *payload, size_t length, const char *card);

#ifdef __cplusplus
}
#endif
