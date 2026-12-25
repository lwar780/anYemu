/*
 * test_vine_bridge.cpp — Host unit tests for app/src/main/cpp/bridge/vine_bridge.cpp
 *
 * Covers:
 *  1. Normal round-trip with payload + SCM_RIGHTS fd (verifies FD_CLOEXEC).
 *  2. Malformed header (bad magic / bad version) with attached SCM_RIGHTS fd:
 *     returns -1 (EPROTO), leaks zero fds, leaves caller fds[] untouched.
 *  3. Oversized payload (> payload_cap and > VINE_BRIDGE_MAX_PAYLOAD) with
 *     attached SCM_RIGHTS fd: returns -1 (EMSGSIZE), leaks zero fds, leaves
 *     caller fds[] untouched.
 *  4. Mid-payload EOF with attached SCM_RIGHTS fd: returns -1 (EPROTO),
 *     leaks zero fds, leaves caller fds[] untouched.
 *  5. Fragmented SOCK_STREAM header (first 7 bytes + SCM_RIGHTS fd, then
 *     remaining header + payload): succeeds and preserves the attached fd.
 *  6. fd_count mismatch & fd_cap overflow: returns -1, leaks zero fds,
 *     leaves caller fds[] untouched.
 *  7. Argument validation & clean EOF.
 */

#include "bridge/vine_bridge.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "FAIL [%s:%d]: %s (errno=%d %s)\n",           \
                         __FILE__, __LINE__, (msg), errno,                     \
                         std::strerror(errno));                                \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

int count_open_fds() {
    int count = 0;
    for (int fd = 0; fd < 1024; ++fd) {
        if (::fcntl(fd, F_GETFD) != -1) {
            ++count;
        }
    }
    return count;
}

int make_temp_fd(const char* content) {
    char tmpl[] = "/tmp/vine_bridge_test_XXXXXX";
    int fd = ::mkstemp(tmpl);
    if (fd < 0) return -1;
    ::unlink(tmpl);
    if (content && *content) {
        const size_t len = std::strlen(content);
        const ssize_t w = ::write(fd, content, len);
        if (w != static_cast<ssize_t>(len)) {
            ::close(fd);
            return -1;
        }
        ::lseek(fd, 0, SEEK_SET);
    }
    return fd;
}

std::string read_all_fd(int fd) {
    ::lseek(fd, 0, SEEK_SET);
    char buf[256];
    std::string out;
    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n <= 0) break;
        out.append(buf, static_cast<size_t>(n));
    }
    return out;
}

int send_raw_with_fds(int sock, const void* data, size_t len,
                      const int* fds, unsigned short nfds) {
    struct iovec iov{};
    iov.iov_base = const_cast<void*>(data);
    iov.iov_len = len;

    struct msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    char cbuf[CMSG_SPACE(sizeof(int) * VINE_BRIDGE_MAX_FDS)]{};
    if (nfds > 0) {
        msg.msg_control = cbuf;
        msg.msg_controllen = CMSG_SPACE(sizeof(int) * nfds);
        struct cmsghdr* c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int) * nfds);
        std::memcpy(CMSG_DATA(c), fds, sizeof(int) * nfds);
    }

    ssize_t n;
    do {
        n = ::sendmsg(sock, &msg, 0);
    } while (n < 0 && errno == EINTR);
    return (n == static_cast<ssize_t>(len)) ? 0 : -1;
}

void test_roundtrip_and_cloexec() {
    const int base_fds = count_open_fds();
    int sv[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");

    const char* payload = "hello-vbrg-v1";
    int send_fd = make_temp_fd("fd-body-123");
    CHECK(send_fd >= 0, "make_temp_fd");

    CHECK(vine_bridge_send(sv[0], VINE_SUBSYS_CAMERA, VINE_CAM_CAPTURE,
                           VINE_FLAG_RESPONSE, 42, payload,
                           static_cast<unsigned int>(std::strlen(payload)),
                           &send_fd, 1) == 0,
          "vine_bridge_send roundtrip");
    ::close(send_fd);

    vine_bridge_hdr_t hdr{};
    char rx_buf[64]{};
    int rx_fds[2] = {-99, -99};
    const int rc = vine_bridge_recv(sv[1], &hdr, rx_buf, sizeof(rx_buf), rx_fds, 2);
    CHECK(rc == static_cast<int>(sizeof(hdr) + std::strlen(payload)),
          "vine_bridge_recv byte count");
    CHECK(hdr.magic == VINE_BRIDGE_MAGIC, "magic");
    CHECK(hdr.version == VINE_BRIDGE_VERSION, "version");
    CHECK(hdr.subsys == VINE_SUBSYS_CAMERA, "subsys");
    CHECK(hdr.opcode == VINE_CAM_CAPTURE, "opcode");
    CHECK(hdr.flags == VINE_FLAG_RESPONSE, "flags");
    CHECK(hdr.seq == 42, "seq");
    CHECK(hdr.fd_count == 1, "fd_count");
    CHECK(std::string(rx_buf, hdr.payload_len) == payload, "payload matches");
    CHECK(rx_fds[0] >= 0, "received fd valid");
    CHECK(rx_fds[1] == -99, "unused caller fd slot untouched");
    if (rx_fds[0] >= 0) {
        const int fl = ::fcntl(rx_fds[0], F_GETFD);
        CHECK((fl >= 0) && ((fl & FD_CLOEXEC) != 0), "received fd has FD_CLOEXEC");
        CHECK(read_all_fd(rx_fds[0]) == "fd-body-123", "received fd content matches");
        ::close(rx_fds[0]);
    }

    ::close(sv[0]);
    ::close(sv[1]);
    CHECK(count_open_fds() == base_fds, "no fd leak in roundtrip");
}

void test_bad_magic_does_not_leak_fd() {
    const int base_fds = count_open_fds();
    int sv[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");

    vine_bridge_hdr_t bad{};
    bad.magic = 0xDEADBEEFu;
    bad.version = VINE_BRIDGE_VERSION;
    bad.fd_count = 1;

    int send_fd = make_temp_fd("leak-check-magic");
    CHECK(send_fd >= 0, "make_temp_fd");
    CHECK(send_raw_with_fds(sv[0], &bad, sizeof(bad), &send_fd, 1) == 0,
          "send raw bad magic + fd");
    ::close(send_fd);

    vine_bridge_hdr_t hdr{};
    char buf[32]{};
    int rx_fds[2] = {777, 888};
    errno = 0;
    const int rc = vine_bridge_recv(sv[1], &hdr, buf, sizeof(buf), rx_fds, 2);
    CHECK(rc == -1 && errno == EPROTO, "bad magic returns -1/EPROTO");
    CHECK(rx_fds[0] == 777 && rx_fds[1] == 888,
          "bad magic leaves caller fds[] untouched");

    ::close(sv[0]);
    ::close(sv[1]);
    CHECK(count_open_fds() == base_fds, "bad magic leaks zero fds");
}

void test_oversized_payload_does_not_leak_fd() {
    const int base_fds = count_open_fds();
    int sv[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");

    // Case A: payload_len > payload_cap
    {
        int send_fd = make_temp_fd("leak-check-cap");
        CHECK(send_fd >= 0, "make_temp_fd");
        const char body[32] = "0123456789abcdef0123456789abcde";
        CHECK(vine_bridge_send(sv[0], VINE_SUBSYS_CTRL, VINE_CTRL_PING, 0, 1,
                               body, sizeof(body), &send_fd, 1) == 0,
              "send payload > cap");
        ::close(send_fd);

        vine_bridge_hdr_t hdr{};
        char small_buf[8]{};
        int rx_fds[1] = {555};
        errno = 0;
        const int rc = vine_bridge_recv(sv[1], &hdr, small_buf, sizeof(small_buf), rx_fds, 1);
        CHECK(rc == -1 && errno == EMSGSIZE, "payload > cap returns -1/EMSGSIZE");
        CHECK(rx_fds[0] == 555, "payload > cap leaves caller fds[] untouched");
    }

    ::close(sv[0]);
    ::close(sv[1]);

    // Case B: payload_len > VINE_BRIDGE_MAX_PAYLOAD
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair 2");
    {
        vine_bridge_hdr_t huge{};
        huge.magic = VINE_BRIDGE_MAGIC;
        huge.version = VINE_BRIDGE_VERSION;
        huge.payload_len = VINE_BRIDGE_MAX_PAYLOAD + 16;
        huge.fd_count = 1;

        int send_fd = make_temp_fd("leak-check-max");
        CHECK(send_fd >= 0, "make_temp_fd");
        CHECK(send_raw_with_fds(sv[0], &huge, sizeof(huge), &send_fd, 1) == 0,
              "send raw huge payload_len + fd");
        ::close(send_fd);

        vine_bridge_hdr_t hdr{};
        char buf[32]{};
        int rx_fds[1] = {666};
        errno = 0;
        const int rc = vine_bridge_recv(sv[1], &hdr, buf, sizeof(buf), rx_fds, 1);
        CHECK(rc == -1 && errno == EMSGSIZE, "payload > MAX returns -1/EMSGSIZE");
        CHECK(rx_fds[0] == 666, "payload > MAX leaves caller fds[] untouched");
    }

    ::close(sv[0]);
    ::close(sv[1]);
    CHECK(count_open_fds() == base_fds, "oversized payload leaks zero fds");
}

void test_truncated_payload_does_not_leak_fd() {
    const int base_fds = count_open_fds();
    int sv[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");

    vine_bridge_hdr_t hdr_tx{};
    hdr_tx.magic = VINE_BRIDGE_MAGIC;
    hdr_tx.version = VINE_BRIDGE_VERSION;
    hdr_tx.payload_len = 64;
    hdr_tx.fd_count = 1;

    int send_fd = make_temp_fd("leak-check-trunc");
    CHECK(send_fd >= 0, "make_temp_fd");
    CHECK(send_raw_with_fds(sv[0], &hdr_tx, sizeof(hdr_tx), &send_fd, 1) == 0,
          "send header + fd");
    ::close(send_fd);

    const char partial[10] = "123456789";
    CHECK(::send(sv[0], partial, sizeof(partial), 0) == static_cast<ssize_t>(sizeof(partial)),
          "send partial payload");
    ::close(sv[0]); // EOF mid-payload
    sv[0] = -1;

    vine_bridge_hdr_t hdr_rx{};
    char buf[64]{};
    int rx_fds[1] = {444};
    errno = 0;
    const int rc = vine_bridge_recv(sv[1], &hdr_rx, buf, sizeof(buf), rx_fds, 1);
    CHECK(rc == -1 && errno == EPROTO, "mid-payload EOF returns -1/EPROTO");
    CHECK(rx_fds[0] == 444, "mid-payload EOF leaves caller fds[] untouched");

    ::close(sv[1]);
    CHECK(count_open_fds() == base_fds, "mid-payload EOF leaks zero fds");
}

void test_fragmented_header_preserves_scm_rights() {
    const int base_fds = count_open_fds();
    int sv[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");

    const char* body = "fragmented-ok";
    vine_bridge_hdr_t hdr_tx{};
    hdr_tx.magic = VINE_BRIDGE_MAGIC;
    hdr_tx.version = VINE_BRIDGE_VERSION;
    hdr_tx.subsys = VINE_SUBSYS_SENSORS;
    hdr_tx.opcode = 7;
    hdr_tx.seq = 99;
    hdr_tx.payload_len = static_cast<uint32_t>(std::strlen(body));
    hdr_tx.fd_count = 1;

    int send_fd = make_temp_fd("frag-fd-data");
    CHECK(send_fd >= 0, "make_temp_fd");

    std::thread sender([&] {
        const auto* raw = reinterpret_cast<const char*>(&hdr_tx);
        // Send first 7 bytes with SCM_RIGHTS fd attached
        CHECK(send_raw_with_fds(sv[0], raw, 7, &send_fd, 1) == 0, "send first 7 hdr bytes");
        ::close(send_fd);
        ::usleep(15000);
        // Send remaining header bytes
        const size_t rem = sizeof(hdr_tx) - 7;
        CHECK(::send(sv[0], raw + 7, rem, 0) == static_cast<ssize_t>(rem),
              "send remaining hdr bytes");
        ::usleep(15000);
        // Send payload
        CHECK(::send(sv[0], body, hdr_tx.payload_len, 0) ==
                  static_cast<ssize_t>(hdr_tx.payload_len),
              "send payload");
    });

    vine_bridge_hdr_t hdr_rx{};
    char buf[64]{};
    int rx_fds[1] = {-1};
    const int rc = vine_bridge_recv(sv[1], &hdr_rx, buf, sizeof(buf), rx_fds, 1);
    sender.join();

    CHECK(rc == static_cast<int>(sizeof(hdr_rx) + std::strlen(body)),
          "fragmented header recv succeeds");
    CHECK(hdr_rx.seq == 99 && hdr_rx.subsys == VINE_SUBSYS_SENSORS,
          "fragmented header fields intact");
    CHECK(std::string(buf, hdr_rx.payload_len) == body,
          "fragmented payload intact");
    CHECK(rx_fds[0] >= 0, "SCM_RIGHTS fd preserved across fragmented header");
    if (rx_fds[0] >= 0) {
        CHECK(read_all_fd(rx_fds[0]) == "frag-fd-data", "preserved fd readable");
        ::close(rx_fds[0]);
    }

    ::close(sv[0]);
    ::close(sv[1]);
    CHECK(count_open_fds() == base_fds, "fragmented header leaks zero fds");
}

void test_fd_count_mismatch_and_cap_overflow() {
    const int base_fds = count_open_fds();

    // Case A: header claims 2 fds, only 1 arrives -> EPROTO, no leak
    {
        int sv[2] = {-1, -1};
        CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");
        vine_bridge_hdr_t hdr_tx{};
        hdr_tx.magic = VINE_BRIDGE_MAGIC;
        hdr_tx.version = VINE_BRIDGE_VERSION;
        hdr_tx.fd_count = 2;

        int send_fd = make_temp_fd("mismatch");
        CHECK(send_fd >= 0, "make_temp_fd");
        CHECK(send_raw_with_fds(sv[0], &hdr_tx, sizeof(hdr_tx), &send_fd, 1) == 0,
              "send 1 fd claiming 2");
        ::close(send_fd);

        vine_bridge_hdr_t hdr_rx{};
        int rx_fds[2] = {111, 222};
        errno = 0;
        const int rc = vine_bridge_recv(sv[1], &hdr_rx, nullptr, 0, rx_fds, 2);
        CHECK(rc == -1 && errno == EPROTO, "fd_count mismatch returns -1/EPROTO");
        CHECK(rx_fds[0] == 111 && rx_fds[1] == 222,
              "fd_count mismatch leaves caller fds[] untouched");
        ::close(sv[0]);
        ::close(sv[1]);
    }

    // Case B: 2 fds arrive, receiver passes fd_cap=1 -> EMSGSIZE, no leak
    {
        int sv[2] = {-1, -1};
        CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");
        int sfd[2] = {make_temp_fd("a"), make_temp_fd("b")};
        CHECK(sfd[0] >= 0 && sfd[1] >= 0, "make_temp_fd x2");
        CHECK(vine_bridge_send(sv[0], VINE_SUBSYS_CTRL, VINE_CTRL_PING, 0, 7,
                               nullptr, 0, sfd, 2) == 0,
              "send 2 fds");
        ::close(sfd[0]);
        ::close(sfd[1]);

        vine_bridge_hdr_t hdr_rx{};
        int rx_fds[1] = {333};
        errno = 0;
        const int rc = vine_bridge_recv(sv[1], &hdr_rx, nullptr, 0, rx_fds, 1);
        CHECK(rc == -1 && errno == EMSGSIZE, "fd_cap overflow returns -1/EMSGSIZE");
        CHECK(rx_fds[0] == 333, "fd_cap overflow leaves caller fds[] untouched");
        ::close(sv[0]);
        ::close(sv[1]);
    }

    CHECK(count_open_fds() == base_fds, "fd mismatch/overflow leaks zero fds");
}

void test_clean_eof_and_send_validation() {
    int sv[2] = {-1, -1};
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");

    errno = 0;
    CHECK(vine_bridge_send(sv[0], VINE_SUBSYS_CTRL, VINE_CTRL_PING, 0, 1,
                           nullptr, 4, nullptr, 0) == -1 && errno == EINVAL,
          "null payload with non-zero len rejected");
    errno = 0;
    CHECK(vine_bridge_send(sv[0], VINE_SUBSYS_CTRL, VINE_CTRL_PING, 0, 1,
                           nullptr, 0, nullptr, 1) == -1 && errno == EINVAL,
          "null fds with non-zero nfds rejected");
    errno = 0;
    CHECK(vine_bridge_send(sv[0], VINE_SUBSYS_CTRL, VINE_CTRL_PING, 0, 1,
                           "x", VINE_BRIDGE_MAX_PAYLOAD + 1, nullptr, 0) == -1 &&
              errno == EINVAL,
          "payload > MAX rejected");

    ::close(sv[0]);
    vine_bridge_hdr_t hdr{};
    CHECK(vine_bridge_recv(sv[1], &hdr, nullptr, 0, nullptr, 0) == 0,
          "clean EOF returns 0");
    ::close(sv[1]);
}

} // namespace

int main() {
    test_roundtrip_and_cloexec();
    test_bad_magic_does_not_leak_fd();
    test_oversized_payload_does_not_leak_fd();
    test_truncated_payload_does_not_leak_fd();
    test_fragmented_header_preserves_scm_rights();
    test_fd_count_mismatch_and_cap_overflow();
    test_clean_eof_and_send_validation();

    if (g_failures == 0) {
        std::printf("test_vine_bridge: ALL PASSED\n");
        return 0;
    }
    std::fprintf(stderr, "test_vine_bridge: %d FAILED\n", g_failures);
    return 1;
}
