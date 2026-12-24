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

namespace vine::camera {
namespace {

bool extract_json_string(const std::string& obj, const char* key, std::string& out) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = obj.find(needle);
    if (pos == std::string::npos) return false;
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
    if (pos >= obj.size() || obj[pos] != '"') return false;
    ++pos;
    std::string val;
    while (pos < obj.size() && obj[pos] != '"') {
        if (obj[pos] == '\\' && pos + 1 < obj.size()) {
            ++pos;
            switch (obj[pos]) {
                case '"':  val.push_back('"'); break;
                case '\\': val.push_back('\\'); break;
                case 'n':  val.push_back('\n'); break;
                case 'r':  val.push_back('\r'); break;
                case 't':  val.push_back('\t'); break;
                default:   val.push_back(obj[pos]); break;
            }
        } else {
            val.push_back(obj[pos]);
        }
        ++pos;
    }
    if (pos >= obj.size()) return false;
    out = std::move(val);
    return true;
}

bool extract_json_int64(const std::string& obj, const char* key, int64_t& out) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = obj.find(needle);
    if (pos == std::string::npos) return false;
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
    if (pos >= obj.size()) return false;
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(obj.c_str() + pos, &end, 10);
    if (end == obj.c_str() + pos || errno == ERANGE) return false;
    out = static_cast<int64_t>(v);
    return true;
}

bool extract_json_bool(const std::string& obj, const char* key, bool& out) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = obj.find(needle);
    if (pos == std::string::npos) return false;
    pos = obj.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
    if (obj.compare(pos, 4, "true") == 0) { out = true; return true; }
    if (obj.compare(pos, 5, "false") == 0) { out = false; return true; }
    return false;
}

// Extracts top-level JSON objects inside a JSON array `[ {...}, {...} ]`.
bool split_json_array_objects(const std::string& arr, std::vector<std::string>& out) {
    out.clear();
    size_t pos = arr.find('[');
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < arr.size()) {
        while (pos < arr.size() && (std::isspace(static_cast<unsigned char>(arr[pos])) || arr[pos] == ',')) {
            ++pos;
        }
        if (pos >= arr.size()) return false;
        if (arr[pos] == ']') return true;
        if (arr[pos] != '{') return false;
        const size_t start = pos;
        int depth = 0;
        bool in_str = false;
        bool esc = false;
        for (; pos < arr.size(); ++pos) {
            const char c = arr[pos];
            if (in_str) {
                if (esc) { esc = false; }
                else if (c == '\\') { esc = true; }
                else if (c == '"') { in_str = false; }
                continue;
            }
            if (c == '"') { in_str = true; }
            else if (c == '{') { ++depth; }
            else if (c == '}') {
                --depth;
                if (depth == 0) {
                    out.push_back(arr.substr(start, pos - start + 1));
                    ++pos;
                    break;
                }
            }
        }
        if (depth != 0) return false;
    }
    return false;
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string decode_error_payload(const std::string& payload) {
    if (payload.size() >= sizeof(int32_t)) {
        int32_t neg_errno = 0;
        std::memcpy(&neg_errno, payload.data(), sizeof(int32_t));
        std::string msg = payload.substr(sizeof(int32_t));
        std::ostringstream oss;
        oss << "bridge error " << neg_errno;
        if (!msg.empty()) oss << ": " << msg;
        return oss.str();
    }
    return "bridge error";
}

}  // namespace

CapturedFrame::CapturedFrame(CapturedFrame&& other) noexcept
    : format(std::move(other.format)),
      width(other.width),
      height(other.height),
      timestamp_ns(other.timestamp_ns),
      exposure_time_ns(other.exposure_time_ns),
      sensitivity(other.sensitivity),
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
        total_bytes = other.total_bytes;
        planes = std::move(other.planes);
        memfd = other.memfd;
        other.memfd = -1;
    }
    return *this;
}

CapturedFrame::~CapturedFrame() {
    reset();
}

void CapturedFrame::reset() {
    if (memfd >= 0) {
        ::close(memfd);
        memfd = -1;
    }
    planes.clear();
    width = height = 0;
    timestamp_ns = exposure_time_ns = 0;
    sensitivity = 0;
    total_bytes = 0;
    format.clear();
}

VineCameraClient::VineCameraClient(std::string socket_path)
    : socket_path_(std::move(socket_path)) {}

VineCameraClient::~VineCameraClient() {
    disconnect();
}

bool VineCameraClient::connect(std::string* err) {
    disconnect();
    const int fd = vine_bridge_connect(socket_path_.c_str());
    if (fd < 0) {
        if (err) {
            *err = "vine_bridge_connect(" + socket_path_ + "): " + std::strerror(errno);
        }
        return false;
    }
    fd_ = fd;
    return true;
}

void VineCameraClient::disconnect() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool VineCameraClient::ensure_connected(std::string* err) {
    if (fd_ >= 0) return true;
    return connect(err);
}

bool VineCameraClient::transact(uint16_t subsys, uint16_t opcode,
                                const void* req_payload, uint32_t req_len,
                                std::string& resp_payload,
                                int* resp_fds, uint16_t resp_fd_cap, uint16_t* out_nfds,
                                std::string* err) {
    if (out_nfds) *out_nfds = 0;
    if (!ensure_connected(err)) return false;

    const uint32_t seq = next_seq_++;
    if (vine_bridge_send(fd_, subsys, opcode, 0, seq, req_payload, req_len, nullptr, 0) != 0) {
        if (err) *err = std::string("vine_bridge_send: ") + std::strerror(errno);
        disconnect();
        return false;
    }

    std::vector<char> buf(VINE_BRIDGE_MAX_PAYLOAD);
    vine_bridge_hdr_t hdr{};
    int fds[VINE_BRIDGE_MAX_FDS];
    for (int& f : fds) f = -1;

    const int rc = vine_bridge_recv(fd_, &hdr, buf.data(),
                                    static_cast<unsigned int>(buf.size()),
                                    fds, VINE_BRIDGE_MAX_FDS);
    if (rc <= 0) {
        if (err) {
            *err = (rc == 0) ? "vine_bridge peer closed connection"
                             : std::string("vine_bridge_recv: ") + std::strerror(errno);
        }
        disconnect();
        return false;
    }

    resp_payload.assign(buf.data(), hdr.payload_len);

    if (hdr.flags & VINE_FLAG_ERROR) {
        vine_bridge_close_fds(fds, hdr.fd_count);
        if (err) *err = decode_error_payload(resp_payload);
        return false;
    }

    if (resp_fds && resp_fd_cap > 0) {
        const uint16_t copy_n = (hdr.fd_count < resp_fd_cap) ? hdr.fd_count : resp_fd_cap;
        for (uint16_t i = 0; i < copy_n; ++i) resp_fds[i] = fds[i];
        for (uint16_t i = copy_n; i < hdr.fd_count; ++i) {
            if (fds[i] >= 0) ::close(fds[i]);
        }
        if (out_nfds) *out_nfds = copy_n;
    } else {
        vine_bridge_close_fds(fds, hdr.fd_count);
    }

    return true;
}

bool VineCameraClient::hello(uint32_t* out_subsys_mask, std::string* err) {
    std::string resp;
    if (!transact(VINE_SUBSYS_CTRL, VINE_CTRL_HELLO, nullptr, 0, resp, nullptr, 0, nullptr, err)) {
        return false;
    }
    if (out_subsys_mask) {
        uint32_t mask = 0;
        if (resp.size() >= sizeof(uint32_t)) {
            std::memcpy(&mask, resp.data(), sizeof(uint32_t));
        }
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

bool VineCameraClient::open_camera(const std::string& camera_id, std::string* err) {
    std::string resp;
    return transact(VINE_SUBSYS_CAMERA, VINE_CAM_OPEN,
                    camera_id.data(), static_cast<uint32_t>(camera_id.size()),
                    resp, nullptr, 0, nullptr, err);
}

bool VineCameraClient::configure_stream(const StreamConfig& req, StreamConfig* out_actual,
                                        std::string* err) {
    std::ostringstream oss;
    oss << "{\"width\":" << req.width
        << ",\"height\":" << req.height
        << ",\"format\":\"" << json_escape(req.format)
        << "\",\"fps\":" << req.fps << '}';
    const std::string body = oss.str();
    std::string resp;
    if (!transact(VINE_SUBSYS_CAMERA, VINE_CAM_CONFIGURE,
                  body.data(), static_cast<uint32_t>(body.size()),
                  resp, nullptr, 0, nullptr, err)) {
        return false;
    }
    if (out_actual && !parse_stream_config_json(resp, *out_actual)) {
        if (err) *err = "failed to parse VINE_CAM_CONFIGURE JSON";
        return false;
    }
    return true;
}

bool VineCameraClient::capture_one(const CaptureRequest& req, CapturedFrame& out_frame,
                                   std::string* err) {
    out_frame.reset();
    std::ostringstream oss;
    oss << '{';
    bool first = true;
    auto sep = [&]() { if (!first) oss << ','; first = false; };
    if (!req.template_name.empty()) {
        sep(); oss << "\"template\":\"" << json_escape(req.template_name) << '"';
    }
    if (req.exposure_time_ns >= 0) {
        sep(); oss << "\"exposure_time_ns\":" << req.exposure_time_ns;
    }
    if (req.sensitivity >= 0) {
        sep(); oss << "\"sensitivity\":" << req.sensitivity;
    }
    if (req.jpeg_quality >= 0) {
        sep(); oss << "\"jpeg_quality\":" << req.jpeg_quality;
    }
    oss << '}';
    const std::string body = oss.str();

    std::string resp;
    int fds[1] = {-1};
    uint16_t nfds = 0;
    if (!transact(VINE_SUBSYS_CAMERA, VINE_CAM_CAPTURE,
                  body.data(), static_cast<uint32_t>(body.size()),
                  resp, fds, 1, &nfds, err)) {
        return false;
    }
    if (!parse_frame_metadata_json(resp, out_frame)) {
        if (nfds > 0 && fds[0] >= 0) ::close(fds[0]);
        if (err) *err = "failed to parse VINE_CAM_CAPTURE metadata JSON";
        return false;
    }
    if (nfds > 0) out_frame.memfd = fds[0];
    return true;
}

bool VineCameraClient::close_camera(std::string* err) {
    std::string resp;
    return transact(VINE_SUBSYS_CAMERA, VINE_CAM_CLOSE, nullptr, 0, resp, nullptr, 0, nullptr, err);
}

bool VineCameraClient::parse_camera_list_json(const std::string& json,
                                              std::vector<CameraInfo>& out_cameras) {
    out_cameras.clear();
    std::vector<std::string> objects;
    if (!split_json_array_objects(json, objects)) return false;
    for (const auto& obj : objects) {
        CameraInfo info;
        if (!extract_json_string(obj, "camera_id", info.camera_id)) continue;
        extract_json_string(obj, "facing", info.facing);
        extract_json_string(obj, "hardware_level", info.hardware_level);
        int64_t orient = 0;
        if (extract_json_int64(obj, "sensor_orientation", orient)) {
            info.sensor_orientation = static_cast<int32_t>(orient);
        }
        extract_json_bool(obj, "flash_available", info.flash_available);
        info.raw_json = obj;
        out_cameras.push_back(std::move(info));
    }
    return true;
}

bool VineCameraClient::parse_stream_config_json(const std::string& json, StreamConfig& out_cfg) {
    int64_t w = 0, h = 0, fps = 0;
    std::string fmt;
    if (!extract_json_int64(json, "width", w) ||
        !extract_json_int64(json, "height", h) ||
        !extract_json_string(json, "format", fmt)) {
        return false;
    }
    extract_json_int64(json, "fps", fps);
    out_cfg.width = static_cast<int32_t>(w);
    out_cfg.height = static_cast<int32_t>(h);
    out_cfg.format = std::move(fmt);
    out_cfg.fps = static_cast<int32_t>(fps);
    return true;
}

bool VineCameraClient::parse_frame_metadata_json(const std::string& json, CapturedFrame& out_frame) {
    int64_t w = 0, h = 0, ts = 0, exp = 0, sens = 0, total = 0;
    if (!extract_json_string(json, "format", out_frame.format) ||
        !extract_json_int64(json, "width", w) ||
        !extract_json_int64(json, "height", h)) {
        return false;
    }
    out_frame.width = static_cast<int32_t>(w);
    out_frame.height = static_cast<int32_t>(h);
    if (extract_json_int64(json, "timestamp_ns", ts)) out_frame.timestamp_ns = ts;
    if (extract_json_int64(json, "exposure_time_ns", exp)) out_frame.exposure_time_ns = exp;
    if (extract_json_int64(json, "sensitivity", sens)) out_frame.sensitivity = static_cast<int32_t>(sens);
    if (extract_json_int64(json, "total_bytes", total)) out_frame.total_bytes = static_cast<uint32_t>(total);

    out_frame.planes.clear();
    const size_t ppos = json.find("\"planes\"");
    if (ppos != std::string::npos) {
        std::vector<std::string> plane_objs;
        if (split_json_array_objects(json.substr(ppos), plane_objs)) {
            for (const auto& po : plane_objs) {
                PlaneInfo pi;
                int64_t v = 0;
                if (extract_json_int64(po, "offset", v)) pi.offset = static_cast<uint32_t>(v);
                if (extract_json_int64(po, "length", v)) pi.length = static_cast<uint32_t>(v);
                if (extract_json_int64(po, "row_stride", v)) pi.row_stride = static_cast<int32_t>(v);
                if (extract_json_int64(po, "pixel_stride", v)) pi.pixel_stride = static_cast<int32_t>(v);
                out_frame.planes.push_back(pi);
            }
        }
    }
    return true;
}

}  // namespace vine::camera
