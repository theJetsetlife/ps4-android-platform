#define _GNU_SOURCE
#include "../hotplug.h"
#include <assert.h>
#include <errno.h>
#include <linux/netlink.h>
#include <string.h>
#include <sys/socket.h>

static const char event[] =
    "change@/devices/pci0000:00/drm/card0\0ACTION=change\0"
    "DEVPATH=/devices/pci0000:00/drm/card0\0SUBSYSTEM=drm\0HOTPLUG=1";
static int sender_pid, truncated;

ssize_t __wrap_recvmsg(int fd, struct msghdr *message, int flags) {
    assert(fd == 7 && flags == MSG_DONTWAIT);
    struct sockaddr_nl *sender = message->msg_name;
    sender->nl_family = AF_NETLINK;
    sender->nl_pid = sender_pid;
    sender->nl_groups = 1;
    struct cmsghdr *header = CMSG_FIRSTHDR(message);
    header->cmsg_level = SOL_SOCKET;
    header->cmsg_type = SCM_CREDENTIALS;
    header->cmsg_len = CMSG_LEN(sizeof(struct ucred));
    const struct ucred creds = {0};
    memcpy(CMSG_DATA(header), &creds, sizeof(creds));
    memcpy(message->msg_iov[0].iov_base, event, sizeof(event));
    if (truncated)
        message->msg_flags = MSG_TRUNC;
    return sizeof(event);
}

int main(void) {
    const char unrelated[] = "ACTION=change\0SUBSYSTEM=drm\0DEVPATH=/drm/card0";
    assert(ps4_match_hotplug(unrelated, sizeof(unrelated), "card0") == 0);
    assert(ps4_match_hotplug(event, sizeof(event) - 1, "card0") == -EPROTO);
    assert(ps4_read_hotplug(7, "card0") == 1);
    assert(ps4_read_hotplug(7, "card1") == 0);
    sender_pid = 123;
    assert(ps4_read_hotplug(7, "card0") == 0);
    sender_pid = 0;
    truncated = 1;
    assert(ps4_read_hotplug(7, "card0") == -ENOBUFS);
}
