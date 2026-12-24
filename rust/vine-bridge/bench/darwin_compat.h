#pragma once
// Host-only macOS compatibility shim for compiling unmodified
// app/src/main/cpp/bridge/vine_bridge.cpp during benchmarking.
#ifdef __APPLE__
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>

#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC 0
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef MSG_CMSG_CLOEXEC
#define MSG_CMSG_CLOEXEC 0
#endif

static inline int accept4(int fd, struct sockaddr* addr, socklen_t* len, int /*flags*/) {
    int cfd = accept(fd, addr, len);
    if (cfd >= 0) {
        int fl = fcntl(cfd, F_GETFD);
        if (fl >= 0) fcntl(cfd, F_SETFD, fl | FD_CLOEXEC);
    }
    return cfd;
}
#endif
