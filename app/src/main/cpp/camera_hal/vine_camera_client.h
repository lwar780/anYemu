/*
 * vine_camera_client.h — Reusable C++17 client for the host-side vine_camera
 * bridge over the unified vine_bridge (VBRG v1) Unix-domain transport.
 *
 * Used by both the guest AIDL ICameraProvider daemon (camera_provider_main.cpp)
 * and the host unit test (test_camera_client.cpp).
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vine::camera {

struct CameraInfo {
    std::string camera_id;
    std::string facing;           // "front" | "back" | "external" | "unknown"
    std::string hardware_level;   // "limited" | "full" | "legacy" | "level_3" | "external" | "unknown"
    int32_t sensor_orientation = 0;
    bool flash_available = false;
    std::string raw_json;         // preserved object JSON for lossless inspection
};

struct StreamConfig {
    int32_t width = 0;
    int32_t height = 0;
    std::string format;           // "RAW_SENSOR" | "YUV_420_888" | "JPEG"
    int32_t fps = 0;
};

struct CaptureRequest {
    std::string template_name;    // "preview" | "still" (empty = server default)
    int64_t exposure_time_ns = -1;
    int32_t sensitivity = -1;
    int32_t jpeg_quality = -1;
};

struct PlaneInfo {
    uint32_t offset = 0;
    uint32_t length = 0;
    int32_t row_stride = 0;
    int32_t pixel_stride = 0;
};

struct CapturedFrame {
    std::string format;
    int32_t width = 0;
    int32_t height = 0;
    int64_t timestamp_ns = 0;
    int64_t exposure_time_ns = 0;
    int32_t sensitivity = 0;
    uint32_t total_bytes = 0;
    std::vector<PlaneInfo> planes;
    int memfd = -1;               // owned SCM_RIGHTS fd; closed by reset()/dtor

    CapturedFrame() = default;
    CapturedFrame(const CapturedFrame&) = delete;
    CapturedFrame& operator=(const CapturedFrame&) = delete;
    CapturedFrame(CapturedFrame&& other) noexcept;
    CapturedFrame& operator=(CapturedFrame&& other) noexcept;
    ~CapturedFrame();

    void reset();
};

class VineCameraClient {
public:
    explicit VineCameraClient(std::string socket_path);
    ~VineCameraClient();

    VineCameraClient(const VineCameraClient&) = delete;
    VineCameraClient& operator=(const VineCameraClient&) = delete;

    // Default socket path as seen inside the rootless guest (host layout_.run
    // is bind-mounted at /run/user/1000).
    static constexpr const char* kDefaultSocketPath = "/run/user/1000/vine_camera.sock";

    bool connect(std::string* err = nullptr);
    void disconnect();
    bool is_connected() const { return fd_ >= 0; }
    const std::string& socket_path() const { return socket_path_; }

    bool hello(uint32_t* out_subsys_mask, std::string* err = nullptr);
    bool ping(std::string* err = nullptr);

    // Queries host cameras via VINE_CAM_LIST. Populates out_cameras dynamically;
    // out_raw_json (optional) receives the full JSON array string.
    bool list_cameras(std::vector<CameraInfo>& out_cameras,
                      std::string* out_raw_json = nullptr,
                      std::string* err = nullptr);

    bool open_camera(const std::string& camera_id, std::string* err = nullptr);
    bool configure_stream(const StreamConfig& req, StreamConfig* out_actual = nullptr,
                          std::string* err = nullptr);
    bool capture_one(const CaptureRequest& req, CapturedFrame& out_frame,
                     std::string* err = nullptr);
    bool close_camera(std::string* err = nullptr);

    // Exposed for unit testing.
    static bool parse_camera_list_json(const std::string& json,
                                       std::vector<CameraInfo>& out_cameras);
    static bool parse_stream_config_json(const std::string& json, StreamConfig& out_cfg);
    static bool parse_frame_metadata_json(const std::string& json, CapturedFrame& out_frame);

private:
    bool ensure_connected(std::string* err);
    bool transact(uint16_t subsys, uint16_t opcode,
                  const void* req_payload, uint32_t req_len,
                  std::string& resp_payload,
                  int* resp_fds, uint16_t resp_fd_cap, uint16_t* out_nfds,
                  std::string* err);

    std::string socket_path_;
    int fd_ = -1;
    uint32_t next_seq_ = 1;
};

}  // namespace vine::camera
