/*
 * test_camera_client.cpp — Host unit test for VineCameraClient over a real
 * Unix-domain socket speaking the VBRG v1 wire protocol (vine_bridge.cpp).
 */
#include "vine_camera_client.h"
#include "bridge/vine_bridge.h"

#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

int create_payload_fd(const std::string& content) {
    char tmpl[] = "/tmp/vine_cam_test_fd_XXXXXX";
    const int fd = ::mkstemp(tmpl);
    assert(fd >= 0);
    ::unlink(tmpl);
    const ssize_t n = ::write(fd, content.data(), content.size());
    assert(n == static_cast<ssize_t>(content.size()));
    ::lseek(fd, 0, SEEK_SET);
    return fd;
}

void run_mock_server(int listen_fd, std::atomic<bool>& stop) {
    const int cfd = vine_bridge_accept(listen_fd);
    if (cfd < 0) return;

    std::vector<char> buf(VINE_BRIDGE_MAX_PAYLOAD);
    while (!stop.load()) {
        vine_bridge_hdr_t hdr{};
        int fds[VINE_BRIDGE_MAX_FDS]{};
        for (int& f : fds) f = -1;
        const int rc = vine_bridge_recv(cfd, &hdr, buf.data(),
                                        static_cast<unsigned int>(buf.size()),
                                        fds, VINE_BRIDGE_MAX_FDS);
        if (rc <= 0) break;
        vine_bridge_close_fds(fds, hdr.fd_count);

        const std::string body(buf.data(), hdr.payload_len);
        if (hdr.subsys == VINE_SUBSYS_CTRL && hdr.opcode == VINE_CTRL_HELLO) {
            const uint32_t mask = (1u << VINE_SUBSYS_CTRL) | (1u << VINE_SUBSYS_CAMERA);
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, &mask, sizeof(mask), nullptr, 0) == 0);
        } else if (hdr.subsys == VINE_SUBSYS_CTRL && hdr.opcode == VINE_CTRL_PING) {
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, nullptr, 0, nullptr, 0) == 0);
        } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_LIST) {
            const std::string list_json =
                "[{\"camera_id\":\"0\",\"facing\":\"back\",\"sensor_orientation\":90,"
                "\"hardware_level\":\"full\",\"flash_available\":true},"
                "{\"camera_id\":\"1\",\"facing\":\"front\",\"sensor_orientation\":270,"
                "\"hardware_level\":\"limited\",\"flash_available\":false}]";
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, list_json.data(),
                                    static_cast<uint32_t>(list_json.size()), nullptr, 0) == 0);
        } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_OPEN) {
            assert(body == "0");
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, nullptr, 0, nullptr, 0) == 0);
        } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_CONFIGURE) {
            const std::string resp =
                "{\"width\":1280,\"height\":720,\"format\":\"YUV_420_888\",\"fps\":30}";
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, resp.data(),
                                    static_cast<uint32_t>(resp.size()), nullptr, 0) == 0);
        } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_CAPTURE) {
            const std::string frame_bytes = "MOCK_YUV_FRAME_DATA";
            const int memfd = create_payload_fd(frame_bytes);
            const std::string meta =
                "{\"format\":\"YUV_420_888\",\"width\":1280,\"height\":720,"
                "\"timestamp_ns\":123456789,\"exposure_time_ns\":1000000,"
                "\"sensitivity\":100,\"total_bytes\":19,"
                "\"planes\":[{\"offset\":0,\"length\":19,\"row_stride\":1280,\"pixel_stride\":1}]}";
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, meta.data(),
                                    static_cast<uint32_t>(meta.size()), &memfd, 1) == 0);
            ::close(memfd);
        } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_CLOSE) {
            assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                    hdr.seq, nullptr, 0, nullptr, 0) == 0);
            break;
        }
    }
    ::close(cfd);
}

void send_mock_error(int cfd, uint16_t subsys, uint16_t opcode, uint32_t seq,
                     int32_t code, const std::string& msg) {
    const std::string body =
        "{\"error\":" + std::to_string(code) + ",\"message\":\"" + msg + "\"}";
    assert(vine_bridge_send(cfd, subsys, opcode, VINE_FLAG_RESPONSE | VINE_FLAG_ERROR,
                            seq, body.data(), static_cast<uint32_t>(body.size()),
                            nullptr, 0) == 0);
}

void send_mock_frame(int cfd, uint16_t subsys, uint16_t opcode, uint32_t seq) {
    const std::string frame_bytes = "MOCK_YUV_FRAME_DATA";
    const int memfd = create_payload_fd(frame_bytes);
    const std::string meta =
        "{\"format\":\"YUV_420_888\",\"width\":1280,\"height\":720,"
        "\"timestamp_ns\":123456789,\"exposure_time_ns\":1000000,"
        "\"sensitivity\":100,\"total_bytes\":19,"
        "\"planes\":[{\"offset\":0,\"length\":19,\"row_stride\":1280,\"pixel_stride\":1}]}";
    assert(vine_bridge_send(cfd, subsys, opcode, VINE_FLAG_RESPONSE,
                            seq, meta.data(), static_cast<uint32_t>(meta.size()),
                            &memfd, 1) == 0);
    ::close(memfd);
}

// Scenario A: host returns "camera stream not configured" once -> client reopens
// and reconfigures once, retries capture_one once, and succeeds.
// Scenario B: host drops socket -> client reconnects, reopens, reconfigures
// before sending CAPTURE (never sends a bare CAPTURE on a new connection).
// Scenario C: host keeps returning "camera stream not configured" -> client
// tries recovery once and subsequent capture_one calls fail fast without
// reopening/reconfiguring again.
void test_lost_session_recovery() {
    const std::string sock =
        "/tmp/vine_camera_client_recovery_test_" + std::to_string(::getpid()) + ".sock";
    const int listen_fd = vine_bridge_listen(sock.c_str(), 0600);
    assert(listen_fd >= 0);

    std::atomic<int> open_count{0};
    std::atomic<int> configure_count{0};
    std::atomic<int> capture_count{0};
    std::atomic<bool> saw_bare_capture_on_reconnect{false};
    std::atomic<bool> always_fail_unconfigured{false};

    std::thread server([&]() {
        std::vector<char> buf(VINE_BRIDGE_MAX_PAYLOAD);
        // Accept up to 2 connections (initial + reconnect after drop).
        for (int conn = 0; conn < 2; ++conn) {
            const int cfd = vine_bridge_accept(listen_fd);
            if (cfd < 0) break;
            bool opened = false;
            bool configured = false;
            while (true) {
                vine_bridge_hdr_t hdr{};
                int fds[VINE_BRIDGE_MAX_FDS]{};
                for (int& f : fds) f = -1;
                const int rc = vine_bridge_recv(cfd, &hdr, buf.data(),
                                                static_cast<unsigned int>(buf.size()),
                                                fds, VINE_BRIDGE_MAX_FDS);
                if (rc <= 0) break;
                vine_bridge_close_fds(fds, hdr.fd_count);

                if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_OPEN) {
                    open_count.fetch_add(1);
                    opened = true;
                    configured = false;
                    assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                            hdr.seq, nullptr, 0, nullptr, 0) == 0);
                } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_CONFIGURE) {
                    configure_count.fetch_add(1);
                    configured = opened;
                    const std::string resp =
                        "{\"width\":1280,\"height\":720,\"format\":\"YUV_420_888\",\"fps\":30}";
                    assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                            hdr.seq, resp.data(),
                                            static_cast<uint32_t>(resp.size()),
                                            nullptr, 0) == 0);
                } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_CAPTURE) {
                    const int n = capture_count.fetch_add(1) + 1;
                    if (!opened || !configured) {
                        saw_bare_capture_on_reconnect.store(true);
                        send_mock_error(cfd, hdr.subsys, hdr.opcode, hdr.seq,
                                        -22, "camera stream not configured");
                        continue;
                    }
                    if (always_fail_unconfigured.load()) {
                        send_mock_error(cfd, hdr.subsys, hdr.opcode, hdr.seq,
                                        -22, "camera stream not configured");
                        continue;
                    }
                    if (n == 1) {
                        // Scenario A: first capture reports lost/unconfigured stream.
                        send_mock_error(cfd, hdr.subsys, hdr.opcode, hdr.seq,
                                        -22, "camera stream not configured");
                    } else if (n == 2) {
                        // Scenario A retry succeeds.
                        send_mock_frame(cfd, hdr.subsys, hdr.opcode, hdr.seq);
                    } else if (n == 3) {
                        // Scenario B: drop connection abruptly on 3rd capture.
                        break;
                    } else {
                        // Scenario B retry after reconnect+reopen+reconfigure succeeds.
                        send_mock_frame(cfd, hdr.subsys, hdr.opcode, hdr.seq);
                    }
                } else if (hdr.subsys == VINE_SUBSYS_CAMERA && hdr.opcode == VINE_CAM_CLOSE) {
                    assert(vine_bridge_send(cfd, hdr.subsys, hdr.opcode, VINE_FLAG_RESPONSE,
                                            hdr.seq, nullptr, 0, nullptr, 0) == 0);
                    ::close(cfd);
                    return;
                }
            }
            ::close(cfd);
        }
    });

    vine::camera::VineCameraClient client(sock);
    std::string err;
    assert(client.open_camera("0", &err));
    vine::camera::StreamConfig req{1280, 720, "YUV_420_888", 30};
    assert(client.configure_stream(req, nullptr, &err));

    // Scenario A: recovers once from "camera stream not configured".
    vine::camera::CaptureRequest creq{"preview", -1, -1, -1};
    vine::camera::CapturedFrame frame;
    assert(client.capture_one(creq, frame, &err));
    frame.reset();
    assert(open_count.load() == 2);
    assert(configure_count.load() == 2);
    assert(capture_count.load() == 2);

    // Scenario B: recovers after abrupt server disconnect without sending bare CAPTURE.
    assert(client.capture_one(creq, frame, &err));
    frame.reset();
    assert(!saw_bare_capture_on_reconnect.load());
    assert(open_count.load() == 3);
    assert(configure_count.load() == 3);
    assert(capture_count.load() == 4);

    // Scenario C: persistent unconfigured failure retries recovery at most once.
    always_fail_unconfigured.store(true);
    assert(!client.capture_one(creq, frame, &err));
    assert(err.find("camera stream not configured") != std::string::npos);
    assert(open_count.load() == 4);
    assert(configure_count.load() == 4);

    // Next call must NOT trigger another reopen/reconfigure loop.
    assert(!client.capture_one(creq, frame, &err));
    assert(open_count.load() == 4);
    assert(configure_count.load() == 4);

    assert(client.close_camera(&err));
    server.join();
    ::close(listen_fd);
    ::unlink(sock.c_str());

    std::printf("PASS: test_lost_session_recovery (unconfigured/disconnect/no-infinite-retry)\n");
}

}  // namespace

int main() {
    const std::string sock = "/tmp/vine_camera_client_test_" + std::to_string(::getpid()) + ".sock";
    const int listen_fd = vine_bridge_listen(sock.c_str(), 0600);
    assert(listen_fd >= 0);

    std::atomic<bool> stop{false};
    std::thread server([&]() { run_mock_server(listen_fd, stop); });

    vine::camera::VineCameraClient client(sock);
    std::string err;

    uint32_t mask = 0;
    assert(client.hello(&mask, &err));
    assert((mask & (1u << VINE_SUBSYS_CAMERA)) != 0);
    assert(client.ping(&err));

    std::vector<vine::camera::CameraInfo> cams;
    assert(client.list_cameras(cams, nullptr, &err));
    assert(cams.size() == 2);
    assert(cams[0].camera_id == "0" && cams[0].facing == "back" && cams[0].flash_available);
    assert(cams[0].sensor_orientation == 90 && cams[0].hardware_level == "full");
    assert(cams[1].camera_id == "1" && cams[1].facing == "front" && !cams[1].flash_available);

    assert(client.open_camera("0", &err));

    vine::camera::StreamConfig req{1280, 720, "YUV_420_888", 30};
    vine::camera::StreamConfig actual{};
    assert(client.configure_stream(req, &actual, &err));
    assert(actual.width == 1280 && actual.height == 720 && actual.format == "YUV_420_888" && actual.fps == 30);

    vine::camera::CaptureRequest creq{"preview", -1, -1, -1};
    vine::camera::CapturedFrame frame;
    assert(client.capture_one(creq, frame, &err));
    assert(frame.format == "YUV_420_888" && frame.width == 1280 && frame.height == 720);
    assert(frame.timestamp_ns == 123456789 && frame.total_bytes == 19);
    assert(frame.planes.size() == 1 && frame.planes[0].row_stride == 1280);
    assert(frame.memfd >= 0);

    char readbuf[64]{};
    const ssize_t n = ::read(frame.memfd, readbuf, sizeof(readbuf) - 1);
    assert(n == 19 && std::string(readbuf, static_cast<size_t>(n)) == "MOCK_YUV_FRAME_DATA");
    frame.reset();
    assert(frame.memfd == -1);

    assert(client.close_camera(&err));

    stop.store(true);
    server.join();
    ::close(listen_fd);
    ::unlink(sock.c_str());

    std::printf("PASS: test_camera_client (hello/ping/list/open/configure/capture+SCM_RIGHTS/close)\n");

    test_lost_session_recovery();
    return 0;
}
