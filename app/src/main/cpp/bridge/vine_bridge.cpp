#include "vine_bridge.h"

#include <cerrno>
#include <cstring>
#include <vector>

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

int send_all(int fd, const void* buf, size_t len) {
    const char* p = static_cast<const char*>(buf);
    while (len) {
        const ssize_t n = ::send(fd, p, len, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

} // namespace

int vine_bridge_listen(const char* path, unsigned mode) {
    if (!path || !*path) { errno = EINVAL; return -1; }
    struct sockaddr_un addr{};
    if (std::strlen(path) >= sizeof(addr.sun_path)) { errno = ENAMETOOLONG; return -1; }
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, path);
    ::unlink(path);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (::bind(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::chmod(path, static_cast<mode_t>(mode)) != 0 ||
        ::listen(fd, 8) != 0) {
        const int e = errno;
        ::close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

int vine_bridge_accept(int listen_fd) {
    return ::accept4(listen_fd, nullptr, nullptr, SOCK_CLOEXEC);
}

int vine_bridge_connect(const char* path) {
    if (!path || !*path) { errno = EINVAL; return -1; }
    struct sockaddr_un addr{};
    if (std::strlen(path) >= sizeof(addr.sun_path)) { errno = ENAMETOOLONG; return -1; }
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, path);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (::connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        const int e = errno;
        ::close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

int vine_bridge_send(int fd, unsigned short subsys, unsigned short opcode,
                     unsigned short flags, unsigned int seq,
                     const void* payload, unsigned int payload_len,
                     const int* fds, unsigned short nfds) {
    if (payload_len > VINE_BRIDGE_MAX_PAYLOAD || nfds > VINE_BRIDGE_MAX_FDS) {
        errno = EINVAL;
        return -1;
    }
    vine_bridge_hdr_t hdr{};
    hdr.magic = VINE_BRIDGE_MAGIC;
    hdr.version = VINE_BRIDGE_VERSION;
    hdr.subsys = subsys;
    hdr.opcode = opcode;
    hdr.flags = flags;
    hdr.seq = seq;
    hdr.payload_len = payload_len;
    hdr.fd_count = nfds;

    struct iovec iov[2];
    iov[0].iov_base = &hdr;
    iov[0].iov_len = sizeof(hdr);
    iov[1].iov_base = const_cast<void*>(payload);
    iov[1].iov_len = payload_len;

    struct msghdr msg{};
    msg.msg_iov = iov;
    msg.msg_iovlen = payload_len ? 2 : 1;

    char cbuf[CMSG_SPACE(sizeof(int) * VINE_BRIDGE_MAX_FDS)]{};
    if (nfds) {
        msg.msg_control = cbuf;
        msg.msg_controllen = CMSG_SPACE(sizeof(int) * nfds);
        struct cmsghdr* c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int) * nfds);
        std::memcpy(CMSG_DATA(c), fds, sizeof(int) * nfds);
    }

    while (true) {
        const ssize_t n = ::sendmsg(fd, &msg, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        const size_t sent = (size_t)n;
        if (sent < sizeof(hdr)) return -1;
        if (payload_len && sent < sizeof(hdr) + payload_len) {
            if (send_all(fd, static_cast<const char*>(payload) + (sent - sizeof(hdr)),
                         sizeof(hdr) + payload_len - sent) != 0)
                return -1;
        }
        return 0;
    }
}

int vine_bridge_recv(int fd, vine_bridge_hdr_t* hdr, void* payload,
                     unsigned int payload_cap, int* fds, unsigned short fd_cap) {
    if (!hdr) { errno = EINVAL; return -1; }
    struct iovec iov{};
    iov.iov_base = hdr;
    iov.iov_len = sizeof(*hdr);
    char cbuf[CMSG_SPACE(sizeof(int) * VINE_BRIDGE_MAX_FDS)]{};
    struct msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = sizeof(cbuf);

    ssize_t n;
    do { n = ::recvmsg(fd, &msg, MSG_CMSG_CLOEXEC); } while (n < 0 && errno == EINTR);
    if (n <= 0) return n == 0 ? 0 : -1;
    if ((size_t)n != sizeof(*hdr)) { errno = EPROTO; return -1; }
    if (hdr->magic != VINE_BRIDGE_MAGIC || hdr->version != VINE_BRIDGE_VERSION) {
        errno = EPROTO;
        return -1;
    }
    unsigned int got_fds = 0;
    for (struct cmsghdr* c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
        const unsigned int count = (unsigned int)((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
        const int* rfds = reinterpret_cast<const int*>(CMSG_DATA(c));
        for (unsigned int i = 0; i < count; ++i) {
            if (fds && got_fds < fd_cap) fds[got_fds++] = rfds[i];
            else ::close(rfds[i]);
        }
    }
    if (hdr->payload_len > VINE_BRIDGE_MAX_PAYLOAD) { errno = EMSGSIZE; return -1; }
    if (hdr->payload_len) {
        if (!payload || hdr->payload_len > payload_cap) { errno = EMSGSIZE; return -1; }
        size_t off = 0;
        char* out = static_cast<char*>(payload);
        while (off < hdr->payload_len) {
            const ssize_t r = ::recv(fd, out + off, hdr->payload_len - off, 0);
            if (r < 0) { if (errno == EINTR) continue; return -1; }
            if (r == 0) { errno = EPROTO; return -1; }
            off += (size_t)r;
        }
    }
    return (int)(sizeof(*hdr) + hdr->payload_len);
}

void vine_bridge_close_fds(int* fds, unsigned short nfds) {
    if (!fds) return;
    for (unsigned short i = 0; i < nfds; ++i)
        if (fds[i] >= 0) { ::close(fds[i]); fds[i] = -1; }
}
