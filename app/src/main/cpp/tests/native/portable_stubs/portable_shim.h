#pragma once
// Only macOS needs a stand-in for Linux pipe2. Utility regressions do not
// exercise process capture; Android builds never include this header.
#if defined(__APPLE__)
#include <fcntl.h>
#include <unistd.h>
static inline int pipe2(int p[2], int flags) {
    if (pipe(p) != 0) return -1;
    for (int i = 0; i < 2; ++i) {
        if (((flags & O_CLOEXEC) && fcntl(p[i], F_SETFD, FD_CLOEXEC) < 0) ||
            ((flags & O_NONBLOCK) && fcntl(p[i], F_SETFL, O_NONBLOCK) < 0)) {
            close(p[0]);
            close(p[1]);
            return -1;
        }
    }
    return 0;
}
#endif
