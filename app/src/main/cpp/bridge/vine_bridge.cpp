#include "vine_bridge.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif

#ifdef MSG_CMSG_CLOEXEC
constexpr int kRecvMsgFlags = MSG_CMSG_CLOEXEC;
#else
constexpr int kRecvMsgFlags = 0;
#endif

void set_cloexec(int fd) {
    const int flags = ::fcntl(fd, F_GETFD);
    if (flags >= 0 && (flags & FD_CLOEXEC) == 0) {
        (void)::fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
    }
}

void set_nosigpipe(int fd) {
#ifdef SO_NOSIGPIPE
    int on = 1;
    (void)::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#else
    (void)fd;
#endif
}

int create_unix_stream_socket() {
#ifdef SOCK_CLOEXEC
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
#else
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd >= 0) set_cloexec(fd);
#endif
    if (fd >= 0) set_nosigpipe(fd);
    return fd;
}

int send_all(int fd, const void* buf, size_t len) {
    const char* p = static_cast<const char*>(buf);
    while (len) {
        const ssize_t n = ::send(fd, p, len, kSendFlags);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = EPIPE;
            return -1;
        }
        p += n;
        len -= static_cast<size_t>(n);
    }
    return 0;
}

void close_fds_preserve_errno(int* fds, unsigned int count) {
    const int saved = errno;
    for (unsigned int i = 0; i < count; ++i) {
        if (fds[i] >= 0) {
            ::close(fds[i]);
            fds[i] = -1;
        }
    }
    errno = saved;
}

void extract_scm_rights(struct msghdr& msg, int* out_fds,
                        unsigned int& got_fds, bool& truncated) {
    if ((msg.msg_flags & MSG_CTRUNC) != 0) {
        truncated = true;
    }
    for (struct cmsghdr* c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
        if (c->cmsg_len < CMSG_LEN(0)) continue;
        const unsigned int count =
            static_cast<unsigned int>((c->cmsg_len - CMSG_LEN(0)) / sizeof(int));
        const int* rfds = reinterpret_cast<const int*>(CMSG_DATA(c));
        for (unsigned int i = 0; i < count; ++i) {
            const int rfd = rfds[i];
            if (rfd < 0) continue;
#ifndef MSG_CMSG_CLOEXEC
            set_cloexec(rfd);
#endif
            if (got_fds < VINE_BRIDGE_MAX_FDS) {
                out_fds[got_fds++] = rfd;
            } else {
                ::close(rfd);
                truncated = true;
            }
        }
    }
}

} // namespace

int vine_bridge_listen(const char* path, unsigned mode) {
    if (!path || !*path) { errno = EINVAL; return -1; }
    struct sockaddr_un addr{};
    if (std::strlen(path) >= sizeof(addr.sun_path)) { errno = ENAMETOOLONG; return -1; }
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, path);
    ::unlink(path);
    const int fd = create_unix_stream_socket();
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
#if defined(__linux__) && defined(SOCK_CLOEXEC)
    const int cfd = ::accept4(listen_fd, nullptr, nullptr, SOCK_CLOEXEC);
#else
    const int cfd = ::accept(listen_fd, nullptr, nullptr);
    if (cfd >= 0) set_cloexec(cfd);
#endif
    if (cfd >= 0) set_nosigpipe(cfd);
    return cfd;
}

int vine_bridge_connect(const char* path) {
    if (!path || !*path) { errno = EINVAL; return -1; }
    struct sockaddr_un addr{};
    if (std::strlen(path) >= sizeof(addr.sun_path)) { errno = ENAMETOOLONG; return -1; }
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, path);
    const int fd = create_unix_stream_socket();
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
    if (payload_len > VINE_BRIDGE_MAX_PAYLOAD || nfds > VINE_BRIDGE_MAX_FDS ||
        (payload_len > 0 && !payload) || (nfds > 0 && !fds)) {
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
        const ssize_t n = ::sendmsg(fd, &msg, kSendFlags);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) {
            errno = EPIPE;
            return -1;
        }
        const size_t sent = static_cast<size_t>(n);
        if (sent < sizeof(hdr)) {
            if (send_all(fd, reinterpret_cast<const char*>(&hdr) + sent,
                         sizeof(hdr) - sent) != 0)
                return -1;
            if (payload_len && send_all(fd, payload, payload_len) != 0)
                return -1;
            return 0;
        }
        if (payload_len && sent < sizeof(hdr) + payload_len) {
            const size_t payload_sent = sent - sizeof(hdr);
            if (send_all(fd, static_cast<const char*>(payload) + payload_sent,
                         payload_len - payload_sent) != 0)
                return -1;
        }
        return 0;
    }
}

int vine_bridge_recv(int fd, vine_bridge_hdr_t* hdr, void* payload,
                     unsigned int payload_cap, int* fds, unsigned short fd_cap) {
    if (!hdr) { errno = EINVAL; return -1; }

    int received_fds[VINE_BRIDGE_MAX_FDS];
    for (unsigned int i = 0; i < VINE_BRIDGE_MAX_FDS; ++i) received_fds[i] = -1;
    unsigned int got_fds = 0;
    bool cmsg_truncated = false;

    size_t hdr_off = 0;
    char* hdr_bytes = reinterpret_cast<char*>(hdr);
    while (hdr_off < sizeof(*hdr)) {
        struct iovec iov{};
        iov.iov_base = hdr_bytes + hdr_off;
        iov.iov_len = sizeof(*hdr) - hdr_off;
        char cbuf[CMSG_SPACE(sizeof(int) * VINE_BRIDGE_MAX_FDS)]{};
        struct msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = cbuf;
        msg.msg_controllen = sizeof(cbuf);

        ssize_t n;
        do { n = ::recvmsg(fd, &msg, kRecvMsgFlags); } while (n < 0 && errno == EINTR);
        if (n < 0) {
            close_fds_preserve_errno(received_fds, got_fds);
            return -1;
        }
        if (n == 0) {
            close_fds_preserve_errno(received_fds, got_fds);
            if (hdr_off == 0) return 0;
            errno = EPROTO;
            return -1;
        }
        extract_scm_rights(msg, received_fds, got_fds, cmsg_truncated);
        hdr_off += static_cast<size_t>(n);
    }

    if (hdr->magic != VINE_BRIDGE_MAGIC || hdr->version != VINE_BRIDGE_VERSION) {
        close_fds_preserve_errno(received_fds, got_fds);
        errno = EPROTO;
        return -1;
    }
    if (cmsg_truncated || hdr->fd_count > VINE_BRIDGE_MAX_FDS || got_fds != hdr->fd_count) {
        close_fds_preserve_errno(received_fds, got_fds);
        errno = EPROTO;
        return -1;
    }
    if (got_fds > 0 && (!fds || got_fds > fd_cap)) {
        close_fds_preserve_errno(received_fds, got_fds);
        errno = EMSGSIZE;
        return -1;
    }
    if (hdr->payload_len > VINE_BRIDGE_MAX_PAYLOAD) {
        close_fds_preserve_errno(received_fds, got_fds);
        errno = EMSGSIZE;
        return -1;
    }
    if (hdr->payload_len) {
        if (!payload || hdr->payload_len > payload_cap) {
            close_fds_preserve_errno(received_fds, got_fds);
            errno = EMSGSIZE;
            return -1;
        }
        size_t off = 0;
        char* out = static_cast<char*>(payload);
        while (off < hdr->payload_len) {
            const ssize_t r = ::recv(fd, out + off, hdr->payload_len - off, 0);
            if (r < 0) {
                if (errno == EINTR) continue;
                close_fds_preserve_errno(received_fds, got_fds);
                return -1;
            }
            if (r == 0) {
                close_fds_preserve_errno(received_fds, got_fds);
                errno = EPROTO;
                return -1;
            }
            off += static_cast<size_t>(r);
        }
    }

    for (unsigned int i = 0; i < got_fds; ++i) {
        fds[i] = received_fds[i];
    }
    return static_cast<int>(sizeof(*hdr) + hdr->payload_len);
}

void vine_bridge_close_fds(int* fds, unsigned short nfds) {
    if (!fds) return;
    for (unsigned short i = 0; i < nfds; ++i)
        if (fds[i] >= 0) { ::close(fds[i]); fds[i] = -1; }
}
