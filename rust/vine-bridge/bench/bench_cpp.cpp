#include "bridge/vine_bridge.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/resource.h>
#include <thread>
#include <unistd.h>
#include <vector>

static uint64_t peak_rss_kb() {
    struct rusage u{};
    if (getrusage(RUSAGE_SELF, &u) == 0) {
#ifdef __APPLE__
        return static_cast<uint64_t>(u.ru_maxrss) / 1024;
#else
        return static_cast<uint64_t>(u.ru_maxrss);
#endif
    }
    return 0;
}

static double percentile(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return 0.0;
    size_t idx = static_cast<size_t>(
        std::llround((static_cast<double>(sorted.size()) - 1.0) * p));
    if (idx >= sorted.size()) idx = sorted.size() - 1;
    return sorted[idx];
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: bench_cpp <ping|payload|scm_rights> <iters> <payload_bytes>\n");
        return 2;
    }
    const std::string mode = argv[1];
    const size_t iters = std::strtoull(argv[2], nullptr, 10);
    const size_t payload_bytes = std::strtoull(argv[3], nullptr, 10);
    if (payload_bytes > VINE_BRIDGE_MAX_PAYLOAD) return 2;

    const bool with_fd = (mode == "scm_rights");
    const size_t actual_payload = (mode == "ping") ? 0 : payload_bytes;
    const size_t warmup = std::clamp(iters / 10, size_t(50), size_t(1000));
    const size_t total_iters = warmup + iters;

    const std::string sock_path = "/tmp/vine_bridge_bench_cpp_" +
                                  std::to_string(getpid()) + "_" + mode + ".sock";
    const int lfd = vine_bridge_listen(sock_path.c_str(), 0600);
    if (lfd < 0) { std::perror("listen"); return 1; }

    std::thread server([&]() {
        const int cfd = vine_bridge_accept(lfd);
        if (cfd < 0) { std::perror("accept"); std::exit(1); }
        vine_bridge_hdr_t hdr{};
        std::vector<uint8_t> buf(VINE_BRIDGE_MAX_PAYLOAD);
        int fds[VINE_BRIDGE_MAX_FDS];
        for (size_t i = 0; i < total_iters; ++i) {
            for (auto& f : fds) f = -1;
            const int n = vine_bridge_recv(cfd, &hdr, buf.data(),
                                           static_cast<unsigned>(buf.size()),
                                           fds, VINE_BRIDGE_MAX_FDS);
            if (n <= 0) { std::fprintf(stderr, "server recv failed at %zu\n", i); std::exit(1); }
            if (with_fd) vine_bridge_close_fds(fds, VINE_BRIDGE_MAX_FDS);
            if (vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                 hdr.seq, nullptr, 0, nullptr, 0) != 0) {
                std::perror("server send");
                std::exit(1);
            }
        }
        ::close(cfd);
        ::close(lfd);
    });

    const int cfd = vine_bridge_connect(sock_path.c_str());
    if (cfd < 0) { std::perror("connect"); return 1; }

    std::vector<uint8_t> send_buf(actual_payload, 0xAB);
    vine_bridge_hdr_t ack_hdr{};
    uint8_t ack_buf[64]{};
    int ack_fds[VINE_BRIDGE_MAX_FDS]{};
    int pipe_fd[2]{-1, -1};
    if (with_fd && ::pipe(pipe_fd) != 0) { std::perror("pipe"); return 1; }

    std::vector<double> samples_us;
    samples_us.reserve(iters);

    using clock = std::chrono::steady_clock;
    auto bench_start = clock::now();
    for (size_t i = 0; i < total_iters; ++i) {
        if (i == warmup) bench_start = clock::now();
        const auto t0 = clock::now();
        const int* fds_ptr = with_fd ? &pipe_fd[0] : nullptr;
        const unsigned short nfds = with_fd ? 1 : 0;
        if (vine_bridge_send(cfd, VINE_SUBSYS_CTRL, 2, 0, static_cast<unsigned>(i),
                             actual_payload ? send_buf.data() : nullptr,
                             static_cast<unsigned>(actual_payload), fds_ptr, nfds) != 0) {
            std::perror("client send");
            return 1;
        }
        const int n = vine_bridge_recv(cfd, &ack_hdr, ack_buf, sizeof(ack_buf),
                                       ack_fds, VINE_BRIDGE_MAX_FDS);
        if (n != static_cast<int>(sizeof(vine_bridge_hdr_t))) {
            std::fprintf(stderr, "client recv failed: %d\n", n);
            return 1;
        }
        const auto t1 = clock::now();
        if (i >= warmup) {
            samples_us.push_back(
                std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
    }

    const double total_s = std::chrono::duration<double>(clock::now() - bench_start).count();
    if (with_fd) vine_bridge_close_fds(pipe_fd, 2);
    ::close(cfd);
    server.join();
    ::unlink(sock_path.c_str());

    std::sort(samples_us.begin(), samples_us.end());
    const double total_msgs = static_cast<double>(iters * 2);
    const double msgs_per_sec = total_msgs / total_s;
    const double bytes_moved =
        static_cast<double>(iters * (actual_payload + 2 * sizeof(vine_bridge_hdr_t)));
    const double throughput_mb_s = (bytes_moved / (1024.0 * 1024.0)) / total_s;

    std::printf(
        "{\"impl\":\"cpp\",\"mode\":\"%s\",\"iters\":%zu,\"payload_bytes\":%zu,"
        "\"total_ms\":%.3f,\"msgs_per_sec\":%.1f,\"throughput_mb_s\":%.2f,"
        "\"p50_us\":%.2f,\"p95_us\":%.2f,\"p99_us\":%.2f,\"peak_rss_kb\":%llu}\n",
        mode.c_str(), iters, actual_payload, total_s * 1000.0, msgs_per_sec,
        throughput_mb_s, percentile(samples_us, 0.50),
        percentile(samples_us, 0.95), percentile(samples_us, 0.99),
        static_cast<unsigned long long>(peak_rss_kb()));
    return 0;
}
