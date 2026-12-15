#define _GNU_SOURCE
#include "hotplug.h"
#include <errno.h>
#include <linux/netlink.h>
#include <stdbool.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int ps4_open_hotplug(void) {
    int fd = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
                    NETLINK_KOBJECT_UEVENT);
    if (fd < 0)
        return -errno;

    int one = 1;
    struct sockaddr_nl address = {.nl_family = AF_NETLINK, .nl_groups = 1};
    if (setsockopt(fd, SOL_SOCKET, SO_PASSCRED, &one, sizeof(one)) < 0 ||
        bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        int status = -errno;
        close(fd);
        return status;
    }
    return fd;
}

int ps4_match_hotplug(const void *payload, size_t length, const char *card) {
    if (!payload || !length || !card || !*card || strchr(card, '/'))
        return -EINVAL;
    const char *field = payload;
    bool change = false, drm = false, hotplug = false, matches = false;
    while (length) {
        const char *end = memchr(field, 0, length);
        if (!end)
            return -EPROTO;
        if (!strcmp(field, "ACTION=change"))
            change = true;
        if (!strcmp(field, "SUBSYSTEM=drm"))
            drm = true;
        if (!strcmp(field, "HOTPLUG=1"))
            hotplug = true;
        if (!strncmp(field, "DEVPATH=", 8)) {
            const char *leaf = strrchr(field + 8, '/');
            matches = leaf && !strcmp(leaf + 1, card);
        }
        length -= (size_t)(end + 1 - field);
        field = end + 1;
    }
    return change && drm && hotplug && matches;
}

int ps4_read_hotplug(int fd, const char *card) {
    if (fd < 0)
        return -EINVAL;
    char data[4096];
    union {
        struct cmsghdr align;
        char bytes[CMSG_SPACE(sizeof(struct ucred))];
    } control;
    struct sockaddr_nl sender = {0};
    struct iovec iov = {.iov_base = data, .iov_len = sizeof(data)};
    struct msghdr message = {
        .msg_name = &sender, .msg_namelen = sizeof(sender),
        .msg_iov = &iov, .msg_iovlen = 1,
        .msg_control = control.bytes, .msg_controllen = sizeof(control.bytes),
    };
    ssize_t length = recvmsg(fd, &message, MSG_DONTWAIT);
    if (length < 0)
        return -errno;
    if (message.msg_namelen != sizeof(sender) || sender.nl_family != AF_NETLINK ||
        sender.nl_pid != 0 || !(sender.nl_groups & 1))
        return 0;
    if (message.msg_flags & (MSG_TRUNC | MSG_CTRUNC))
        return -ENOBUFS;
    const struct cmsghdr *header = CMSG_FIRSTHDR(&message);
    if (!header || header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_CREDENTIALS ||
        header->cmsg_len < CMSG_LEN(sizeof(struct ucred)))
        return 0;
    struct ucred credentials;
    memcpy(&credentials, CMSG_DATA(header), sizeof(credentials));
    if (credentials.uid != 0 || credentials.pid != 0)
        return 0;
    return ps4_match_hotplug(data, (size_t)length, card);
}
