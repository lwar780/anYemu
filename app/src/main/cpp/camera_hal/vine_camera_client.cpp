/*
 * vine_camera_client.cpp — C++17 client for the host-side vine_camera bridge
 * over vine_bridge (VBRG v1).
 */
#include "vine_camera_client.h"

#include "bridge/vine_bridge.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>

namespace vine::camera {

namespace {

void skip_ws(const std::string& s, size_t& i) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
}

bool parse_json_string(const std::string& s, size_t& i, std::string& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    out.clear();
    while (i < s.size()) {
        const char c = s[i++];
        if (c == '"') return true;
        if (c == '\\' && i < s.size()) {
            const char e = s[i++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

bool parse_json_int64(const std::string& s, size_t& i, int64_t& out) {
    skip_ws(s, i);
    if (i >= s.size()) return false;
    const char* start = s.c_str() + i;
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(start, &end, 10);
    if (end == start || errno != 0) return false;
    i = static_cast<size_t>(end - s.c_str());
    out = static_cast<int64_t>(v);
    return true;
}

bool parse_json_double(const std::string& s, size_t& i, double& out) {
    skip_ws(s, i);
    if (i >= s.size()) return false;
    const char* start = s.c_str() + i;
    char* end = nullptr;
    errno = 0;
    const double v = std::strtod(start, &end);
    if (end == start || errno != 0) return false;
    i = static_cast<size_t>(end - s.c_str());
    out = v;
    return true;
}

bool parse_json_bool(const std::string& s, size_t& i, bool& out) {
    skip_ws(s, i);
    if (s.compare(i, 4, "true") == 0) {
        i += 4;
        out = true;
        return true;
    }
    if (s.compare(i, 5, "false") == 0) {
        i += 5;
        out = false;
        return true;
    }
    return false;
}

bool skip_json_value(const std::string& s, size_t& i) {
    skip_ws(s, i);
    if (i >= s.size()) return false;
    const char c = s[i];
    if (c == '"') {
        std::string tmp;
        return parse_json_string(s, i, tmp);
    }
    if (c == '{' || c == '[') {
        const char open = c;
        const char close = (c == '{') ? '}' : ']';
        int depth = 1;
        ++i;
        bool in_str = false;
        while (i < s.size() && depth > 0) {
            const char ch = s[i++];
            if (in_str) {
                if (ch == '\\' && i < s.size()) ++i;
                else if (ch == '"') in_str = false;
            } else {
                if (ch == '"') in_str = true;
                else if (ch == open) ++depth;
                else if (ch == close) --depth;
            }
        }
        return depth == 0;
    }
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' &&
           !std::isspace(static_cast<unsigned char>(s[i]))) {
        ++i;
    }
    return true;
}

bool parse_json_int32_array(const std::string& s, size_t& i, std::vector<int32_t>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        int64_t v = 0;
        if (!parse_json_int64(s, i, v)) return false;
        out.push_back(static_cast<int32_t>(v));
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool parse_json_int64_array(const std::string& s, size_t& i, std::vector<int64_t>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        int64_t v = 0;
        if (!parse_json_int64(s, i, v)) return false;
        out.push_back(v);
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool parse_json_u8_array(const std::string& s, size_t& i, std::vector<uint8_t>& out) {
    std::vector<int32_t> tmp;
    if (!parse_json_int32_array(s, i, tmp)) return false;
    out.clear();
    out.reserve(tmp.size());
    for (int32_t v : tmp) out.push_back(static_cast<uint8_t>(v));
    return true;
}

bool parse_json_float_array(const std::string& s, size_t& i, std::vector<float>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        double v = 0.0;
        if (!parse_json_double(s, i, v)) return false;
        out.push_back(static_cast<float>(v));
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool parse_json_double_array(const std::string& s, size_t& i, std::vector<double>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        double v = 0.0;
        if (!parse_json_double(s, i, v)) return false;
        out.push_back(v);
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool parse_json_string_array(const std::string& s, size_t& i, std::vector<std::string>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        std::string v;
        if (!parse_json_string(s, i, v)) return false;
        out.push_back(std::move(v));
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

// Parses [[min, max], [min, max], ...] into flattened [min, max, ...]
bool parse_json_fps_ranges(const std::string& s, size_t& i, std::vector<int32_t>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        std::vector<int32_t> pair;
        if (!parse_json_int32_array(s, i, pair)) return false;
        if (pair.size() >= 2) {
            out.push_back(pair[0]);
            out.push_back(pair[1]);
        }
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

// Parses [{"format":..., "width":..., "height":..., "min_frame_duration_ns":..., "stall_duration_ns":...}, ...]
bool parse_json_streams(const std::string& s, size_t& i, std::vector<CameraStreamEntry>& out) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '[') return false;
    ++i;
    out.clear();
    skip_ws(s, i);
    if (i < s.size() && s[i] == ']') { ++i; return true; }
    while (i < s.size()) {
        skip_ws(s, i);
        if (i >= s.size() || s[i] != '{') return false;
        ++i;
        CameraStreamEntry entry;
        skip_ws(s, i);
        if (i < s.size() && s[i] == '}') {
            ++i;
        } else {
            while (i < s.size()) {
                std::string k;
                if (!parse_json_string(s, i, k)) return false;
                skip_ws(s, i);
                if (i >= s.size() || s[i] != ':') return false;
                ++i;
                if (k == "format") {
                    if (!parse_json_string(s, i, entry.format)) return false;
                } else if (k == "width") {
                    int64_t v = 0;
                    if (!parse_json_int64(s, i, v)) return false;
                    entry.width = static_cast<int32_t>(v);
                } else if (k == "height") {
                    int64_t v = 0;
                    if (!parse_json_int64(s, i, v)) return false;
                    entry.height = static_cast<int32_t>(v);
                } else if (k == "min_frame_duration_ns") {
                    int64_t v = 0;
                    if (!parse_json_int64(s, i, v)) return false;
                    entry.min_frame_duration_ns = v;
                } else if (k == "stall_duration_ns") {
                    int64_t v = 0;
                    if (!parse_json_int64(s, i, v)) return false;
                    entry.stall_duration_ns = v;
                } else {
                    if (!skip_json_value(s, i)) return false;
                }
                skip_ws(s, i);
                if (i >= s.size()) return false;
                if (s[i] == '}') { ++i; break; }
                if (s[i] == ',') { ++i; continue; }
                return false;
            }
        }
        out.push_back(std::move(entry));
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == ']') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool parse_json_raw_info(const std::string& s, size_t& i, RawStaticInfo& raw) {
    skip_ws(s, i);
    if (i >= s.size() || s[i] != '{') return false;
    ++i;
    skip_ws(s, i);
    if (i < s.size() && s[i] == '}') { ++i; return true; }
    while (i < s.size()) {
        std::string k;
        if (!parse_json_string(s, i, k)) return false;
        skip_ws(s, i);
        if (i >= s.size() || s[i] != ':') return false;
        ++i;
        if (k == "color_filter_arrangement" || k == "cfa") {
            int64_t v = 0;
            if (!parse_json_int64(s, i, v)) return false;
            raw.color_filter_arrangement = static_cast<int32_t>(v);
            raw.has_color_filter_arrangement = true;
        } else if (k == "white_level") {
            int64_t v = 0;
            if (!parse_json_int64(s, i, v)) return false;
            raw.white_level = static_cast<int32_t>(v);
            raw.has_white_level = true;
        } else if (k == "black_level_pattern") {
            if (!parse_json_int32_array(s, i, raw.black_level_pattern)) return false;
        } else if (k == "reference_illuminant1") {
            int64_t v = 0;
            if (!parse_json_int64(s, i, v)) return false;
            raw.reference_illuminant1 = static_cast<int32_t>(v);
            raw.has_ref_illuminant1 = true;
        } else if (k == "reference_illuminant2") {
            int64_t v = 0;
            if (!parse_json_int64(s, i, v)) return false;
            raw.reference_illuminant2 = static_cast<int32_t>(v);
            raw.has_ref_illuminant2 = true;
        } else if (k == "color_transform1") {
            if (!parse_json_int32_array(s, i, raw.color_transform1)) return false;
        } else if (k == "color_transform2") {
            if (!parse_json_int32_array(s, i, raw.color_transform2)) return false;
        } else if (k == "forward_matrix1") {
            if (!parse_json_int32_array(s, i, raw.forward_matrix1)) return false;
        } else if (k == "forward_matrix2") {
            if (!parse_json_int32_array(s, i, raw.forward_matrix2)) return false;
        } else if (k == "calibration_transform1") {
            if (!parse_json_int32_array(s, i, raw.calibration_transform1)) return false;
        } else if (k == "calibration_transform2") {
            if (!parse_json_int32_array(s, i, raw.calibration_transform2)) return false;
        } else if (k == "noise_profile") {
            if (!parse_json_double_array(s, i, raw.noise_profile)) return false;
        } else {
            if (!skip_json_value(s, i)) return false;
        }
        skip_ws(s, i);
        if (i >= s.size()) return false;
        if (s[i] == '}') { ++i; return true; }
        if (s[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(c);
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string extract_error_msg(const std::string& payload) {
    if (payload.size() > 4) {
        return std::string(payload.data() + 4, payload.size() - 4);
    }
    return "remote error";
}

}  // namespace

CapturedFrame::CapturedFrame(CapturedFrame&& other) noexcept
    : format(std::move(other.format)),
      width(other.width),
      height(other.height),
      timestamp_ns(other.timestamp_ns),
      exposure_time_ns(other.exposure_time_ns),
      sensitivity(other.sensitivity),
      ae_state(other.ae_state),
      af_state(other.af_state),
      flash_state(other.flash_state),
      focus_distance(other.focus_distance),
      frame_number(other.frame_number),
      total_bytes(other.total_bytes),
      planes(std::move(other.planes)),
      memfd(other.memfd) {
    other.memfd = -1;
}

CapturedFrame& CapturedFrame::operator=(CapturedFrame&& other) noexcept {
    if (this != &other) {
        reset();
        format = std::move(other.format);
        width = other.width;
        height = other.height;
        timestamp_ns = other.timestamp_ns;
        exposure_time_ns = other.exposure_time_ns;
        sensitivity = other.sensitivity;
        ae_state = other.ae_state;
        af_state = other.af_state;
        flash_state = other.flash_state;
        focus_distance = other.focus_distance;
        frame_number = other.frame_number;
        total_bytes = other.total_bytes;
        planes = std::move(other.planes);
        memfd = other.memfd;
        other.memfd = -1;
    }
    return *this;
}

CapturedFrame::~CapturedFrame() { reset(); }

void CapturedFrame::reset() {
    if (memfd >= 0) {
        ::close(memfd);
        memfd = -1;
    }
    format.clear();
    width = 0;
    height = 0;
    timestamp_ns = 0;
    exposure_time_ns = 0;
    sensitivity = 0;
    ae_state = -1;
    af_state = -1;
    flash_state = -1;
    focus_distance = -1.0f;
    frame_number = -1;
    total_bytes = 0;
    planes.clear();
}

VineCameraClient::VineCameraClient(std::string socket_path)
    : socket_path_(std::move(socket_path)) {}

VineCameraClient::~VineCameraClient() { disconnect(); }

bool VineCameraClient::is_connected() const {
    std::lock_guard<std::mutex> lk(io_mu_);
    return fd_ >= 0;
}

void VineCameraClient::set_io_timeout_ms(int timeout_ms) {
    std::lock_guard<std::mutex> lk(io_mu_);
    io_timeout_ms_ = (timeout_ms > 0) ? timeout_ms : kDefaultIoTimeoutMs;
    if (fd_ >= 0) {
        struct timeval tv{};
        tv.tv_sec = io_timeout_ms_ / 1000;
        tv.tv_usec = (io_timeout_ms_ % 1000) * 1000;
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        ::setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
}

bool VineCameraClient::connect_locked(std::string* err) {
    disconnect_locked();
    fd_ = vine_bridge_connect(socket_path_.c_str());
    if (fd_ < 0) {
        if (err) {
            *err = "vine_bridge_connect(" + socket_path_ + ") failed: " + std::strerror(errno);
        }
        return false;
    }
    if (io_timeout_ms_ > 0) {
        struct timeval tv{};
        tv.tv_sec = io_timeout_ms_ / 1000;
        tv.tv_usec = (io_timeout_ms_ % 1000) * 1000;
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        ::setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
    return true;
}

bool VineCameraClient::connect(std::string* err) {
    std::lock_guard<std::mutex> lk(io_mu_);
    return connect_locked(err);
}

void VineCameraClient::disconnect_locked() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

void VineCameraClient::disconnect() {
    std::lock_guard<std::mutex> lk(io_mu_);
    disconnect_locked();
}

bool VineCameraClient::ensure_connected_locked(std::string* err) {
    if (fd_ >= 0) return true;
    return connect_locked(err);
}

bool VineCameraClient::is_session_lost_error(const std::string& err) {
    return err.find("camera stream not configured") != std::string::npos ||
           err.find("no camera device open") != std::string::npos ||
           err.find("CAMERA_DISCONNECTED:") != std::string::npos ||
           err.find("CAMERA_DEVICE_ERROR:") != std::string::npos ||
           err.find("session not connected") != std::string::npos ||
           err.find("vine_bridge server closed connection") != std::string::npos;
}

bool VineCameraClient::transact(uint16_t subsys, uint16_t opcode,
                                const void* req_payload, uint32_t req_len,
                                std::string& resp_payload,
                                int* resp_fds, uint16_t resp_fd_cap, uint16_t* out_nfds,
                                std::string* err, bool allow_auto_connect) {
    std::lock_guard<std::mutex> lk(io_mu_);
    return transact_locked(subsys, opcode, req_payload, req_len, resp_payload,
                           resp_fds, resp_fd_cap, out_nfds, err, allow_auto_connect);
}

bool VineCameraClient::transact_locked(uint16_t subsys, uint16_t opcode,
                                       const void* req_payload, uint32_t req_len,
                                       std::string& resp_payload,
                                       int* resp_fds, uint16_t resp_fd_cap, uint16_t* out_nfds,
                                       std::string* err, bool allow_auto_connect) {
    if (!allow_auto_connect && fd_ < 0) {
        if (err) *err = "session not connected";
        return false;
    }
    if (allow_auto_connect && !ensure_connected_locked(err)) return false;

    const uint32_t seq = next_seq_++;
    if (vine_bridge_send(fd_, subsys, opcode, 0, seq, req_payload, req_len, nullptr, 0) != 0) {
        const int saved = errno;
        if (err) {
            *err = (saved == EAGAIN || saved == EWOULDBLOCK)
                       ? "vine_bridge_send timed out"
                       : std::string("vine_bridge_send failed: ") + std::strerror(saved);
        }
        disconnect_locked();
        return false;
    }

    std::string buf(VINE_BRIDGE_MAX_PAYLOAD, '\0');
    vine_bridge_hdr_t hdr{};
    const int rc = vine_bridge_recv(fd_, &hdr, buf.data(),
                                    static_cast<unsigned int>(buf.size()),
                                    resp_fds, resp_fd_cap);
    if (rc <= 0) {
        const int saved = errno;
        if (err) {
            if (rc == 0) {
                *err = "vine_bridge server closed connection";
            } else if (saved == EAGAIN || saved == EWOULDBLOCK) {
                *err = "vine_bridge_recv timed out";
            } else {
                *err = std::string("vine_bridge_recv failed: ") + std::strerror(saved);
            }
        }
        disconnect_locked();
        return false;
    }
    if (hdr.seq != seq) {
        if (resp_fds && hdr.fd_count > 0) {
            vine_bridge_close_fds(resp_fds, hdr.fd_count);
            if (out_nfds) *out_nfds = 0;
        }
        if (err) {
            *err = "vine_bridge seq mismatch (expected " + std::to_string(seq) +
                   ", got " + std::to_string(hdr.seq) + ")";
        }
        disconnect_locked();
        return false;
    }
    buf.resize(hdr.payload_len);
    if (out_nfds) *out_nfds = hdr.fd_count;

    if ((hdr.flags & VINE_FLAG_ERROR) != 0) {
        if (resp_fds && hdr.fd_count > 0) {
            vine_bridge_close_fds(resp_fds, hdr.fd_count);
            if (out_nfds) *out_nfds = 0;
        }
        if (err) *err = extract_error_msg(buf);
        return false;
    }

    resp_payload = std::move(buf);
    return true;
}

bool VineCameraClient::hello(uint32_t* out_subsys_mask, std::string* err) {
    std::string resp;
    if (!transact(VINE_SUBSYS_CTRL, VINE_CTRL_HELLO, nullptr, 0, resp, nullptr, 0, nullptr, err)) {
        return false;
    }
    if (out_subsys_mask && resp.size() >= sizeof(uint32_t)) {
        uint32_t mask = 0;
        std::memcpy(&mask, resp.data(), sizeof(mask));
        *out_subsys_mask = mask;
    }
    return true;
}

bool VineCameraClient::ping(std::string* err) {
    std::string resp;
    return transact(VINE_SUBSYS_CTRL, VINE_CTRL_PING, nullptr, 0, resp, nullptr, 0, nullptr, err);
}

bool VineCameraClient::list_cameras(std::vector<CameraInfo>& out_cameras,
                                    std::string* out_raw_json,
                                    std::string* err) {
    std::string resp;
    if (!transact(VINE_SUBSYS_CAMERA, VINE_CAM_LIST, nullptr, 0, resp, nullptr, 0, nullptr, err)) {
        return false;
    }
    if (out_raw_json) *out_raw_json = resp;
    if (!parse_camera_list_json(resp, out_cameras)) {
        if (err) *err = "failed to parse VINE_CAM_LIST JSON";
        return false;
    }
    return true;
}

bool VineCameraClient::open_camera_locked(const std::string& camera_id, std::string* err) {
    const auto open_once = [&] {
        std::string resp;
        return transact_locked(VINE_SUBSYS_CAMERA, VINE_CAM_OPEN,
                               camera_id.data(), static_cast<uint32_t>(camera_id.size()),
                               resp, nullptr, 0, nullptr, err, /*allow_auto_connect=*/true);
    };
    if (open_once()) return true;
    // The host daemon may have restarted since the last request. Opening is the
    // first step of a session, so repeating it on a new connection is safe.
    if (fd_ >= 0 || !connect_locked(err)) return false;
    return open_once();
}

bool VineCameraClient::open_camera(const std::string& camera_id, std::string* err) {
    std::lock_guard<std::mutex> lk(io_mu_);
    if (!open_camera_locked(camera_id, err)) return false;
    active_camera_id_ = camera_id;
    active_stream_cfg_ = StreamConfig{};
    has_active_stream_ = false;
    recovery_attempted_ = false;
    return true;
}

bool VineCameraClient::configure_stream_locked(const StreamConfig& req, StreamConfig* out_actual,
                                               std::string* err) {
    std::ostringstream oss;
    oss << "{\"width\":" << req.width
        << ",\"height\":" << req.height
        << ",\"format\":\"" << json_escape(req.format) << "\"";
    if (req.fps > 0) oss << ",\"fps\":" << req.fps;
    oss << '}';
    const std::string body = oss.str();

    std::string resp;
    if (!transact_locked(VINE_SUBSYS_CAMERA, VINE_CAM_CONFIGURE,
                         body.data(), static_cast<uint32_t>(body.size()),
                         resp, nullptr, 0, nullptr, err, /*allow_auto_connect=*/false)) {
        return false;
    }
    if (out_actual && !parse_stream_config_json(resp, *out_actual)) {
        if (err) *err = "failed to parse VINE_CAM_CONFIGURE JSON";
        return false;
    }
    return true;
}

bool VineCameraClient::recover_session_locked(bool include_stream, std::string* err) {
    if (active_camera_id_.empty()) {
        if (err) *err = "no active camera to reopen";
        return false;
    }
    if (fd_ < 0 && !connect_locked(err)) return false;
    if (!open_camera_locked(active_camera_id_, err)) return false;
    if (include_stream) {
        if (!has_active_stream_) {
            if (err) *err = "no active stream to reconfigure";
            return false;
        }
        StreamConfig actual{};
        if (!configure_stream_locked(active_stream_cfg_, &actual, err)) return false;
    }
    return true;
}

bool VineCameraClient::configure_stream(const StreamConfig& req, StreamConfig* out_actual,
                                        std::string* err) {
    std::lock_guard<std::mutex> lk(io_mu_);
    std::string local_err;
    if (configure_stream_locked(req, out_actual, &local_err)) {
        active_stream_cfg_ = req;
        has_active_stream_ = true;
        recovery_attempted_ = false;
        return true;
    }
    if ((fd_ < 0 || is_session_lost_error(local_err)) &&
        !active_camera_id_.empty() && !recovery_attempted_) {
        recovery_attempted_ = true;
        std::string rec_err;
        if (recover_session_locked(/*include_stream=*/false, &rec_err) &&
            configure_stream_locked(req, out_actual, &rec_err)) {
            active_stream_cfg_ = req;
            has_active_stream_ = true;
            recovery_attempted_ = false;
            return true;
        }
        if (err) *err = rec_err.empty() ? local_err : rec_err;
        return false;
    }
    if (err) *err = local_err;
    return false;
}

bool VineCameraClient::capture_one(const CaptureRequest& req, CapturedFrame& out_frame,
                                   std::string* err) {
    out_frame.reset();

    std::ostringstream oss;
    oss << '{';
    bool first = true;
    auto comma = [&] {
        if (!first) oss << ',';
        first = false;
    };
    if (!req.template_name.empty()) {
        comma();
        oss << "\"template\":\"" << json_escape(req.template_name) << '"';
    }
    if (req.exposure_time_ns > 0) {
        comma();
        oss << "\"exposure_time_ns\":" << req.exposure_time_ns;
    }
    if (req.sensitivity > 0) {
        comma();
        oss << "\"sensitivity\":" << req.sensitivity;
    }
    if (req.jpeg_quality >= 1 && req.jpeg_quality <= 100) {
        comma();
        oss << "\"jpeg_quality\":" << req.jpeg_quality;
    }
    if (req.ae_mode >= 0) {
        comma();
        oss << "\"ae_mode\":" << req.ae_mode;
    }
    if (req.af_mode >= 0) {
        comma();
        oss << "\"af_mode\":" << req.af_mode;
    }
    if (req.focus_distance >= 0.0f) {
        comma();
        oss << "\"focus_distance\":" << req.focus_distance;
    }
    if (req.flash_mode >= 0) {
        comma();
        oss << "\"flash_mode\":" << req.flash_mode;
    }
    if (req.crop_region[2] > req.crop_region[0] && req.crop_region[3] > req.crop_region[1]) {
        comma();
        oss << "\"crop_region\":[" << req.crop_region[0] << ',' << req.crop_region[1] << ','
            << req.crop_region[2] << ',' << req.crop_region[3] << ']';
    }
    if (req.repeating) {
        comma();
        oss << "\"repeating\":true";
    }
    oss << '}';
    const std::string body = oss.str();

    std::lock_guard<std::mutex> lk(io_mu_);
    const auto capture_attempt = [&](std::string& attempt_err) -> bool {
        std::string resp;
        int fds[VINE_BRIDGE_MAX_FDS]{};
        for (int& f : fds) f = -1;
        uint16_t nfds = 0;
        if (!transact_locked(VINE_SUBSYS_CAMERA, VINE_CAM_CAPTURE,
                             body.data(), static_cast<uint32_t>(body.size()),
                             resp, fds, VINE_BRIDGE_MAX_FDS, &nfds, &attempt_err,
                             /*allow_auto_connect=*/false)) {
            return false;
        }
        if (nfds < 1 || fds[0] < 0) {
            vine_bridge_close_fds(fds, nfds);
            attempt_err = "VINE_CAM_CAPTURE response missing frame memfd";
            return false;
        }
        if (nfds > 1) {
            vine_bridge_close_fds(fds + 1, static_cast<unsigned short>(nfds - 1));
        }
        if (!parse_frame_metadata_json(resp, out_frame)) {
            ::close(fds[0]);
            attempt_err = "failed to parse VINE_CAM_CAPTURE metadata JSON";
            return false;
        }
        out_frame.memfd = fds[0];
        return true;
    };

    std::string local_err;
    if (capture_attempt(local_err)) {
        recovery_attempted_ = false;
        return true;
    }

    if ((fd_ < 0 || is_session_lost_error(local_err)) &&
        !active_camera_id_.empty() && has_active_stream_ && !recovery_attempted_) {
        recovery_attempted_ = true;
        std::string rec_err;
        if (recover_session_locked(/*include_stream=*/true, &rec_err) &&
            capture_attempt(rec_err)) {
            recovery_attempted_ = false;
            return true;
        }
        if (err) *err = rec_err.empty() ? local_err : rec_err;
        return false;
    }
    if (err) *err = local_err;
    return false;
}

bool VineCameraClient::close_camera(std::string* err) {
    std::lock_guard<std::mutex> lk(io_mu_);
    active_camera_id_.clear();
    active_stream_cfg_ = StreamConfig{};
    has_active_stream_ = false;
    recovery_attempted_ = false;
    if (fd_ < 0) return true;
    std::string resp;
    return transact_locked(VINE_SUBSYS_CAMERA, VINE_CAM_CLOSE, nullptr, 0, resp,
                           nullptr, 0, nullptr, err, /*allow_auto_connect=*/false);
}

bool VineCameraClient::parse_camera_list_json(const std::string& json,
                                              std::vector<CameraInfo>& out_cameras) {
    out_cameras.clear();
    size_t i = 0;
    skip_ws(json, i);
    if (i >= json.size() || json[i] != '[') return false;
    ++i;
    skip_ws(json, i);
    if (i < json.size() && json[i] == ']') return true;

    while (i < json.size()) {
        skip_ws(json, i);
        if (i >= json.size() || json[i] != '{') return false;
        const size_t obj_start = i;
        ++i;

        CameraInfo info;
        skip_ws(json, i);
        if (i < json.size() && json[i] == '}') {
            ++i;
        } else {
            while (i < json.size()) {
                std::string key;
                if (!parse_json_string(json, i, key)) return false;
                skip_ws(json, i);
                if (i >= json.size() || json[i] != ':') return false;
                ++i;

                if (key == "camera_id") {
                    if (!parse_json_string(json, i, info.camera_id)) return false;
                } else if (key == "facing") {
                    if (!parse_json_string(json, i, info.facing)) return false;
                } else if (key == "hardware_level") {
                    if (!parse_json_string(json, i, info.hardware_level)) return false;
                } else if (key == "sensor_orientation") {
                    int64_t v = 0;
                    if (!parse_json_int64(json, i, v)) return false;
                    info.sensor_orientation = static_cast<int32_t>(v);
                } else if (key == "flash_available") {
                    bool b = false;
                    if (!parse_json_bool(json, i, b)) return false;
                    info.flash_available = b;
                } else if (key == "active_array") {
                    if (!parse_json_int32_array(json, i, info.active_array)) return false;
                } else if (key == "pixel_array") {
                    if (!parse_json_int32_array(json, i, info.pixel_array)) return false;
                } else if (key == "physical_size_mm") {
                    if (!parse_json_float_array(json, i, info.physical_size_mm)) return false;
                } else if (key == "focal_lengths") {
                    if (!parse_json_float_array(json, i, info.focal_lengths)) return false;
                } else if (key == "apertures") {
                    if (!parse_json_float_array(json, i, info.apertures)) return false;
                } else if (key == "minimum_focus_distance") {
                    double v = 0.0;
                    if (!parse_json_double(json, i, v)) return false;
                    info.minimum_focus_distance = static_cast<float>(v);
                } else if (key == "capabilities") {
                    if (!parse_json_string_array(json, i, info.capabilities)) return false;
                } else if (key == "capability_ids") {
                    if (!parse_json_u8_array(json, i, info.capability_ids)) return false;
                } else if (key == "streams") {
                    if (!parse_json_streams(json, i, info.streams)) return false;
                } else if (key == "jpeg_max_size") {
                    int64_t v = 0;
                    if (!parse_json_int64(json, i, v)) return false;
                    info.jpeg_max_size = static_cast<int32_t>(v);
                } else if (key == "ae_available_modes") {
                    if (!parse_json_u8_array(json, i, info.ae_available_modes)) return false;
                } else if (key == "ae_available_antibanding_modes") {
                    if (!parse_json_u8_array(json, i, info.ae_available_antibanding_modes)) return false;
                } else if (key == "fps_ranges") {
                    if (!parse_json_fps_ranges(json, i, info.fps_ranges)) return false;
                } else if (key == "ae_compensation_range") {
                    if (!parse_json_int32_array(json, i, info.ae_compensation_range)) return false;
                } else if (key == "ae_compensation_step") {
                    std::vector<int32_t> frac;
                    if (!parse_json_int32_array(json, i, frac)) return false;
                    if (frac.size() >= 2 && frac[1] != 0) {
                        info.has_ae_compensation_step = true;
                        info.ae_compensation_step_num = frac[0];
                        info.ae_compensation_step_den = frac[1];
                    }
                } else if (key == "af_available_modes") {
                    if (!parse_json_u8_array(json, i, info.af_available_modes)) return false;
                } else if (key == "awb_available_modes") {
                    if (!parse_json_u8_array(json, i, info.awb_available_modes)) return false;
                } else if (key == "available_effects") {
                    if (!parse_json_u8_array(json, i, info.available_effects)) return false;
                } else if (key == "available_scene_modes") {
                    if (!parse_json_u8_array(json, i, info.available_scene_modes)) return false;
                } else if (key == "max_regions") {
                    if (!parse_json_int32_array(json, i, info.max_regions)) return false;
                } else if (key == "max_digital_zoom") {
                    double v = 1.0;
                    if (!parse_json_double(json, i, v)) return false;
                    info.max_digital_zoom = static_cast<float>(v);
                } else if (key == "sensitivity_range") {
                    if (!parse_json_int32_array(json, i, info.sensitivity_range)) return false;
                } else if (key == "exposure_time_range") {
                    if (!parse_json_int64_array(json, i, info.exposure_time_range)) return false;
                } else if (key == "max_frame_duration_ns") {
                    int64_t v = 0;
                    if (!parse_json_int64(json, i, v)) return false;
                    info.max_frame_duration_ns = v;
                } else if (key == "timestamp_source") {
                    int64_t v = 0;
                    if (!parse_json_int64(json, i, v)) return false;
                    info.timestamp_source = static_cast<uint8_t>(v);
                } else if (key == "raw") {
                    if (!parse_json_raw_info(json, i, info.raw)) return false;
                } else {
                    if (!skip_json_value(json, i)) return false;
                }

                skip_ws(json, i);
                if (i >= json.size()) return false;
                if (json[i] == '}') { ++i; break; }
                if (json[i] == ',') { ++i; continue; }
                return false;
            }
        }
        info.raw_json = json.substr(obj_start, i - obj_start);
        out_cameras.push_back(std::move(info));

        skip_ws(json, i);
        if (i >= json.size()) return false;
        if (json[i] == ']') return true;
        if (json[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool VineCameraClient::parse_stream_config_json(const std::string& json, StreamConfig& out_cfg) {
    out_cfg = StreamConfig{};
    size_t i = 0;
    skip_ws(json, i);
    if (i >= json.size() || json[i] != '{') return false;
    ++i;
    skip_ws(json, i);
    if (i < json.size() && json[i] == '}') return true;

    while (i < json.size()) {
        std::string key;
        if (!parse_json_string(json, i, key)) return false;
        skip_ws(json, i);
        if (i >= json.size() || json[i] != ':') return false;
        ++i;

        if (key == "width") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_cfg.width = static_cast<int32_t>(v);
        } else if (key == "height") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_cfg.height = static_cast<int32_t>(v);
        } else if (key == "fps") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_cfg.fps = static_cast<int32_t>(v);
        } else if (key == "format") {
            if (!parse_json_string(json, i, out_cfg.format)) return false;
        } else {
            if (!skip_json_value(json, i)) return false;
        }

        skip_ws(json, i);
        if (i >= json.size()) return false;
        if (json[i] == '}') return true;
        if (json[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

bool VineCameraClient::parse_frame_metadata_json(const std::string& json, CapturedFrame& out_frame) {
    out_frame.planes.clear();
    size_t i = 0;
    skip_ws(json, i);
    if (i >= json.size() || json[i] != '{') return false;
    ++i;
    skip_ws(json, i);
    if (i < json.size() && json[i] == '}') return true;

    while (i < json.size()) {
        std::string key;
        if (!parse_json_string(json, i, key)) return false;
        skip_ws(json, i);
        if (i >= json.size() || json[i] != ':') return false;
        ++i;

        if (key == "format") {
            if (!parse_json_string(json, i, out_frame.format)) return false;
        } else if (key == "width") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.width = static_cast<int32_t>(v);
        } else if (key == "height") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.height = static_cast<int32_t>(v);
        } else if (key == "timestamp_ns") {
            if (!parse_json_int64(json, i, out_frame.timestamp_ns)) return false;
        } else if (key == "exposure_time_ns") {
            if (!parse_json_int64(json, i, out_frame.exposure_time_ns)) return false;
        } else if (key == "sensitivity") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.sensitivity = static_cast<int32_t>(v);
        } else if (key == "ae_state") {
            int64_t v = -1;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.ae_state = static_cast<int32_t>(v);
        } else if (key == "af_state") {
            int64_t v = -1;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.af_state = static_cast<int32_t>(v);
        } else if (key == "flash_state") {
            int64_t v = -1;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.flash_state = static_cast<int32_t>(v);
        } else if (key == "focus_distance") {
            double v = -1.0;
            if (!parse_json_double(json, i, v)) return false;
            out_frame.focus_distance = static_cast<float>(v);
        } else if (key == "frame_number") {
            if (!parse_json_int64(json, i, out_frame.frame_number)) return false;
        } else if (key == "total_bytes") {
            int64_t v = 0;
            if (!parse_json_int64(json, i, v)) return false;
            out_frame.total_bytes = static_cast<uint32_t>(v);
        } else if (key == "planes") {
            skip_ws(json, i);
            if (i >= json.size() || json[i] != '[') return false;
            ++i;
            skip_ws(json, i);
            if (i < json.size() && json[i] == ']') {
                ++i;
            } else {
                while (i < json.size()) {
                    skip_ws(json, i);
                    if (i >= json.size() || json[i] != '{') return false;
                    ++i;
                    PlaneInfo p;
                    skip_ws(json, i);
                    if (i < json.size() && json[i] == '}') {
                        ++i;
                    } else {
                        while (i < json.size()) {
                            std::string pk;
                            if (!parse_json_string(json, i, pk)) return false;
                            skip_ws(json, i);
                            if (i >= json.size() || json[i] != ':') return false;
                            ++i;
                            int64_t pv = 0;
                            if (pk == "offset" || pk == "length" ||
                                pk == "row_stride" || pk == "pixel_stride") {
                                if (!parse_json_int64(json, i, pv)) return false;
                                if (pk == "offset") p.offset = static_cast<uint32_t>(pv);
                                else if (pk == "length") p.length = static_cast<uint32_t>(pv);
                                else if (pk == "row_stride") p.row_stride = static_cast<int32_t>(pv);
                                else if (pk == "pixel_stride") p.pixel_stride = static_cast<int32_t>(pv);
                            } else {
                                if (!skip_json_value(json, i)) return false;
                            }
                            skip_ws(json, i);
                            if (i >= json.size()) return false;
                            if (json[i] == '}') { ++i; break; }
                            if (json[i] == ',') { ++i; continue; }
                            return false;
                        }
                    }
                    out_frame.planes.push_back(p);
                    skip_ws(json, i);
                    if (i >= json.size()) return false;
                    if (json[i] == ']') { ++i; break; }
                    if (json[i] == ',') { ++i; continue; }
                    return false;
                }
            }
        } else {
            if (!skip_json_value(json, i)) return false;
        }

        skip_ws(json, i);
        if (i >= json.size()) return false;
        if (json[i] == '}') return true;
        if (json[i] == ',') { ++i; continue; }
        return false;
    }
    return false;
}

}  // namespace vine::camera
