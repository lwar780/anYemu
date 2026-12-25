/*
 * vine_camera_main.cpp — Host-side dynamic Camera2 bridge executable for anYemu.
 *
 * Exposes host Android cameras over the unified vine_bridge framed Unix-domain
 * transport (app/src/main/cpp/bridge/vine_bridge.h) using Android NDK Camera2
 * (ACameraManager / ACameraDevice / AImageReader). Camera IDs, stream formats,
 * resolutions, and frame rates are queried dynamically from the host — zero
 * hardcoded device specs.
 *
 * Usage:
 *   vine_camera --socket <path>
 *   (or libvine_camera.so --socket /data/user/0/<pkg>/files/vine_camera.sock)
 *
 * Wire protocol (VINE_SUBSYS_CAMERA over VBRG v1):
 *   CTRL:
 *     VINE_CTRL_HELLO -> resp uint32_t subsys_bitmask (CTRL | CAMERA)
 *     VINE_CTRL_PING  -> resp empty
 *   CAMERA:
 *     VINE_CAM_LIST      req:  (empty)
 *                        resp: JSON array of host CameraCharacteristics[]
 *     VINE_CAM_OPEN      req:  utf8 camera_id (from VINE_CAM_LIST)
 *                        resp: empty (or VINE_FLAG_ERROR)
 *     VINE_CAM_CONFIGURE req:  JSON {"width":W,"height":H,"format":"RAW_SENSOR|YUV_420_888|JPEG","fps":F}
 *                        resp: JSON {"width":W,"height":H,"format":"...","fps":F}
 *     VINE_CAM_CAPTURE   req:  optional JSON {"template":"preview|still",
 *                                             "exposure_time_ns":N,"sensitivity":ISO,"jpeg_quality":Q}
 *                        resp: JSON metadata (format, width, height, timestamp_ns, planes[])
 *                              + 1 SCM_RIGHTS memfd containing packed plane bytes
 *     VINE_CAM_CLOSE     req:  (empty)
 *                        resp: empty
 *
 * CMake snippet (lead integration in app/src/main/cpp/CMakeLists.txt):
 *   find_library(camera2ndk-lib camera2ndk)
 *   find_library(mediandk-lib mediandk)
 *   if(camera2ndk-lib AND mediandk-lib)
 *       add_executable(vine_camera camera/vine_camera_main.cpp)
 *       target_link_libraries(vine_camera PRIVATE vine_core ${camera2ndk-lib} ${mediandk-lib} ${android-lib} ${log-lib})
 *       set_target_properties(vine_camera PROPERTIES PREFIX "lib" SUFFIX ".so" OUTPUT_NAME "vine_camera")
 *       target_link_options(vine_camera PRIVATE -Wl,-z,max-page-size=16384)
 *   endif()
 */

#include "bridge/vine_bridge.h"

#include <android/log.h>
#include <camera/NdkCameraCaptureSession.h>
#include <camera/NdkCameraDevice.h>
#include <camera/NdkCameraError.h>
#include <camera/NdkCameraManager.h>
#include <camera/NdkCameraMetadata.h>
#include <camera/NdkCameraMetadataTags.h>
#include <camera/NdkCaptureRequest.h>
#include <media/NdkImage.h>
#include <media/NdkImageReader.h>

#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <condition_variable>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <dlfcn.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef __NR_memfd_create
#  if defined(__aarch64__)
#    define __NR_memfd_create 279
#  elif defined(__arm__)
#    define __NR_memfd_create 385
#  elif defined(__x86_64__)
#    define __NR_memfd_create 319
#  elif defined(__i386__)
#    define __NR_memfd_create 356
#  endif
#endif

#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "vine_camera", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "vine_camera", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "vine_camera", __VA_ARGS__)

namespace {

volatile sig_atomic_t g_stop = 0;

void on_signal(int) {
    g_stop = 1;
}

int create_memfd(const char* name, size_t size) {
#ifdef __NR_memfd_create
    const int fd = static_cast<int>(::syscall(__NR_memfd_create, name, MFD_CLOEXEC));
    if (fd < 0) return -1;
    if (size > 0 && ::ftruncate(fd, static_cast<off_t>(size)) != 0) {
        const int saved = errno;
        ::close(fd);
        errno = saved;
        return -1;
    }
    return fd;
#else
    (void)name;
    (void)size;
    errno = ENOSYS;
    return -1;
#endif
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

// Minimal JSON field extractors (avoids adding a JSON library dependency).
bool json_find_value(const std::string& json, const char* key, size_t& out_pos) {
    const std::string needle = std::string("\"") + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos += needle.size();
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    if (pos >= json.size() || json[pos] != ':') return false;
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    if (pos >= json.size()) return false;
    out_pos = pos;
    return true;
}

bool json_get_int64(const std::string& json, const char* key, int64_t& out) {
    size_t pos = 0;
    if (!json_find_value(json, key, pos)) return false;
    char* end = nullptr;
    const long long val = std::strtoll(json.c_str() + pos, &end, 10);
    if (end == json.c_str() + pos) return false;
    out = static_cast<int64_t>(val);
    return true;
}

bool json_get_string(const std::string& json, const char* key, std::string& out) {
    size_t pos = 0;
    if (!json_find_value(json, key, pos)) return false;
    if (json[pos] != '"') return false;
    ++pos;
    std::string res;
    while (pos < json.size() && json[pos] != '"') {
        if (json[pos] == '\\' && pos + 1 < json.size()) ++pos;
        res.push_back(json[pos++]);
    }
    if (pos >= json.size() || json[pos] != '"') return false;
    out = std::move(res);
    return true;
}

bool json_get_double(const std::string& json, const char* key, double& out) {
    size_t pos = 0;
    if (!json_find_value(json, key, pos)) return false;
    char* end = nullptr;
    const double val = std::strtod(json.c_str() + pos, &end);
    if (end == json.c_str() + pos) return false;
    out = val;
    return true;
}

bool json_get_bool(const std::string& json, const char* key, bool& out) {
    size_t pos = 0;
    if (!json_find_value(json, key, pos)) return false;
    if (json.compare(pos, 4, "true") == 0) {
        out = true;
        return true;
    }
    if (json.compare(pos, 5, "false") == 0) {
        out = false;
        return true;
    }
    return false;
}

// JSON array of four ints, e.g. "crop_region":[l,t,r,b]
bool json_get_i32_array4(const std::string& json, const char* key, int32_t out[4]) {
    size_t pos = 0;
    if (!json_find_value(json, key, pos)) return false;
    if (pos >= json.size() || json[pos] != '[') return false;
    ++pos;
    for (int n = 0; n < 4; ++n) {
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == ',')) ++pos;
        if (pos >= json.size()) return false;
        const char* start = json.c_str() + pos;
        char* end = nullptr;
        const long v = std::strtol(start, &end, 10);
        if (end == start) return false;
        out[n] = static_cast<int32_t>(v);
        pos = static_cast<size_t>(end - json.c_str());
    }
    return true;
}

const char* format_to_name(int32_t fmt) {
    switch (fmt) {
        case AIMAGE_FORMAT_RAW16:  return "RAW_SENSOR";
        case AIMAGE_FORMAT_YUV_420_888: return "YUV_420_888";
        case AIMAGE_FORMAT_JPEG:        return "JPEG";
        default:                        return "UNKNOWN";
    }
}

bool parse_format_name(const std::string& name, int32_t& out_fmt) {
    if (name == "RAW_SENSOR" || name == "RAW") {
        out_fmt = AIMAGE_FORMAT_RAW16;
        return true;
    }
    if (name == "YUV_420_888" || name == "YUV") {
        out_fmt = AIMAGE_FORMAT_YUV_420_888;
        return true;
    }
    if (name == "JPEG") {
        out_fmt = AIMAGE_FORMAT_JPEG;
        return true;
    }
    return false;
}

const char* facing_to_name(uint8_t facing) {
    switch (facing) {
        case ACAMERA_LENS_FACING_FRONT:    return "front";
        case ACAMERA_LENS_FACING_BACK:     return "back";
        case ACAMERA_LENS_FACING_EXTERNAL: return "external";
        default:                           return "unknown";
    }
}

const char* hw_level_to_name(uint8_t level) {
    switch (level) {
        case ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL_LIMITED:  return "limited";
        case ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL_FULL:     return "full";
        case ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL_LEGACY:   return "legacy";
        case ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL_3:        return "level_3";
        case ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL_EXTERNAL: return "external";
        default:                                             return "unknown";
    }
}

int send_error(int fd, uint16_t subsys, uint16_t opcode, uint32_t seq,
               int32_t neg_errno, const std::string& msg) {
    std::vector<uint8_t> buf(sizeof(int32_t) + msg.size());
    std::memcpy(buf.data(), &neg_errno, sizeof(int32_t));
    if (!msg.empty()) std::memcpy(buf.data() + sizeof(int32_t), msg.data(), msg.size());
    return vine_bridge_send(fd, subsys, opcode, VINE_FLAG_RESPONSE | VINE_FLAG_ERROR, seq,
                            buf.data(), static_cast<uint32_t>(buf.size()), nullptr, 0);
}

int send_ok(int fd, uint16_t subsys, uint16_t opcode, uint32_t seq,
            const void* payload = nullptr, uint32_t len = 0,
            const int* fds = nullptr, uint16_t nfds = 0) {
    return vine_bridge_send(fd, subsys, opcode, VINE_FLAG_RESPONSE, seq,
                            payload, len, fds, nfds);
}

// Guest-visible codes for the host privacy/ownership refusals. The payload also
// starts with the symbolic name so the guest can report the exact reason even
// when it only surfaces the error string.
constexpr int32_t kErrCameraDisabled = -EACCES;
constexpr int32_t kErrCameraInUse = -EBUSY;
constexpr int32_t kErrPermissionDenied = -EPERM;
constexpr int32_t kErrCameraDisconnected = -ENODEV;

int32_t map_camera_status(camera_status_t st, const char* what, std::string& out_err) {
    const std::string detail = std::string(what) + " failed: " + std::to_string(static_cast<int>(st));
    switch (st) {
        case ACAMERA_ERROR_CAMERA_DISABLED:
            out_err = "CAMERA_DISABLED: " + detail;
            return kErrCameraDisabled;
        case ACAMERA_ERROR_CAMERA_IN_USE:
        case ACAMERA_ERROR_MAX_CAMERA_IN_USE:
            out_err = "CAMERA_IN_USE: " + detail;
            return kErrCameraInUse;
        case ACAMERA_ERROR_PERMISSION_DENIED:
            out_err = "PERMISSION_DENIED: " + detail;
            return kErrPermissionDenied;
        case ACAMERA_ERROR_CAMERA_DISCONNECTED:
            out_err = "CAMERA_DISCONNECTED: " + detail;
            return kErrCameraDisconnected;
        case ACAMERA_ERROR_CAMERA_DEVICE:
            out_err = "CAMERA_DEVICE_ERROR: " + detail;
            return -EIO;
        default:
            out_err = detail;
            return -EIO;
    }
}

struct CapturedPlane {
    int32_t row_stride = 0;
    int32_t pixel_stride = 0;
    uint32_t offset = 0;
    uint32_t length = 0;
};

struct CapturedFrame {
    bool ready = false;
    bool failed = false;
    int memfd = -1;
    uint32_t total_bytes = 0;
    int32_t width = 0;
    int32_t height = 0;
    int32_t format = 0;
    int64_t timestamp_ns = 0;
    int64_t exposure_time_ns = 0;
    int32_t sensitivity = 0;
    int32_t ae_state = -1;
    int32_t af_state = -1;
    int32_t flash_state = -1;
    float focus_distance = -1.0f;
    int64_t frame_number = -1;
    std::vector<CapturedPlane> planes;
    std::string error;

    void reset() {
        ready = false;
        failed = false;
        if (memfd >= 0) {
            ::close(memfd);
            memfd = -1;
        }
        total_bytes = 0;
        width = 0;
        height = 0;
        format = 0;
        timestamp_ns = 0;
        exposure_time_ns = 0;
        sensitivity = 0;
        ae_state = -1;
        af_state = -1;
        flash_state = -1;
        focus_distance = -1.0f;
        frame_number = -1;
        planes.clear();
        error.clear();
    }
};

struct CameraBridge {
    ACameraManager* manager = nullptr;
    ACameraDevice* device = nullptr;
    AImageReader* reader = nullptr;
    ACaptureSessionOutputContainer* output_container = nullptr;
    ACaptureSessionOutput* session_output = nullptr;
    ACameraCaptureSession* session = nullptr;

    std::string open_camera_id;
    int32_t cfg_width = 0;
    int32_t cfg_height = 0;
    int32_t cfg_format = 0;
    int32_t cfg_fps = 0;

    // Serializes NDK camera calls across the client loop and the idle watchdog.
    // Lock order: api_mu before mu. Callbacks only take mu.
    std::recursive_mutex api_mu;
    std::mutex mu;
    std::condition_variable cv;
    bool device_disconnected = false;
    int device_error = 0;
    bool session_ready = false;
    bool capture_waiting = false;
    bool metadata_ready = false;
    bool repeating_active = false;
    int64_t frame_counter = 0;
    int64_t last_exposure_ns = 0;
    int32_t last_sensitivity = 0;
    int32_t last_ae_state = -1;
    int32_t last_af_state = -1;
    int32_t last_flash_state = -1;
    float last_focus_distance = -1.0f;
    std::string last_repeating_key;
    CapturedFrame pending_frame;
    CapturedFrame latest_frame;
    ACaptureRequest* repeating_req = nullptr;
    ACameraOutputTarget* repeating_target = nullptr;
    std::chrono::steady_clock::time_point last_request_time{};
    bool has_request_time = false;
    // Survives close_device() so the next request can tell the guest why the
    // camera went away instead of a generic "not configured" error.
    bool camera_lost = false;
    int32_t camera_lost_errno = 0;
    std::string camera_lost_msg;
    std::thread watch_thread;
    std::mutex watch_mu;
    std::condition_variable watch_cv;
    bool watch_stop = false;
    bool watch_started = false;

    ~CameraBridge() {
        stop_watchdog();
        close_device();
        if (manager) {
            ACameraManager_delete(manager);
            manager = nullptr;
        }
    }

    bool init() {
        manager = ACameraManager_create();
        if (!manager) {
            LOGE("ACameraManager_create failed");
            return false;
        }
        start_watchdog();
        return true;
    }

    void start_watchdog() {
        std::lock_guard<std::mutex> lk(watch_mu);
        if (watch_started) return;
        watch_stop = false;
        try {
            watch_thread = std::thread([this] { watchdog_loop(); });
            watch_started = true;
        } catch (...) {
            LOGW("failed to start camera watchdog thread");
        }
    }

    void stop_watchdog() {
        bool started = false;
        {
            std::lock_guard<std::mutex> lk(watch_mu);
            started = watch_started;
            if (started) watch_stop = true;
        }
        if (!started) return;
        watch_cv.notify_all();
        if (watch_thread.joinable()) watch_thread.join();
        std::lock_guard<std::mutex> lk(watch_mu);
        watch_started = false;
    }

    void note_camera_lost_locked() {
        if (camera_lost) return;
        if (device_disconnected) {
            camera_lost = true;
            camera_lost_errno = kErrCameraDisconnected;
            camera_lost_msg = "CAMERA_DISCONNECTED: host camera was disconnected";
        } else if (device_error != 0) {
            camera_lost = true;
            camera_lost_errno = -EIO;
            camera_lost_msg = "CAMERA_DEVICE_ERROR: host camera error " + std::to_string(device_error);
        }
    }

    int32_t take_lost_locked(std::string& out_err) {
        if (!camera_lost) return 0;
        out_err = camera_lost_msg;
        const int32_t code = camera_lost_errno;
        camera_lost = false;
        camera_lost_errno = 0;
        camera_lost_msg.clear();
        return code;
    }

    // Releases everything held by a lost/disconnected camera and returns the
    // one-shot error for the guest. Caller must hold api_mu.
    bool handle_lost_camera(std::string& out_err, int32_t& out_code) {
        bool lost = false;
        {
            std::lock_guard<std::mutex> lk(mu);
            note_camera_lost_locked();
            lost = camera_lost;
        }
        if (!lost) return false;
        close_device();
        {
            std::lock_guard<std::mutex> lk(mu);
            out_code = take_lost_locked(out_err);
        }
        if (out_code == 0) {
            out_code = kErrCameraDisconnected;
            out_err = "CAMERA_DISCONNECTED: host camera was disconnected";
        }
        return true;
    }

    void watchdog_loop() {
        constexpr auto kIdleTimeout = std::chrono::milliseconds(1000);
        std::unique_lock<std::mutex> wl(watch_mu);
        while (!watch_stop) {
            if (watch_cv.wait_for(wl, std::chrono::milliseconds(250), [this] { return watch_stop; })) break;
            wl.unlock();

            bool maybe_lost = false;
            bool maybe_idle = false;
            {
                std::lock_guard<std::mutex> lk(mu);
                note_camera_lost_locked();
                maybe_lost = camera_lost && !capture_waiting;
                maybe_idle = repeating_active && has_request_time && !capture_waiting &&
                    (std::chrono::steady_clock::now() - last_request_time) > kIdleTimeout;
            }
            if (maybe_lost || maybe_idle) {
                std::lock_guard<std::recursive_mutex> api(api_mu);
                bool do_lost = false;
                bool do_idle = false;
                {
                    std::lock_guard<std::mutex> lk(mu);
                    do_lost = camera_lost && device != nullptr && !capture_waiting;
                    do_idle = repeating_active && has_request_time && !capture_waiting &&
                        (std::chrono::steady_clock::now() - last_request_time) > kIdleTimeout;
                }
                if (do_lost) {
                    LOGW("host camera lost while idle; releasing device");
                    close_device();
                } else if (do_idle) {
                    LOGI("guest stopped requesting frames; stopping repeating preview");
                    stop_repeating();
                }
            }
            wl.lock();
        }
    }

    void stop_repeating() {
        std::lock_guard<std::recursive_mutex> api(api_mu);
        bool was_repeating = false;
        {
            std::lock_guard<std::mutex> lk(mu);
            was_repeating = repeating_active;
        }
        if (session && was_repeating) {
            ACameraCaptureSession_stopRepeating(session);
        }
        if (repeating_req && repeating_target) {
            ACaptureRequest_removeTarget(repeating_req, repeating_target);
        }
        if (repeating_target) {
            ACameraOutputTarget_free(repeating_target);
            repeating_target = nullptr;
        }
        if (repeating_req) {
            ACaptureRequest_free(repeating_req);
            repeating_req = nullptr;
        }
        std::lock_guard<std::mutex> lk(mu);
        repeating_active = false;
        last_repeating_key.clear();
        latest_frame.reset();
    }

    void close_stream() {
        std::lock_guard<std::recursive_mutex> api(api_mu);
        stop_repeating();
        if (session) {
            ACameraCaptureSession_close(session);
            session = nullptr;
        }
        if (output_container) {
            if (session_output) {
                ACaptureSessionOutputContainer_remove(output_container, session_output);
            }
            ACaptureSessionOutputContainer_free(output_container);
            output_container = nullptr;
        }
        if (session_output) {
            ACaptureSessionOutput_free(session_output);
            session_output = nullptr;
        }
        if (reader) {
            AImageReader_delete(reader);
            reader = nullptr;
        }
        std::lock_guard<std::mutex> lk(mu);
        session_ready = false;
        capture_waiting = false;
        metadata_ready = false;
        pending_frame.reset();
        cfg_width = 0;
        cfg_height = 0;
        cfg_format = 0;
        cfg_fps = 0;
    }

    void close_device() {
        std::lock_guard<std::recursive_mutex> api(api_mu);
        close_stream();
        if (device) {
            ACameraDevice_close(device);
            device = nullptr;
        }
        open_camera_id.clear();
        std::lock_guard<std::mutex> lk(mu);
        device_disconnected = false;
        device_error = 0;
        // camera_lost intentionally survives so the guest can be told why the
        // stream stopped; open_camera() clears it for a fresh attempt.
    }

    std::string list_cameras_json(int32_t& out_err) {
        out_err = 0;
        ACameraIdList* list = nullptr;
        const camera_status_t st = ACameraManager_getCameraIdList(manager, &list);
        if (st != ACAMERA_OK || !list) {
            LOGE("ACameraManager_getCameraIdList failed: %d", static_cast<int>(st));
            out_err = -EIO;
            return {};
        }

        std::ostringstream oss;
        oss << '[';
        for (int i = 0; i < list->numCameras; ++i) {
            if (i > 0) oss << ',';
            const char* id = list->cameraIds[i];
            oss << "{\"camera_id\":\"" << json_escape(id ? id : "") << "\"";

            ACameraMetadata* meta = nullptr;
            if (id && ACameraManager_getCameraCharacteristics(manager, id, &meta) == ACAMERA_OK && meta) {
                ACameraMetadata_const_entry e{};

                if (ACameraMetadata_getConstEntry(meta, ACAMERA_LENS_FACING, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"facing\":\"" << facing_to_name(e.data.u8[0]) << "\"";
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_ORIENTATION, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"sensor_orientation\":" << e.data.i32[0];
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"hardware_level\":\"" << hw_level_to_name(e.data.u8[0]) << "\"";
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_FLASH_INFO_AVAILABLE, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"flash_available\":" << (e.data.u8[0] ? "true" : "false");
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_ACTIVE_ARRAY_SIZE, &e) == ACAMERA_OK && e.count >= 4) {
                    oss << ",\"active_array\":["
                        << e.data.i32[0] << ',' << e.data.i32[1] << ','
                        << e.data.i32[2] << ',' << e.data.i32[3] << ']';
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_PIXEL_ARRAY_SIZE, &e) == ACAMERA_OK && e.count >= 2) {
                    oss << ",\"pixel_array\":[" << e.data.i32[0] << ',' << e.data.i32[1] << ']';
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_PHYSICAL_SIZE, &e) == ACAMERA_OK && e.count >= 2) {
                    oss << ",\"physical_size_mm\":[" << e.data.f[0] << ',' << e.data.f[1] << ']';
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_LENS_INFO_AVAILABLE_FOCAL_LENGTHS, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"focal_lengths\":[";
                    for (uint32_t j = 0; j < e.count; ++j) {
                        if (j > 0) oss << ',';
                        oss << e.data.f[j];
                    }
                    oss << ']';
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_LENS_INFO_AVAILABLE_APERTURES, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"apertures\":[";
                    for (uint32_t j = 0; j < e.count; ++j) {
                        if (j > 0) oss << ',';
                        oss << e.data.f[j];
                    }
                    oss << ']';
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES, &e) == ACAMERA_OK && e.count >= 2) {
                    oss << ",\"fps_ranges\":[";
                    bool first = true;
                    for (uint32_t j = 0; j + 1 < e.count; j += 2) {
                        if (!first) oss << ',';
                        first = false;
                        oss << '[' << e.data.i32[j] << ',' << e.data.i32[j + 1] << ']';
                    }
                    oss << ']';
                }
                auto emit_u8_array = [&](const char* key, acamera_metadata_tag_t tag) {
                    if (ACameraMetadata_getConstEntry(meta, tag, &e) == ACAMERA_OK && e.count > 0) {
                        oss << ",\"" << key << "\":[";
                        for (uint32_t j = 0; j < e.count; ++j) {
                            if (j > 0) oss << ',';
                            oss << static_cast<int>(e.data.u8[j]);
                        }
                        oss << ']';
                    }
                };
                auto emit_i32_array = [&](const char* key, acamera_metadata_tag_t tag) {
                    if (ACameraMetadata_getConstEntry(meta, tag, &e) == ACAMERA_OK && e.count > 0) {
                        oss << ",\"" << key << "\":[";
                        for (uint32_t j = 0; j < e.count; ++j) {
                            if (j > 0) oss << ',';
                            oss << e.data.i32[j];
                        }
                        oss << ']';
                    }
                };
                auto emit_i64_array = [&](const char* key, acamera_metadata_tag_t tag) {
                    if (ACameraMetadata_getConstEntry(meta, tag, &e) == ACAMERA_OK && e.count > 0) {
                        oss << ",\"" << key << "\":[";
                        for (uint32_t j = 0; j < e.count; ++j) {
                            if (j > 0) oss << ',';
                            oss << e.data.i64[j];
                        }
                        oss << ']';
                    }
                };
                auto emit_rational_array = [&](const char* key, acamera_metadata_tag_t tag) {
                    if (ACameraMetadata_getConstEntry(meta, tag, &e) == ACAMERA_OK && e.count > 0) {
                        oss << ",\"" << key << "\":[";
                        for (uint32_t j = 0; j < e.count; ++j) {
                            if (j > 0) oss << ',';
                            oss << e.data.r[j].numerator << ',' << e.data.r[j].denominator;
                        }
                        oss << ']';
                    }
                };

                // Capabilities + strict RAW gating (capability AND all required RAW keys)
                bool has_raw_cap = false;
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_REQUEST_AVAILABLE_CAPABILITIES, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"capability_ids\":[";
                    for (uint32_t j = 0; j < e.count; ++j) {
                        if (j > 0) oss << ',';
                        oss << static_cast<int>(e.data.u8[j]);
                        if (e.data.u8[j] == ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_RAW) {
                            has_raw_cap = true;
                        }
                    }
                    oss << ']';
                    oss << ",\"capabilities\":[";
                    bool first_cap = true;
                    for (uint32_t j = 0; j < e.count; ++j) {
                        const char* cname = nullptr;
                        switch (e.data.u8[j]) {
                            case ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_BACKWARD_COMPATIBLE: cname = "backward_compatible"; break;
                            case ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_MANUAL_SENSOR: cname = "manual_sensor"; break;
                            case ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_MANUAL_POST_PROCESSING: cname = "manual_post_processing"; break;
                            case ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_RAW: cname = "raw"; break;
                            case ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_READ_SENSOR_SETTINGS: cname = "read_sensor_settings"; break;
                            case ACAMERA_REQUEST_AVAILABLE_CAPABILITIES_BURST_CAPTURE: cname = "burst_capture"; break;
                            default: break;
                        }
                        if (cname) {
                            if (!first_cap) oss << ',';
                            first_cap = false;
                            oss << '"' << cname << '"';
                        }
                    }
                    oss << ']';
                }

                ACameraMetadata_const_entry e_cfa{}, e_wl{}, e_bl{}, e_ri1{}, e_ct1{}, e_cal1{}, e_fm1{}, e_np{};
                const bool has_raw_keys = has_raw_cap &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT, &e_cfa) == ACAMERA_OK && e_cfa.count > 0 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_WHITE_LEVEL, &e_wl) == ACAMERA_OK && e_wl.count > 0 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_BLACK_LEVEL_PATTERN, &e_bl) == ACAMERA_OK && e_bl.count >= 4 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_REFERENCE_ILLUMINANT1, &e_ri1) == ACAMERA_OK && e_ri1.count > 0 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_COLOR_TRANSFORM1, &e_ct1) == ACAMERA_OK && e_ct1.count >= 9 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_CALIBRATION_TRANSFORM1, &e_cal1) == ACAMERA_OK && e_cal1.count >= 9 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_FORWARD_MATRIX1, &e_fm1) == ACAMERA_OK && e_fm1.count >= 9 &&
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_NOISE_PROFILE, &e_np) == ACAMERA_OK && e_np.count >= 2;

                if (ACameraMetadata_getConstEntry(meta, ACAMERA_LENS_INFO_MINIMUM_FOCUS_DISTANCE, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"minimum_focus_distance\":" << e.data.f[0];
                }
                if (ACameraMetadata_getConstEntry(meta, 0x00070008u /* ANDROID_JPEG_MAX_SIZE; not exported by the NDK */, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"jpeg_max_size\":" << e.data.i32[0];
                }

                emit_u8_array("ae_available_modes", ACAMERA_CONTROL_AE_AVAILABLE_MODES);
                emit_u8_array("ae_available_antibanding_modes", ACAMERA_CONTROL_AE_AVAILABLE_ANTIBANDING_MODES);
                emit_i32_array("ae_compensation_range", ACAMERA_CONTROL_AE_COMPENSATION_RANGE);
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_CONTROL_AE_COMPENSATION_STEP, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"ae_compensation_step\":[" << e.data.r[0].numerator << ',' << e.data.r[0].denominator << ']';
                }
                emit_u8_array("af_available_modes", ACAMERA_CONTROL_AF_AVAILABLE_MODES);
                emit_u8_array("awb_available_modes", ACAMERA_CONTROL_AWB_AVAILABLE_MODES);
                emit_u8_array("available_effects", ACAMERA_CONTROL_AVAILABLE_EFFECTS);
                emit_u8_array("available_scene_modes", ACAMERA_CONTROL_AVAILABLE_SCENE_MODES);
                emit_i32_array("max_regions", ACAMERA_CONTROL_MAX_REGIONS);
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SCALER_AVAILABLE_MAX_DIGITAL_ZOOM, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"max_digital_zoom\":" << e.data.f[0];
                }
                emit_i32_array("sensitivity_range", ACAMERA_SENSOR_INFO_SENSITIVITY_RANGE);
                emit_i64_array("exposure_time_range", ACAMERA_SENSOR_INFO_EXPOSURE_TIME_RANGE);
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_MAX_FRAME_DURATION, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"max_frame_duration_ns\":" << e.data.i64[0];
                }
                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_INFO_TIMESTAMP_SOURCE, &e) == ACAMERA_OK && e.count > 0) {
                    oss << ",\"timestamp_source\":" << static_cast<int>(e.data.u8[0]);
                }

                // Helper lookup for min frame duration & stall duration
                ACameraMetadata_const_entry e_min_dur{}, e_stall_dur{};
                const bool have_min_dur =
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SCALER_AVAILABLE_MIN_FRAME_DURATIONS, &e_min_dur) == ACAMERA_OK && e_min_dur.count >= 4;
                const bool have_stall_dur =
                    ACameraMetadata_getConstEntry(meta, ACAMERA_SCALER_AVAILABLE_STALL_DURATIONS, &e_stall_dur) == ACAMERA_OK && e_stall_dur.count >= 4;
                auto lookup_dur = [](const ACameraMetadata_const_entry& ent, bool ok, int32_t fmt, int32_t w, int32_t h) -> int64_t {
                    if (!ok) return 0;
                    for (uint32_t k = 0; k + 3 < ent.count; k += 4) {
                        if (static_cast<int32_t>(ent.data.i64[k]) == fmt &&
                            static_cast<int32_t>(ent.data.i64[k + 1]) == w &&
                            static_cast<int32_t>(ent.data.i64[k + 2]) == h) {
                            return ent.data.i64[k + 3];
                        }
                    }
                    return 0;
                };

                if (ACameraMetadata_getConstEntry(meta, ACAMERA_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, &e) == ACAMERA_OK && e.count >= 4) {
                    oss << ",\"streams\":[";
                    bool first = true;
                    for (uint32_t j = 0; j + 3 < e.count; j += 4) {
                        const int32_t fmt = e.data.i32[j];
                        const int32_t w = e.data.i32[j + 1];
                        const int32_t h = e.data.i32[j + 2];
                        const int32_t is_input = e.data.i32[j + 3];
                        if (is_input != ACAMERA_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT) continue;
                        if (fmt == AIMAGE_FORMAT_RAW16 && !has_raw_keys) continue;
                        if (fmt != AIMAGE_FORMAT_RAW16 &&
                            fmt != AIMAGE_FORMAT_YUV_420_888 &&
                            fmt != AIMAGE_FORMAT_JPEG) {
                            continue;
                        }
                        if (!first) oss << ',';
                        first = false;
                        oss << "{\"format\":\"" << format_to_name(fmt)
                            << "\",\"width\":" << w
                            << ",\"height\":" << h
                            << ",\"min_frame_duration_ns\":" << lookup_dur(e_min_dur, have_min_dur, fmt, w, h)
                            << ",\"stall_duration_ns\":" << lookup_dur(e_stall_dur, have_stall_dur, fmt, w, h)
                            << '}';
                    }
                    oss << ']';
                }

                if (has_raw_keys) {
                    oss << ",\"raw\":{"
                        << "\"color_filter_arrangement\":" << static_cast<int>(e_cfa.data.u8[0])
                        << ",\"white_level\":" << e_wl.data.i32[0]
                        << ",\"black_level_pattern\":["
                        << e_bl.data.i32[0] << ',' << e_bl.data.i32[1] << ','
                        << e_bl.data.i32[2] << ',' << e_bl.data.i32[3] << ']'
                        << ",\"reference_illuminant1\":" << static_cast<int>(e_ri1.data.u8[0]);
                    if (ACameraMetadata_getConstEntry(meta, ACAMERA_SENSOR_REFERENCE_ILLUMINANT2, &e) == ACAMERA_OK && e.count > 0) {
                        oss << ",\"reference_illuminant2\":" << static_cast<int>(e.data.u8[0]);
                    }
                    emit_rational_array("color_transform1", ACAMERA_SENSOR_COLOR_TRANSFORM1);
                    emit_rational_array("color_transform2", ACAMERA_SENSOR_COLOR_TRANSFORM2);
                    emit_rational_array("calibration_transform1", ACAMERA_SENSOR_CALIBRATION_TRANSFORM1);
                    emit_rational_array("calibration_transform2", ACAMERA_SENSOR_CALIBRATION_TRANSFORM2);
                    emit_rational_array("forward_matrix1", ACAMERA_SENSOR_FORWARD_MATRIX1);
                    emit_rational_array("forward_matrix2", ACAMERA_SENSOR_FORWARD_MATRIX2);
                    oss << ",\"noise_profile\":[";
                    for (uint32_t j = 0; j < e_np.count; ++j) {
                        if (j > 0) oss << ',';
                        oss << e_np.data.d[j];
                    }
                    oss << "]}";
                }
                ACameraMetadata_free(meta);
            }
            oss << '}';
        }
        oss << ']';
        ACameraManager_deleteCameraIdList(list);
        return oss.str();
    }

    static void on_device_disconnected(void* ctx, ACameraDevice*) {
        auto* self = static_cast<CameraBridge*>(ctx);
        LOGW("camera device disconnected");
        std::lock_guard<std::mutex> lk(self->mu);
        self->device_disconnected = true;
        self->note_camera_lost_locked();
        self->cv.notify_all();
    }

    static void on_device_error(void* ctx, ACameraDevice*, int error) {
        auto* self = static_cast<CameraBridge*>(ctx);
        LOGE("camera device error: %d", error);
        std::lock_guard<std::mutex> lk(self->mu);
        self->device_error = error;
        self->note_camera_lost_locked();
        self->cv.notify_all();
    }

    static void on_session_closed(void* ctx, ACameraCaptureSession*) {
        auto* self = static_cast<CameraBridge*>(ctx);
        std::lock_guard<std::mutex> lk(self->mu);
        self->session_ready = false;
        self->cv.notify_all();
    }

    static void on_session_ready(void* ctx, ACameraCaptureSession*) {
        auto* self = static_cast<CameraBridge*>(ctx);
        std::lock_guard<std::mutex> lk(self->mu);
        self->session_ready = true;
        self->cv.notify_all();
    }

    static void on_session_active(void*, ACameraCaptureSession*) {}

    static void on_image_available(void* ctx, AImageReader* rdr) {
        auto* self = static_cast<CameraBridge*>(ctx);
        AImage* img = nullptr;
        // Preview wants the newest frame, not a backlog of stale ones.
        const media_status_t st = AImageReader_acquireLatestImage(rdr, &img);
        if (st != AMEDIA_OK || !img) {
            LOGW("AImageReader_acquireLatestImage failed: %d", static_cast<int>(st));
            return;
        }

        bool want_repeating = false;
        bool want_pending = false;
        {
            std::lock_guard<std::mutex> lk(self->mu);
            want_pending = self->capture_waiting;
            want_repeating = self->repeating_active && !want_pending;
        }
        if (!want_repeating && !want_pending) {
            AImage_delete(img);
            return;
        }

        int32_t w = 0, h = 0, fmt = 0, nplanes = 0;
        int64_t ts = 0;
        std::string copy_err;
        if (AImage_getWidth(img, &w) != AMEDIA_OK ||
            AImage_getHeight(img, &h) != AMEDIA_OK ||
            AImage_getFormat(img, &fmt) != AMEDIA_OK ||
            AImage_getNumberOfPlanes(img, &nplanes) != AMEDIA_OK) {
            copy_err = "failed to query image geometry";
            nplanes = 0;
        }
        if (AImage_getTimestamp(img, &ts) != AMEDIA_OK) ts = 0;

        struct PlaneSource {
            const uint8_t* data = nullptr;
            int32_t length = 0;
            int32_t row_stride = 0;
            int32_t pixel_stride = 0;
        };
        std::vector<PlaneSource> sources;
        if (copy_err.empty()) {
            if (nplanes <= 0) copy_err = "image has no planes";
            for (int32_t p = 0; p < nplanes && copy_err.empty(); ++p) {
                uint8_t* data = nullptr;
                int len = 0;
                int32_t row_stride = 0, pixel_stride = 0;
                if (AImage_getPlaneData(img, p, &data, &len) != AMEDIA_OK || !data || len <= 0) {
                    copy_err = "image plane " + std::to_string(p) + " unavailable";
                    break;
                }
                if (AImage_getPlaneRowStride(img, p, &row_stride) != AMEDIA_OK) row_stride = 0;
                if (AImage_getPlanePixelStride(img, p, &pixel_stride) != AMEDIA_OK) pixel_stride = 0;
                if (fmt != AIMAGE_FORMAT_JPEG && row_stride <= 0) {
                    copy_err = "image plane " + std::to_string(p) + " has invalid row stride";
                    break;
                }
                if (fmt == AIMAGE_FORMAT_YUV_420_888 && pixel_stride <= 0) {
                    copy_err = "image plane " + std::to_string(p) + " has invalid pixel stride";
                    break;
                }
                PlaneSource src;
                src.data = data;
                src.length = len;
                src.row_stride = row_stride;
                src.pixel_stride = pixel_stride;
                sources.push_back(src);
            }
            if (copy_err.empty()) {
                const size_t expected = (fmt == AIMAGE_FORMAT_YUV_420_888) ? 3u : 1u;
                if (sources.size() != expected) {
                    copy_err = "unexpected plane count for image format";
                }
            }
        }

        std::vector<CapturedPlane> planes;
        uint32_t total = 0;
        if (copy_err.empty()) {
            planes.reserve(sources.size());
            for (const auto& src : sources) {
                if (static_cast<uint64_t>(total) + static_cast<uint64_t>(src.length) > 0xFFFFFFFFull) {
                    copy_err = "frame exceeds 32-bit buffer size";
                    break;
                }
                CapturedPlane cp;
                cp.row_stride = src.row_stride;
                cp.pixel_stride = src.pixel_stride;
                cp.offset = total;
                cp.length = static_cast<uint32_t>(src.length);
                planes.push_back(cp);
                total += cp.length;
            }
        }

        int mfd = -1;
        if (copy_err.empty()) {
            mfd = create_memfd("vine_cam_frame", total);
            if (mfd < 0) {
                copy_err = std::string("memfd_create failed: ") + std::strerror(errno);
            } else {
                void* map = ::mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
                if (map == MAP_FAILED) {
                    copy_err = std::string("mmap failed: ") + std::strerror(errno);
                    ::close(mfd);
                    mfd = -1;
                } else {
                    auto* dst = static_cast<uint8_t*>(map);
                    for (size_t i = 0; i < sources.size(); ++i) {
                        std::memcpy(dst + planes[i].offset, sources[i].data,
                                    static_cast<size_t>(planes[i].length));
                    }
                    ::munmap(map, total);
                }
            }
        }

        AImage_delete(img);

        std::lock_guard<std::mutex> lk(self->mu);
        if (self->capture_waiting) {
            if (self->pending_frame.memfd >= 0) {
                ::close(self->pending_frame.memfd);
                self->pending_frame.memfd = -1;
            }
            if (!copy_err.empty()) {
                if (mfd >= 0) ::close(mfd);
                self->pending_frame.ready = false;
                self->pending_frame.failed = true;
                self->pending_frame.error = copy_err;
            } else {
                self->pending_frame.failed = false;
                self->pending_frame.error.clear();
                self->pending_frame.ready = true;
                self->pending_frame.memfd = mfd;
                mfd = -1;
                self->pending_frame.total_bytes = total;
                self->pending_frame.width = w;
                self->pending_frame.height = h;
                self->pending_frame.format = fmt;
                self->pending_frame.timestamp_ns = ts;
                self->pending_frame.frame_number = ++self->frame_counter;
                self->pending_frame.planes = std::move(planes);
            }
            self->cv.notify_all();
            if (mfd >= 0) ::close(mfd);
            return;
        }
        if (self->repeating_active && copy_err.empty()) {
            self->latest_frame.reset();
            self->latest_frame.ready = true;
            self->latest_frame.memfd = mfd;
            mfd = -1;
            self->latest_frame.total_bytes = total;
            self->latest_frame.width = w;
            self->latest_frame.height = h;
            self->latest_frame.format = fmt;
            self->latest_frame.timestamp_ns = ts;
            self->latest_frame.exposure_time_ns = self->last_exposure_ns;
            self->latest_frame.sensitivity = self->last_sensitivity;
            self->latest_frame.ae_state = self->last_ae_state;
            self->latest_frame.af_state = self->last_af_state;
            self->latest_frame.flash_state = self->last_flash_state;
            self->latest_frame.focus_distance = self->last_focus_distance;
            self->latest_frame.frame_number = ++self->frame_counter;
            self->latest_frame.planes = std::move(planes);
            if (self->frame_counter == 1 || self->frame_counter % 120 == 0) {
                LOGI("repeating frame %lld (%dx%d)", (long long)self->frame_counter, w, h);
            }
            self->cv.notify_all();
        } else if (!copy_err.empty()) {
            LOGW("dropping camera frame: %s", copy_err.c_str());
        }
        if (mfd >= 0) ::close(mfd);
    }

    static void on_capture_completed(void* ctx, ACameraCaptureSession*,
                                     ACaptureRequest*, const ACameraMetadata* result) {
        auto* self = static_cast<CameraBridge*>(ctx);
        int64_t exposure_ns = 0;
        int32_t iso = 0;
        int32_t ae_state = -1;
        int32_t af_state = -1;
        int32_t flash_state = -1;
        float focus_dist = -1.0f;
        if (result) {
            ACameraMetadata_const_entry e{};
            if (ACameraMetadata_getConstEntry(result, ACAMERA_SENSOR_EXPOSURE_TIME, &e) == ACAMERA_OK && e.count > 0) {
                exposure_ns = e.data.i64[0];
            }
            if (ACameraMetadata_getConstEntry(result, ACAMERA_SENSOR_SENSITIVITY, &e) == ACAMERA_OK && e.count > 0) {
                iso = e.data.i32[0];
            }
            if (ACameraMetadata_getConstEntry(result, ACAMERA_CONTROL_AE_STATE, &e) == ACAMERA_OK && e.count > 0) {
                ae_state = static_cast<int32_t>(e.data.u8[0]);
            }
            if (ACameraMetadata_getConstEntry(result, ACAMERA_CONTROL_AF_STATE, &e) == ACAMERA_OK && e.count > 0) {
                af_state = static_cast<int32_t>(e.data.u8[0]);
            }
            if (ACameraMetadata_getConstEntry(result, ACAMERA_FLASH_STATE, &e) == ACAMERA_OK && e.count > 0) {
                flash_state = static_cast<int32_t>(e.data.u8[0]);
            }
            if (ACameraMetadata_getConstEntry(result, ACAMERA_LENS_FOCUS_DISTANCE, &e) == ACAMERA_OK && e.count > 0) {
                focus_dist = e.data.f[0];
            }
        }
        std::lock_guard<std::mutex> lk(self->mu);
        self->last_exposure_ns = exposure_ns;
        self->last_sensitivity = iso;
        self->last_ae_state = ae_state;
        self->last_af_state = af_state;
        self->last_flash_state = flash_state;
        self->last_focus_distance = focus_dist;
        if (self->capture_waiting) {
            self->pending_frame.exposure_time_ns = exposure_ns;
            self->pending_frame.sensitivity = iso;
            self->pending_frame.ae_state = ae_state;
            self->pending_frame.af_state = af_state;
            self->pending_frame.flash_state = flash_state;
            self->pending_frame.focus_distance = focus_dist;
            self->metadata_ready = true;
            self->cv.notify_all();
        }
    }

    static void on_capture_failed(void* ctx, ACameraCaptureSession*,
                                  ACaptureRequest*, ACameraCaptureFailure* failure) {
        auto* self = static_cast<CameraBridge*>(ctx);
        std::lock_guard<std::mutex> lk(self->mu);
        if (self->capture_waiting) {
            self->pending_frame.failed = true;
            self->pending_frame.error = failure
                ? ("capture failed, reason=" + std::to_string(failure->reason))
                : "capture failed";
            self->cv.notify_all();
        }
    }

    int open_camera(const std::string& cam_id, std::string& out_err) {
        std::lock_guard<std::recursive_mutex> api(api_mu);
        if (cam_id.empty()) {
            out_err = "empty camera_id";
            return -EINVAL;
        }
        if (!manager) {
            out_err = "camera manager unavailable";
            return -EIO;
        }
        close_device();
        {
            std::lock_guard<std::mutex> lk(mu);
            camera_lost = false;
            camera_lost_errno = 0;
            camera_lost_msg.clear();
        }

        ACameraDevice_StateCallbacks cbs{};
        cbs.context = this;
        cbs.onDisconnected = on_device_disconnected;
        cbs.onError = on_device_error;

        device = nullptr;
        const camera_status_t st = ACameraManager_openCamera(manager, cam_id.c_str(), &cbs, &device);
        if (st != ACAMERA_OK || !device) {
            if (device) {
                ACameraDevice_close(device);
                device = nullptr;
            }
            // Never leave a half-opened device or callback state behind: the
            // next open must start from a clean slate.
            close_device();
            if (st == ACAMERA_OK) {
                out_err = "ACameraManager_openCamera returned no device";
                return -EIO;
            }
            return map_camera_status(st, "ACameraManager_openCamera", out_err);
        }
        open_camera_id = cam_id;

        // A device that errored/disconnected while opening must be released
        // before reporting success, otherwise the next open sees CAMERA_IN_USE.
        bool lost_now = false;
        {
            std::lock_guard<std::mutex> lk(mu);
            if (device_disconnected || device_error != 0) {
                note_camera_lost_locked();
                lost_now = true;
            }
        }
        if (lost_now) {
            int32_t code = 0;
            handle_lost_camera(out_err, code);
            return code != 0 ? code : -ENODEV;
        }
        LOGI("opened camera %s", cam_id.c_str());
        return 0;
    }

    int configure_stream(int32_t width, int32_t height, int32_t format, int32_t fps, std::string& out_err) {
        std::lock_guard<std::recursive_mutex> api(api_mu);
        int32_t lost_code = 0;
        if (handle_lost_camera(out_err, lost_code)) return lost_code;
        if (!device) {
            out_err = "no camera device open";
            return -ENODEV;
        }
        if (width <= 0 || height <= 0) {
            out_err = "invalid dimensions";
            return -EINVAL;
        }
        if (format != AIMAGE_FORMAT_RAW16 &&
            format != AIMAGE_FORMAT_YUV_420_888 &&
            format != AIMAGE_FORMAT_JPEG) {
            out_err = "unsupported format";
            return -EINVAL;
        }

        close_stream();

        const media_status_t rst = AImageReader_new(width, height, format, /*maxImages=*/4, &reader);
        if (rst != AMEDIA_OK || !reader) {
            out_err = "AImageReader_new failed: " + std::to_string(static_cast<int>(rst));
            return -EIO;
        }

        AImageReader_ImageListener listener{};
        listener.context = this;
        listener.onImageAvailable = on_image_available;
        AImageReader_setImageListener(reader, &listener);

        ANativeWindow* window = nullptr;
        const media_status_t wst = AImageReader_getWindow(reader, &window);
        if (wst != AMEDIA_OK || !window) {
            out_err = "AImageReader_getWindow failed: " + std::to_string(static_cast<int>(wst));
            close_stream();
            return -EIO;
        }

        if (ACaptureSessionOutputContainer_create(&output_container) != ACAMERA_OK ||
            ACaptureSessionOutput_create(window, &session_output) != ACAMERA_OK ||
            ACaptureSessionOutputContainer_add(output_container, session_output) != ACAMERA_OK) {
            out_err = "failed to build capture session output container";
            close_stream();
            return -EIO;
        }

        ACameraCaptureSession_stateCallbacks session_cbs{};
        session_cbs.context = this;
        session_cbs.onClosed = on_session_closed;
        session_cbs.onReady = on_session_ready;
        session_cbs.onActive = on_session_active;

        const camera_status_t sst = ACameraDevice_createCaptureSession(
            device, output_container, &session_cbs, &session);
        if (sst != ACAMERA_OK || !session) {
            close_stream();
            if (sst == ACAMERA_OK) {
                out_err = "ACameraDevice_createCaptureSession returned no session";
                return -EIO;
            }
            return map_camera_status(sst, "ACameraDevice_createCaptureSession", out_err);
        }

        // The session is usable as soon as create returns. onReady only fires when
        // a running session goes idle, so waiting for it here just times out.
        bool lost = false;
        {
            std::lock_guard<std::mutex> lk(mu);
            if (device_disconnected || device_error != 0) {
                note_camera_lost_locked();
                lost = true;
            }
        }
        if (lost) {
            int32_t code = 0;
            handle_lost_camera(out_err, code);
            return code != 0 ? code : -ENODEV;
        }

        {
            std::lock_guard<std::mutex> lk(mu);
            cfg_width = width;
            cfg_height = height;
            cfg_format = format;
            cfg_fps = fps;
        }
        LOGI("configured stream %dx%d %s @%dfps", width, height, format_to_name(format), fps);
        return 0;
    }

    int capture_one(const std::string& req_json, CapturedFrame& out_frame, std::string& out_err) {
        std::lock_guard<std::recursive_mutex> api(api_mu);
        int32_t lost_code = 0;
        if (handle_lost_camera(out_err, lost_code)) return lost_code;
        if (!device || !session || !reader) {
            out_err = "camera stream not configured";
            return -EINVAL;
        }
        {
            std::lock_guard<std::mutex> lk(mu);
            has_request_time = true;
            last_request_time = std::chrono::steady_clock::now();
        }

        ACameraDevice_request_template tmpl =
            (cfg_format == AIMAGE_FORMAT_JPEG || cfg_format == AIMAGE_FORMAT_RAW16)
                ? TEMPLATE_STILL_CAPTURE
                : TEMPLATE_PREVIEW;
        std::string tmpl_name;
        if (json_get_string(req_json, "template", tmpl_name)) {
            if (tmpl_name == "preview") tmpl = TEMPLATE_PREVIEW;
            else if (tmpl_name == "still") tmpl = TEMPLATE_STILL_CAPTURE;
        }

        ANativeWindow* window = nullptr;
        if (AImageReader_getWindow(reader, &window) != AMEDIA_OK || !window) {
            out_err = "AImageReader_getWindow failed";
            return -EIO;
        }

        ACaptureRequest* req = nullptr;
        const camera_status_t req_st = ACameraDevice_createCaptureRequest(device, tmpl, &req);
        if (req_st != ACAMERA_OK || !req) {
            if (req_st != ACAMERA_OK) return map_camera_status(req_st, "ACameraDevice_createCaptureRequest", out_err);
            out_err = "ACameraDevice_createCaptureRequest failed";
            return -EIO;
        }

        ACameraOutputTarget* target = nullptr;
        if (ACameraOutputTarget_create(window, &target) != ACAMERA_OK || !target) {
            ACaptureRequest_free(req);
            out_err = "ACameraOutputTarget_create failed";
            return -EIO;
        }
        ACaptureRequest_addTarget(req, target);

        if (cfg_fps > 0) {
            const int32_t fps_range[2] = {cfg_fps, cfg_fps};
            ACaptureRequest_setEntry_i32(req, ACAMERA_CONTROL_AE_TARGET_FPS_RANGE, 2, fps_range);
        }

        int64_t exposure_ns = 0;
        if (json_get_int64(req_json, "exposure_time_ns", exposure_ns) && exposure_ns > 0) {
            const uint8_t ae_off = ACAMERA_CONTROL_AE_MODE_OFF;
            ACaptureRequest_setEntry_u8(req, ACAMERA_CONTROL_AE_MODE, 1, &ae_off);
            ACaptureRequest_setEntry_i64(req, ACAMERA_SENSOR_EXPOSURE_TIME, 1, &exposure_ns);
        }

        int64_t sensitivity = 0;
        if (json_get_int64(req_json, "sensitivity", sensitivity) && sensitivity > 0) {
            const int32_t iso = static_cast<int32_t>(sensitivity);
            const uint8_t ae_off = ACAMERA_CONTROL_AE_MODE_OFF;
            ACaptureRequest_setEntry_u8(req, ACAMERA_CONTROL_AE_MODE, 1, &ae_off);
            ACaptureRequest_setEntry_i32(req, ACAMERA_SENSOR_SENSITIVITY, 1, &iso);
        }

        int64_t ae_mode = -1;
        if (json_get_int64(req_json, "ae_mode", ae_mode) && ae_mode >= 0) {
            const uint8_t m = static_cast<uint8_t>(ae_mode);
            ACaptureRequest_setEntry_u8(req, ACAMERA_CONTROL_AE_MODE, 1, &m);
        }

        int64_t af_mode = -1;
        if (json_get_int64(req_json, "af_mode", af_mode) && af_mode >= 0) {
            const uint8_t m = static_cast<uint8_t>(af_mode);
            ACaptureRequest_setEntry_u8(req, ACAMERA_CONTROL_AF_MODE, 1, &m);
        }

        double focus_distance = -1.0;
        if (json_get_double(req_json, "focus_distance", focus_distance) && focus_distance >= 0.0) {
            const uint8_t af_off = ACAMERA_CONTROL_AF_MODE_OFF;
            const float fd = static_cast<float>(focus_distance);
            ACaptureRequest_setEntry_u8(req, ACAMERA_CONTROL_AF_MODE, 1, &af_off);
            ACaptureRequest_setEntry_float(req, ACAMERA_LENS_FOCUS_DISTANCE, 1, &fd);
        }

        int64_t flash_mode = -1;
        if (json_get_int64(req_json, "flash_mode", flash_mode) && flash_mode >= 0) {
            const uint8_t m = static_cast<uint8_t>(flash_mode);
            ACaptureRequest_setEntry_u8(req, ACAMERA_FLASH_MODE, 1, &m);
        }

        int64_t jpeg_quality = 0;
        if (cfg_format == AIMAGE_FORMAT_JPEG &&
            json_get_int64(req_json, "jpeg_quality", jpeg_quality) &&
            jpeg_quality >= 1 && jpeg_quality <= 100) {
            const uint8_t q = static_cast<uint8_t>(jpeg_quality);
            ACaptureRequest_setEntry_u8(req, ACAMERA_JPEG_QUALITY, 1, &q);
        }

        int32_t crop_region[4] = {0, 0, 0, 0};
        if (json_get_i32_array4(req_json, "crop_region", crop_region) &&
            crop_region[2] > crop_region[0] && crop_region[3] > crop_region[1]) {
            ACaptureRequest_setEntry_i32(req, ACAMERA_SCALER_CROP_REGION, 4, crop_region);
        }

        bool want_repeating = (cfg_format == AIMAGE_FORMAT_YUV_420_888 && tmpl == TEMPLATE_PREVIEW);
        bool explicit_rep = false;
        if (json_get_bool(req_json, "repeating", explicit_rep)) {
            want_repeating = explicit_rep;
        }

        ACameraCaptureSession_captureCallbacks cap_cbs{};
        cap_cbs.context = this;
        cap_cbs.onCaptureCompleted = on_capture_completed;
        cap_cbs.onCaptureFailed = on_capture_failed;

        if (want_repeating) {
            bool need_restart = false;
            {
                std::lock_guard<std::mutex> lk(mu);
                need_restart = !repeating_active || last_repeating_key != req_json;
            }
            if (need_restart) {
                stop_repeating();
                int seq_id = 0;
                const camera_status_t rst = ACameraCaptureSession_setRepeatingRequest(
                    session, &cap_cbs, 1, &req, &seq_id);
                if (rst != ACAMERA_OK) {
                    ACaptureRequest_removeTarget(req, target);
                    ACameraOutputTarget_free(target);
                    ACaptureRequest_free(req);
                    if (rst == ACAMERA_ERROR_CAMERA_DISCONNECTED ||
                        rst == ACAMERA_ERROR_SESSION_CLOSED) {
                        int32_t code = 0;
                        {
                            std::lock_guard<std::mutex> lk(mu);
                            device_disconnected = true;
                            note_camera_lost_locked();
                        }
                        if (handle_lost_camera(out_err, code)) return code;
                        return -ENODEV;
                    }
                    return map_camera_status(rst, "ACameraCaptureSession_setRepeatingRequest", out_err);
                }
                std::lock_guard<std::mutex> lk(mu);
                repeating_req = req;
                repeating_target = target;
                repeating_active = true;
                last_repeating_key = req_json;
                LOGI("repeating request set (seq=%d)", seq_id);
            } else {
                ACaptureRequest_removeTarget(req, target);
                ACameraOutputTarget_free(target);
                ACaptureRequest_free(req);
            }

            bool ok = false;
            bool lost = false;
            {
                std::unique_lock<std::mutex> lk(mu);
                ok = cv.wait_for(lk, std::chrono::seconds(5), [this] {
                    return latest_frame.ready || device_disconnected || device_error != 0;
                });
                if (device_disconnected || device_error != 0) {
                    note_camera_lost_locked();
                    lost = true;
                    latest_frame.reset();
                } else if (!ok || !latest_frame.ready) {
                    out_err = "repeating preview timed out waiting for frame";
                    return -ETIMEDOUT;
                } else {
                    out_frame = std::move(latest_frame);
                    latest_frame.memfd = -1;
                    latest_frame.reset();
                }
            }
            if (lost) {
                int32_t code = 0;
                if (handle_lost_camera(out_err, code)) return code;
                return -ENODEV;
            }
            return 0;
        }

        // One-shot capture (still/JPEG/RAW or explicit non-repeating): a
        // preview repeating request must not feed frames into this capture.
        stop_repeating();
        {
            std::lock_guard<std::mutex> lk(mu);
            pending_frame.reset();
            metadata_ready = false;
            capture_waiting = true;
        }

        int seq_id = 0;
        const camera_status_t cst = ACameraCaptureSession_capture(session, &cap_cbs, 1, &req, &seq_id);
        ACaptureRequest_removeTarget(req, target);
        ACameraOutputTarget_free(target);
        ACaptureRequest_free(req);

        if (cst != ACAMERA_OK) {
            {
                std::lock_guard<std::mutex> lk(mu);
                capture_waiting = false;
                pending_frame.reset();
                if (cst == ACAMERA_ERROR_CAMERA_DISCONNECTED ||
                    cst == ACAMERA_ERROR_SESSION_CLOSED) {
                    device_disconnected = true;
                }
                note_camera_lost_locked();
            }
            int32_t code = 0;
            if (handle_lost_camera(out_err, code)) return code;
            return map_camera_status(cst, "ACameraCaptureSession_capture", out_err);
        }

        bool ok = false;
        bool lost = false;
        bool failed = false;
        std::string fail_msg;
        {
            std::unique_lock<std::mutex> lk(mu);
            ok = cv.wait_for(lk, std::chrono::seconds(5), [this] {
                return (pending_frame.ready && metadata_ready) ||
                       pending_frame.failed ||
                       device_disconnected ||
                       device_error != 0;
            });
            capture_waiting = false;
            if (device_disconnected || device_error != 0) {
                note_camera_lost_locked();
                lost = true;
                pending_frame.reset();
            } else if (!ok) {
                out_err = "capture timed out";
                metadata_ready = false;
                pending_frame.reset();
                return -ETIMEDOUT;
            } else if (pending_frame.failed) {
                failed = true;
                fail_msg = pending_frame.error;
                pending_frame.reset();
            } else {
                out_frame = std::move(pending_frame);
                pending_frame.memfd = -1;
                pending_frame.reset();
            }
        }
        if (lost) {
            int32_t code = 0;
            if (handle_lost_camera(out_err, code)) return code;
            return -ENODEV;
        }
        if (failed) {
            out_err = fail_msg;
            return -EIO;
        }
        return 0;
    }
};

std::string frame_metadata_json(const CapturedFrame& f) {
    std::ostringstream oss;
    oss << "{\"format\":\"" << format_to_name(f.format)
        << "\",\"width\":" << f.width
        << ",\"height\":" << f.height
        << ",\"timestamp_ns\":" << f.timestamp_ns
        << ",\"exposure_time_ns\":" << f.exposure_time_ns
        << ",\"sensitivity\":" << f.sensitivity
        << ",\"ae_state\":" << f.ae_state
        << ",\"af_state\":" << f.af_state
        << ",\"flash_state\":" << f.flash_state
        << ",\"focus_distance\":" << f.focus_distance
        << ",\"frame_number\":" << f.frame_number
        << ",\"total_bytes\":" << f.total_bytes
        << ",\"planes\":[";
    for (size_t i = 0; i < f.planes.size(); ++i) {
        if (i > 0) oss << ',';
        const auto& p = f.planes[i];
        oss << "{\"offset\":" << p.offset
            << ",\"length\":" << p.length
            << ",\"row_stride\":" << p.row_stride
            << ",\"pixel_stride\":" << p.pixel_stride << '}';
    }
    oss << "]}";
    return oss.str();
}

void handle_client(int client_fd, CameraBridge& bridge) {
    std::vector<char> payload(VINE_BRIDGE_MAX_PAYLOAD);

    while (!g_stop) {
        vine_bridge_hdr_t hdr{};
        int fds[VINE_BRIDGE_MAX_FDS]{};
        for (int& fd : fds) fd = -1;

        const int rc = vine_bridge_recv(client_fd, &hdr, payload.data(),
                                        static_cast<unsigned int>(payload.size()),
                                        fds, VINE_BRIDGE_MAX_FDS);
        if (rc == 0) {
            LOGI("client disconnected");
            break;
        }
        if (rc < 0) {
            LOGW("vine_bridge_recv failed: %s", std::strerror(errno));
            vine_bridge_close_fds(fds, VINE_BRIDGE_MAX_FDS);
            break;
        }
        vine_bridge_close_fds(fds, VINE_BRIDGE_MAX_FDS);

        const std::string body(payload.data(), hdr.payload_len);

        if (hdr.subsys == VINE_SUBSYS_CTRL) {
            switch (hdr.opcode) {
                case VINE_CTRL_HELLO: {
                    const uint32_t mask = (1u << VINE_SUBSYS_CTRL) | (1u << VINE_SUBSYS_CAMERA);
                    send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq, &mask, sizeof(mask));
                    break;
                }
                case VINE_CTRL_PING:
                    send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq);
                    break;
                default:
                    send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, -ENOSYS, "unsupported ctrl opcode");
                    break;
            }
            continue;
        }

        if (hdr.subsys != VINE_SUBSYS_CAMERA) {
            send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, -ENOSYS, "unsupported subsystem");
            continue;
        }

        if (hdr.opcode == VINE_CAM_CAPTURE) {
            static auto last_cap_log = std::chrono::steady_clock::time_point{};
            static uint64_t suppressed_cap = 0;
            const auto now = std::chrono::steady_clock::now();
            if (last_cap_log.time_since_epoch().count() == 0 ||
                now - last_cap_log >= std::chrono::seconds(1)) {
                if (suppressed_cap > 0) {
                    LOGI("camera request opcode=%u len=%u (suppressed=%llu)",
                         hdr.opcode, hdr.payload_len,
                         static_cast<unsigned long long>(suppressed_cap));
                } else {
                    LOGI("camera request opcode=%u len=%u", hdr.opcode, hdr.payload_len);
                }
                last_cap_log = now;
                suppressed_cap = 0;
            } else {
                ++suppressed_cap;
            }
        } else {
            LOGI("camera request opcode=%u len=%u", hdr.opcode, hdr.payload_len);
        }
        switch (hdr.opcode) {
            case VINE_CAM_LIST: {
                int32_t err = 0;
                const std::string json = bridge.list_cameras_json(err);
                if (err != 0) {
                    send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, err, "failed to enumerate cameras");
                } else {
                    send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq,
                            json.data(), static_cast<uint32_t>(json.size()));
                }
                break;
            }
            case VINE_CAM_OPEN: {
                std::string cam_id = body;
                while (!cam_id.empty() && cam_id.back() == '\0') cam_id.pop_back();
                std::string err_msg;
                const int err = bridge.open_camera(cam_id, err_msg);
                if (err != 0) {
                    send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, err, err_msg);
                } else {
                    send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq);
                }
                break;
            }
            case VINE_CAM_CONFIGURE: {
                int64_t width = 0, height = 0, fps = 0;
                std::string fmt_name;
                int32_t fmt = 0;
                if (!json_get_int64(body, "width", width) ||
                    !json_get_int64(body, "height", height) ||
                    !json_get_string(body, "format", fmt_name) ||
                    !parse_format_name(fmt_name, fmt)) {
                    send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, -EINVAL,
                               "expected JSON {width,height,format,fps}");
                    break;
                }
                json_get_int64(body, "fps", fps);
                std::string err_msg;
                const int err = bridge.configure_stream(
                    static_cast<int32_t>(width), static_cast<int32_t>(height),
                    fmt, static_cast<int32_t>(fps), err_msg);
                if (err != 0) {
                    send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, err, err_msg);
                } else {
                    std::ostringstream resp;
                    resp << "{\"width\":" << width
                         << ",\"height\":" << height
                         << ",\"format\":\"" << format_to_name(fmt)
                         << "\",\"fps\":" << fps << '}';
                    const std::string s = resp.str();
                    send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq,
                            s.data(), static_cast<uint32_t>(s.size()));
                }
                break;
            }
            case VINE_CAM_CAPTURE: {
                CapturedFrame frame;
                std::string err_msg;
                const int err = bridge.capture_one(body, frame, err_msg);
                if (err != 0) {
                    LOGW("capture failed: %s (%d)", err_msg.c_str(), err);
                    send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, err, err_msg);
                } else {
                    const std::string meta = frame_metadata_json(frame);
                    const int pass_fds[1] = {frame.memfd};
                    const uint16_t nfds = (frame.memfd >= 0) ? 1 : 0;
                    send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq,
                            meta.data(), static_cast<uint32_t>(meta.size()),
                            nfds ? pass_fds : nullptr, nfds);
                    frame.reset();
                }
                break;
            }
            case VINE_CAM_CLOSE: {
                bridge.close_device();
                send_ok(client_fd, hdr.subsys, hdr.opcode, hdr.seq);
                break;
            }
            default:
                send_error(client_fd, hdr.subsys, hdr.opcode, hdr.seq, -ENOSYS, "unsupported camera opcode");
                break;
        }
    }

    bridge.close_device();
}

void print_usage(const char* prog) {
    std::fprintf(stderr, "Usage: %s --socket <path>\n", prog ? prog : "vine_camera");
}

}  // namespace

// cameraserver calls back into this process (session state, image buffers).
// Apps get binder threads from the runtime; a plain executable has to start
// them, or no callback ever arrives and no frame is delivered.
static void start_binder_threads() {
    void* lib = dlopen("libbinder_ndk.so", RTLD_NOW);
    auto set_max = lib ? reinterpret_cast<bool (*)(uint32_t)>(
                             dlsym(lib, "ABinderProcess_setThreadPoolMaxThreadCount")) : nullptr;
    auto start = lib ? reinterpret_cast<void (*)()>(
                           dlsym(lib, "ABinderProcess_startThreadPool")) : nullptr;
    if (!start) {
        LOGE("no binder thread pool: camera frames will not arrive");
        return;
    }
    if (set_max) set_max(4);
    start();
}

int main(int argc, char** argv) {
    start_binder_threads();
    const char* sock_path = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            sock_path = argv[++i];
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            std::fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            print_usage(argv[0]);
            return 2;
        }
    }
    if (!sock_path || !*sock_path) {
        print_usage(argv[0]);
        return 2;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::signal(SIGPIPE, SIG_IGN);

    CameraBridge bridge;
    if (!bridge.init()) {
        return 1;
    }

    const int listen_fd = vine_bridge_listen(sock_path, 0600);
    if (listen_fd < 0) {
        LOGE("vine_bridge_listen(%s) failed: %s", sock_path, std::strerror(errno));
        return 1;
    }
    LOGI("vine_camera listening on %s", sock_path);

    while (!g_stop) {
        const int client_fd = vine_bridge_accept(listen_fd);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            LOGE("vine_bridge_accept failed: %s", std::strerror(errno));
            break;
        }
        handle_client(client_fd, bridge);
        ::close(client_fd);
    }

    ::close(listen_fd);
    ::unlink(sock_path);
    LOGI("vine_camera exiting");
    return 0;
}
