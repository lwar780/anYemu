/*
 * vine_camera_client.h — Reusable C++17 client for the host-side vine_camera
 * bridge over the unified vine_bridge (VBRG v1) Unix-domain transport.
 *
 * Used by both the guest AIDL ICameraProvider daemon (camera_provider_main.cpp)
 * and the host unit tests (test_camera_client.cpp, test_camera_hal_unit.cpp).
 */
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace vine::camera {

struct CameraStreamEntry {
    std::string format;           // "RAW_SENSOR" | "YUV_420_888" | "JPEG"
    int32_t width = 0;
    int32_t height = 0;
    int64_t min_frame_duration_ns = 0;
    int64_t stall_duration_ns = 0;
};

struct RawStaticInfo {
    bool has_color_filter_arrangement = false;
    int32_t color_filter_arrangement = 0;  // 0=RGGB,1=GRBG,2=GBRG,3=BGGR,4=RGB,5=MONO,6=NIR
    bool has_white_level = false;
    int32_t white_level = 0;
    std::vector<int32_t> black_level_pattern;  // 4 ints (RGGB order)
    bool has_ref_illuminant1 = false;
    int32_t reference_illuminant1 = 0;
    bool has_ref_illuminant2 = false;
    int32_t reference_illuminant2 = 0;
    std::vector<int32_t> color_transform1;       // 9 rationals = 18 ints [num,den,...]
    std::vector<int32_t> color_transform2;       // 9 rationals = 18 ints
    std::vector<int32_t> forward_matrix1;        // 9 rationals = 18 ints
    std::vector<int32_t> forward_matrix2;        // 9 rationals = 18 ints
    std::vector<int32_t> calibration_transform1; // 9 rationals = 18 ints
    std::vector<int32_t> calibration_transform2; // 9 rationals = 18 ints
    std::vector<double> noise_profile;           // 2*N doubles (S, O per channel)
};

struct CameraInfo {
    std::string camera_id;
    std::string facing;           // "front" | "back" | "external" | "unknown"
    std::string hardware_level;   // "limited" | "full" | "legacy" | "level_3" | "external" | "unknown"
    int32_t sensor_orientation = 0;
    bool flash_available = false;

    // Static geometry / optics
    std::vector<int32_t> active_array;         // [left, top, width, height]
    std::vector<int32_t> pixel_array;          // [width, height]
    std::vector<float> physical_size_mm;       // [w, h]
    std::vector<float> focal_lengths;
    std::vector<float> apertures;
    float minimum_focus_distance = 0.0f;

    // Capabilities (string names from host, e.g. "backward_compatible", "raw", "manual_sensor")
    std::vector<std::string> capabilities;
    std::vector<uint8_t> capability_ids;

    // Stream configurations
    std::vector<CameraStreamEntry> streams;
    int32_t jpeg_max_size = 0;

    // AE / AF / AWB / Control modes and ranges
    std::vector<uint8_t> ae_available_modes;
    std::vector<uint8_t> ae_available_antibanding_modes;
    std::vector<int32_t> fps_ranges;           // flattened [min, max, ...]
    std::vector<int32_t> ae_compensation_range; // [min, max]
    bool has_ae_compensation_step = false;
    int32_t ae_compensation_step_num = 1;
    int32_t ae_compensation_step_den = 1;
    std::vector<uint8_t> af_available_modes;
    std::vector<uint8_t> awb_available_modes;
    std::vector<uint8_t> available_effects;
    std::vector<uint8_t> available_scene_modes;
    std::vector<int32_t> max_regions;          // [AE, AWB, AF]
    float max_digital_zoom = 1.0f;

    // Sensor ranges
    std::vector<int32_t> sensitivity_range;    // [min, max]
    std::vector<int64_t> exposure_time_range;  // [min_ns, max_ns]
    int64_t max_frame_duration_ns = 0;
    uint8_t timestamp_source = 0;              // 0=UNKNOWN, 1=REALTIME

    // RAW static metadata (only advertised when capability + required keys are present)
    RawStaticInfo raw;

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
    int32_t ae_mode = -1;         // -1 = unset
    int32_t af_mode = -1;         // -1 = unset
    float focus_distance = -1.0f; // < 0 = unset
    int32_t flash_mode = -1;      // -1 = unset
    // ANDROID_SCALER_CROP_REGION (left, top, right, bottom); zero = unset.
    // The guest app turns its zoom into this crop of the sensor active array.
    int32_t crop_region[4] = {0, 0, 0, 0};
    bool repeating = false;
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
    int32_t ae_state = -1;
    int32_t af_state = -1;
    int32_t flash_state = -1;
    float focus_distance = -1.0f;
    int64_t frame_number = -1;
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
    bool is_connected() const;
    const std::string& socket_path() const { return socket_path_; }
    static constexpr int kDefaultIoTimeoutMs = 8000;
    void set_io_timeout_ms(int timeout_ms);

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
    bool connect_locked(std::string* err);
    void disconnect_locked();
    bool ensure_connected_locked(std::string* err);
    bool transact(uint16_t subsys, uint16_t opcode,
                  const void* req_payload, uint32_t req_len,
                  std::string& resp_payload,
                  int* resp_fds, uint16_t resp_fd_cap, uint16_t* out_nfds,
                  std::string* err, bool allow_auto_connect = true);
    bool transact_locked(uint16_t subsys, uint16_t opcode,
                         const void* req_payload, uint32_t req_len,
                         std::string& resp_payload,
                         int* resp_fds, uint16_t resp_fd_cap, uint16_t* out_nfds,
                         std::string* err, bool allow_auto_connect);
    bool open_camera_locked(const std::string& camera_id, std::string* err);
    bool configure_stream_locked(const StreamConfig& req, StreamConfig* out_actual,
                                 std::string* err);
    bool recover_session_locked(bool include_stream, std::string* err);
    static bool is_session_lost_error(const std::string& err);

    std::string socket_path_;
    mutable std::mutex io_mu_;
    int fd_ = -1;
    int io_timeout_ms_ = kDefaultIoTimeoutMs;
    uint32_t next_seq_ = 1;
    std::string active_camera_id_;
    StreamConfig active_stream_cfg_{};
    bool has_active_stream_ = false;
    bool recovery_attempted_ = false;
};

}  // namespace vine::camera
