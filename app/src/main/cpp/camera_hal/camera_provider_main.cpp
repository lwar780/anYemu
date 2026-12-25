/*
 * camera_provider_main.cpp — Guest AIDL daemon for
 *   android.hardware.camera.provider.ICameraProvider/internal/0
 *
 * Bridges Android Camera3 HAL requests inside the rootless guest container to
 * the host-side libvine_camera.so daemon over vine_bridge
 * (/run/user/1000/vine_camera.sock), and writes torch requests atomically to
 * /run/user/1000/torch.req.
 *
 * NOTE on AIDL generation:
 *   The Android build-tools `aidl` compiler and AOSP camera AIDL sources are
 *   not present in this build environment, so this file implements the exact
 *   AOSP camera AIDL V1/V2 NDK binder descriptors, transaction codes, and
 *   parcel layouts directly against the in-tree binder_ndk headers
 *   (app/src/main/cpp/power_hal/android/).
 *   Reference AOSP tags/URLs (for future aidl --lang=ndk regeneration):
 *     https://android.googlesource.com/platform/hardware/interfaces/+/refs/tags/android-16.0.0_r1/camera/provider/aidl/
 *     https://android.googlesource.com/platform/hardware/interfaces/+/refs/tags/android-16.0.0_r1/camera/device/aidl/
 *     https://android.googlesource.com/platform/hardware/interfaces/+/refs/tags/android-16.0.0_r1/camera/common/aidl/
 */
#include "buffer_copy.h"
#include "buffer_cache.h"
#include "camera_metadata_builder.h"
#include "torch_control.h"
#include "vine_camera_client.h"

#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_parcel.h>
#include <android/binder_process.h>
#include <android/log.h>

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <memory>
#include <map>
#include <cerrno>
#include <cstdio>
#include <chrono>
#include <cstdint>
#include <limits>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "vine_cam_hal", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "vine_cam_hal", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "vine_cam_hal", __VA_ARGS__)

namespace {

// ---------------------------------------------------------------------------
// AIDL interface descriptors & transaction codes (AOSP camera AIDL V1/V2)
// ---------------------------------------------------------------------------
constexpr const char* kProviderDescriptor =
    "android.hardware.camera.provider.ICameraProvider";
constexpr const char* kProviderInstance =
    "android.hardware.camera.provider.ICameraProvider/internal/0";
constexpr const char* kDeviceDescriptor =
    "android.hardware.camera.device.ICameraDevice";
constexpr const char* kSessionDescriptor =
    "android.hardware.camera.device.ICameraDeviceSession";
constexpr const char* kDeviceCallbackDescriptor =
    "android.hardware.camera.device.ICameraDeviceCallback";
constexpr const char* kProviderCallbackDescriptor =
    "android.hardware.camera.provider.ICameraProviderCallback";

constexpr int32_t kInterfaceVersion = 1;
constexpr const char* kInterfaceHash = "notfrozen";
constexpr const char* kDeviceNamePrefix = "device@1.1/internal/";

// ICameraProvider transactions
constexpr transaction_code_t TX_PROVIDER_SET_CALLBACK = FIRST_CALL_TRANSACTION + 0;
constexpr transaction_code_t TX_PROVIDER_GET_VENDOR_TAGS = FIRST_CALL_TRANSACTION + 1;
constexpr transaction_code_t TX_PROVIDER_GET_CAMERA_ID_LIST = FIRST_CALL_TRANSACTION + 2;
constexpr transaction_code_t TX_PROVIDER_GET_CAMERA_DEVICE_INTERFACE = FIRST_CALL_TRANSACTION + 3;
constexpr transaction_code_t TX_PROVIDER_NOTIFY_DEVICE_STATE_CHANGE = FIRST_CALL_TRANSACTION + 4;
constexpr transaction_code_t TX_PROVIDER_GET_CONCURRENT_STREAMING_IDS = FIRST_CALL_TRANSACTION + 5;
constexpr transaction_code_t TX_PROVIDER_IS_CONCURRENT_STREAM_SUPPORTED = FIRST_CALL_TRANSACTION + 6;

// ICameraProviderCallback transactions
constexpr transaction_code_t TX_PROV_CB_CAMERA_DEVICE_STATUS_CHANGE = FIRST_CALL_TRANSACTION + 0;
constexpr transaction_code_t TX_PROV_CB_TORCH_MODE_STATUS_CHANGE = FIRST_CALL_TRANSACTION + 1;
constexpr transaction_code_t TX_PROV_CB_PHYSICAL_CAMERA_DEVICE_STATUS_CHANGE = FIRST_CALL_TRANSACTION + 2;

// ICameraDevice transactions
constexpr transaction_code_t TX_DEVICE_GET_CAMERA_CHARACTERISTICS = FIRST_CALL_TRANSACTION + 0;
constexpr transaction_code_t TX_DEVICE_GET_PHYSICAL_CAMERA_CHARACTERISTICS = FIRST_CALL_TRANSACTION + 1;
constexpr transaction_code_t TX_DEVICE_GET_RESOURCE_COST = FIRST_CALL_TRANSACTION + 2;
constexpr transaction_code_t TX_DEVICE_IS_STREAM_COMBINATION_SUPPORTED = FIRST_CALL_TRANSACTION + 3;
constexpr transaction_code_t TX_DEVICE_OPEN = FIRST_CALL_TRANSACTION + 4;
constexpr transaction_code_t TX_DEVICE_OPEN_INJECTION_SESSION = FIRST_CALL_TRANSACTION + 5;
constexpr transaction_code_t TX_DEVICE_SET_TORCH_MODE = FIRST_CALL_TRANSACTION + 6;
constexpr transaction_code_t TX_DEVICE_TURN_ON_TORCH_WITH_STRENGTH_LEVEL = FIRST_CALL_TRANSACTION + 7;
constexpr transaction_code_t TX_DEVICE_GET_TORCH_STRENGTH_LEVEL = FIRST_CALL_TRANSACTION + 8;

// ICameraDeviceSession transactions
constexpr transaction_code_t TX_SESSION_CLOSE = FIRST_CALL_TRANSACTION + 0;
constexpr transaction_code_t TX_SESSION_CONFIGURE_STREAMS = FIRST_CALL_TRANSACTION + 1;
constexpr transaction_code_t TX_SESSION_CONSTRUCT_DEFAULT_REQUEST_SETTINGS = FIRST_CALL_TRANSACTION + 2;
constexpr transaction_code_t TX_SESSION_FLUSH = FIRST_CALL_TRANSACTION + 3;
constexpr transaction_code_t TX_SESSION_GET_CAPTURE_REQUEST_METADATA_QUEUE = FIRST_CALL_TRANSACTION + 4;
constexpr transaction_code_t TX_SESSION_GET_CAPTURE_RESULT_METADATA_QUEUE = FIRST_CALL_TRANSACTION + 5;
constexpr transaction_code_t TX_SESSION_IS_RECONFIGURATION_REQUIRED = FIRST_CALL_TRANSACTION + 6;
constexpr transaction_code_t TX_SESSION_PROCESS_CAPTURE_REQUEST = FIRST_CALL_TRANSACTION + 7;
constexpr transaction_code_t TX_SESSION_SIGNAL_STREAM_FLUSH = FIRST_CALL_TRANSACTION + 8;
constexpr transaction_code_t TX_SESSION_SWITCH_TO_OFFLINE = FIRST_CALL_TRANSACTION + 9;
constexpr transaction_code_t TX_SESSION_REPEATING_REQUEST_END = FIRST_CALL_TRANSACTION + 10;

// ICameraDeviceCallback transactions
constexpr transaction_code_t TX_DEV_CB_NOTIFY = FIRST_CALL_TRANSACTION + 0;
constexpr transaction_code_t TX_DEV_CB_PROCESS_CAPTURE_RESULT = FIRST_CALL_TRANSACTION + 1;

constexpr transaction_code_t TX_GET_INTERFACE_VERSION = FIRST_CALL_TRANSACTION + 16777214;
constexpr transaction_code_t TX_GET_INTERFACE_HASH = FIRST_CALL_TRANSACTION + 16777213;

// AIDL android.hardware.camera.common.Status
constexpr int32_t kStatusIllegalArgument = 1;
constexpr int32_t kStatusCameraInUse = 2;
constexpr int32_t kStatusMaxCamerasInUse = 3;
constexpr int32_t kStatusOperationNotSupported = 4;
constexpr int32_t kStatusCameraDisconnected = 5;
constexpr int32_t kStatusInternalError = 6;

int32_t map_host_error_to_status(const std::string& err) {
    if (err.rfind("CAMERA_IN_USE:", 0) == 0) return kStatusCameraInUse;
    if (err.rfind("CAMERA_DISABLED:", 0) == 0) return kStatusCameraDisconnected;
    if (err.rfind("PERMISSION_DENIED:", 0) == 0) return kStatusCameraDisconnected;
    if (err.rfind("CAMERA_DISCONNECTED:", 0) == 0) return kStatusCameraDisconnected;
    return kStatusInternalError;
}

bool is_device_lost_error(const std::string& err) {
    return err.find("CAMERA_DISCONNECTED:") != std::string::npos ||
           err.find("CAMERA_DEVICE_ERROR:") != std::string::npos ||
           err.find("CAMERA_DISABLED:") != std::string::npos ||
           err.find("CAMERA_IN_USE:") != std::string::npos ||
           err.find("PERMISSION_DENIED:") != std::string::npos ||
           err.find("camera stream not configured") != std::string::npos ||
           err.find("no camera device open") != std::string::npos ||
           err.find("session not connected") != std::string::npos ||
           err.find("vine_bridge server closed connection") != std::string::npos ||
           err.find("vine_bridge_recv timed out") != std::string::npos ||
           err.find("vine_bridge_send timed out") != std::string::npos;
}

// TorchModeStatus
constexpr int32_t kTorchStatusNotAvailable = 0;
constexpr int32_t kTorchStatusAvailableOff = 1;
constexpr int32_t kTorchStatusAvailableOn = 2;

// NotifyMsg / ErrorCode
constexpr int32_t kNotifyTagError = 0;
constexpr int32_t kNotifyTagShutter = 1;
constexpr int32_t kErrorDevice = 1;
constexpr int32_t kErrorRequest = 2;
constexpr int32_t kErrorResult = 3;
constexpr int32_t kErrorBuffer = 4;

// BufferStatus
constexpr int32_t kBufferStatusOk = 0;
constexpr int32_t kBufferStatusError = 1;

// HAL pixel formats
constexpr int32_t kHalFmtRaw16 = 0x20;
constexpr int32_t kHalFmtBlob = 0x21;
constexpr int32_t kHalFmtImplDefined = 0x22;
constexpr int32_t kHalFmtYuv420_888 = 0x23;

// Graphic buffer usage bits
constexpr int64_t kUsageSwReadOften = 0x0003;
constexpr int64_t kUsageSwWriteOften = 0x0030;
constexpr int64_t kUsageCameraOutput = 0x00020000;

// ---------------------------------------------------------------------------
// Parcel helpers
// ---------------------------------------------------------------------------
binder_status_t write_string(AParcel* out, const std::string& s) {
    return AParcel_writeString(out, s.c_str(), static_cast<int32_t>(s.size()));
}

bool read_string(const AParcel* in, std::string& out) {
    struct AllocCtx { std::string value; } ctx;
    auto alloc = [](void* data, int32_t len, char** buffer) -> bool {
        if (len < 0) return false;
        auto* c = static_cast<AllocCtx*>(data);
        if (len == 0) {
            c->value.clear();
            *buffer = nullptr;
            return true;
        }
        c->value.resize(static_cast<size_t>(len) - 1);
        *buffer = c->value.data();
        return true;
    };
    if (AParcel_readString(in, &ctx, alloc) != STATUS_OK) return false;
    out = std::move(ctx.value);
    return true;
}

bool read_byte_array(const AParcel* in, std::vector<uint8_t>& out) {
    out.clear();
    struct AllocCtx { std::vector<uint8_t>* v; } ctx{&out};
    auto alloc = [](void* data, int32_t len, int8_t** buffer) -> bool {
        auto* c = static_cast<AllocCtx*>(data);
        if (len <= 0) {
            c->v->clear();
            *buffer = nullptr;
            return true;
        }
        c->v->resize(static_cast<size_t>(len));
        *buffer = reinterpret_cast<int8_t*>(c->v->data());
        return true;
    };
    return AParcel_readByteArray(in, &ctx, alloc) == STATUS_OK;
}

binder_status_t write_service_error(AParcel* out, int32_t code, const char* msg) {
    // Wire format expected by binder Status::readFromParcel for EX_SERVICE_SPECIFIC:
    //   int32 exceptionCode (EX_SERVICE_SPECIFIC)
    //   String message
    //   int32 remoteStackTraceHeaderSize (0 = none)
    //   int32 serviceSpecificErrorCode
    AParcel_writeInt32(out, EX_SERVICE_SPECIFIC);
    AParcel_writeString(out, msg ? msg : "", msg ? static_cast<int32_t>(std::strlen(msg)) : 0);
    AParcel_writeInt32(out, 0);
    return AParcel_writeInt32(out, code);
}

binder_status_t write_byte_array(AParcel* out, const std::vector<uint8_t>& data) {
    return AParcel_writeByteArray(
        out,
        data.empty() ? nullptr : reinterpret_cast<const int8_t*>(data.data()),
        static_cast<int32_t>(data.size()));
}

binder_status_t write_camera_metadata_parcel(AParcel* out, const std::vector<uint8_t>& blob) {
    // CameraMetadata parcelable: non-null (1), parcelable size, byte[] metadata
    AParcel_writeInt32(out, 1);
    const int32_t start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);
    write_byte_array(out, blob);
    const int32_t end = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, start);
    AParcel_writeInt32(out, end - start);
    AParcel_setDataPosition(out, end);
    return STATUS_OK;
}

bool read_camera_metadata_parcel(const AParcel* in, std::vector<uint8_t>& out_blob) {
    out_blob.clear();
    int32_t non_null = 0;
    if (AParcel_readInt32(in, &non_null) != STATUS_OK) return false;
    if (non_null == 0) return true;
    int32_t psize = 0;
    if (AParcel_readInt32(in, &psize) != STATUS_OK || psize < 4) return false;
    const int32_t end_pos = AParcel_getDataPosition(in) - 4 + psize;
    if (!read_byte_array(in, out_blob)) return false;
    AParcel_setDataPosition(in, end_pos);
    return true;
}

int create_fmq_backing_fd(size_t bytes) {
    const char* tmpls[] = {
        "/data/local/tmp/vine_cam_fmq_XXXXXX",
        "/tmp/vine_cam_fmq_XXXXXX",
    };
    int fd = -1;
    for (const char* t : tmpls) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s", t);
        fd = ::mkstemp(buf);
        if (fd >= 0) {
            ::unlink(buf);
            break;
        }
    }
    if (fd < 0) return -1;
    if (::ftruncate(fd, static_cast<off_t>(bytes)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

// Writes a valid android.hardware.common.fmq.MQDescriptor<byte, SynchronizedReadWrite>
// backed by a real fd (even when fmqSettingsSize/fmqResultSize == 0 for inline metadata).
void write_empty_native_handle(AParcel* out) {
    AParcel_writeInt32(out, 1);  // non-null NativeHandle
    const int32_t h_start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);
    AParcel_writeInt32(out, 0);  // fds.size()
    AParcel_writeInt32(out, 0);  // ints.size()
    const int32_t h_end = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, h_start);
    AParcel_writeInt32(out, h_end - h_start);
    AParcel_setDataPosition(out, h_end);
}

void write_empty_stream_buffer(AParcel* out) {
    AParcel_writeInt32(out, 1);  // non-null StreamBuffer
    const int32_t b_start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);
    AParcel_writeInt32(out, -1);  // streamId = NO_STREAM
    AParcel_writeInt64(out, 0);   // bufferId
    write_empty_native_handle(out);
    AParcel_writeInt32(out, kBufferStatusOk);
    write_empty_native_handle(out);  // acquireFence
    write_empty_native_handle(out);  // releaseFence
    const int32_t b_end = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, b_start);
    AParcel_writeInt32(out, b_end - b_start);
    AParcel_setDataPosition(out, b_end);
}

binder_status_t write_mq_descriptor(AParcel* out, int fd, int32_t quantum, int32_t flags) {
    AParcel_writeInt32(out, 1);  // non-null MQDescriptor
    const int32_t start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);  // parcelable size

    // GrantorDescriptor[] grantors (2 entries: readPtr, writePtr) — minimal valid descriptor
    const int32_t num_grantors = (fd >= 0) ? 1 : 0;
    AParcel_writeInt32(out, num_grantors);
    if (fd >= 0) {
        // GrantorDescriptor parcelable
        AParcel_writeInt32(out, 1);
        const int32_t g_start = AParcel_getDataPosition(out);
        AParcel_writeInt32(out, 0);
        AParcel_writeInt32(out, 0);       // fdIndex
        AParcel_writeInt32(out, 0);       // offset
        AParcel_writeInt64(out, 4096);    // extent
        const int32_t g_end = AParcel_getDataPosition(out);
        AParcel_setDataPosition(out, g_start);
        AParcel_writeInt32(out, g_end - g_start);
        AParcel_setDataPosition(out, g_end);
    }

    // NativeHandle handle (non-null)
    AParcel_writeInt32(out, 1);
    const int32_t h_start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);
    if (fd >= 0) {
        AParcel_writeInt32(out, 1);  // fds.size()
        AParcel_writeParcelFileDescriptor(out, fd);
    } else {
        AParcel_writeInt32(out, 0);
    }
    AParcel_writeInt32(out, 0);  // ints.size()
    const int32_t h_end = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, h_start);
    AParcel_writeInt32(out, h_end - h_start);
    AParcel_setDataPosition(out, h_end);

    AParcel_writeInt32(out, quantum);
    AParcel_writeInt32(out, flags);  // MQDescriptor.aidl: int flags

    const int32_t end = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, start);
    AParcel_writeInt32(out, end - start);
    AParcel_setDataPosition(out, end);
    return STATUS_OK;
}

const char* hal_fmt_to_bridge_name(int32_t fmt) {
    switch (fmt) {
        case kHalFmtRaw16:       return "RAW_SENSOR";
        case kHalFmtBlob:        return "JPEG";
        case kHalFmtImplDefined: return "YUV_420_888";
        case kHalFmtYuv420_888:  return "YUV_420_888";
        default:                 return "YUV_420_888";
    }
}

// ---------------------------------------------------------------------------
// Global state
// ---------------------------------------------------------------------------
std::mutex g_mu;
std::shared_ptr<vine::camera::VineCameraClient> g_client;
std::vector<vine::camera::CameraInfo> g_cameras;
AIBinder* g_provider_callback = nullptr;
AIBinder_DeathRecipient* g_provider_death_recipient = nullptr;
std::map<std::string, int32_t> g_torch_levels;

std::shared_ptr<vine::camera::VineCameraClient> get_or_create_client() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_client) {
        g_client = std::make_shared<vine::camera::VineCameraClient>(
            vine::camera::VineCameraClient::kDefaultSocketPath);
    }
    return g_client;
}

void notify_torch_status(const std::string& camera_id, int32_t status);

void release_all_torches() {
    std::vector<std::string> active_cams;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        for (auto& kv : g_torch_levels) {
            if (kv.second > 0) {
                active_cams.push_back(kv.first);
                kv.second = 0;
            }
        }
    }
    if (active_cams.empty()) return;
    std::string err;
    if (!vine::camera::torch_set_mode(vine::camera::kDefaultTorchReqPath, false, &err)) {
        LOGW("release_all_torches failed: %s", err.c_str());
    }
    for (const auto& cam_id : active_cams) {
        LOGI("released torch for %s", cam_id.c_str());
        notify_torch_status(cam_id, kTorchStatusAvailableOff);
    }
}

void on_provider_callback_died(void*) {
    LOGW("camera provider client died; releasing torches");
    release_all_torches();
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_provider_callback) {
        AIBinder_decStrong(g_provider_callback);
        g_provider_callback = nullptr;
    }
}

void on_signal(int sig) {
    release_all_torches();
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

AIBinder_Class* g_device_class = nullptr;
AIBinder_Class* g_session_class = nullptr;

// libbinder_ndk refuses to transact on a remote binder until a class is
// associated with it, so callbacks need one even though we never serve it.
AIBinder_Class* callback_class(const char* descriptor) {
    return AIBinder_Class_define(
        descriptor, [](void* args) -> void* { return args; }, [](void*) {},
        [](AIBinder*, transaction_code_t, const AParcel*, AParcel*) -> binder_status_t {
            return STATUS_UNKNOWN_TRANSACTION;
        });
}

bool associate_device_callback(AIBinder* cb) {
    static AIBinder_Class* const cls = callback_class(kDeviceCallbackDescriptor);
    return cb && cls && AIBinder_associateClass(cb, cls);
}

bool associate_provider_callback(AIBinder* cb) {
    static AIBinder_Class* const cls = callback_class(kProviderCallbackDescriptor);
    return cb && cls && AIBinder_associateClass(cb, cls);
}

bool ensure_camera_list(std::string* err = nullptr) {
    auto client = get_or_create_client();
    if (!client->is_connected()) {
        std::string connect_err;
        if (!client->connect(&connect_err)) {
            if (err) *err = connect_err;
            return false;
        }
        uint32_t mask = 0;
        client->hello(&mask, nullptr);
    }
    std::vector<vine::camera::CameraInfo> list;
    std::string list_err;
    if (!client->list_cameras(list, nullptr, &list_err)) {
        if (err) *err = list_err;
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_cameras = std::move(list);
        LOGI("camera list: %zu cameras", g_cameras.size());
    }
    for (const auto& c : g_cameras) {
        LOGI("  camera id=%s facing=%s sensor_orientation=%d", c.camera_id.c_str(),
             c.facing.c_str(), c.sensor_orientation);
    }
    return true;
}

const vine::camera::CameraInfo* find_camera_locked(const std::string& id) {
    for (const auto& c : g_cameras) {
        if (c.camera_id == id) return &c;
    }
    return nullptr;
}

std::string strip_device_prefix(const std::string& name) {
    const std::string prefix(kDeviceNamePrefix);
    if (name.compare(0, prefix.size(), prefix) == 0) {
        return name.substr(prefix.size());
    }
    return name;
}

void notify_torch_status(const std::string& camera_id, int32_t status) {
    AIBinder* cb = nullptr;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_provider_callback) {
            cb = g_provider_callback;
            AIBinder_incStrong(cb);
        }
    }
    if (!cb) return;

    AParcel* in = nullptr;
    AParcel* out = nullptr;
    if (AIBinder_prepareTransaction(cb, &in) == STATUS_OK && in) {
        write_string(in, camera_id);
        AParcel_writeInt32(in, status);
        AIBinder_transact(cb, TX_PROV_CB_TORCH_MODE_STATUS_CHANGE, &in, &out, 0);
        if (out) AParcel_delete(out);
    }
    AIBinder_decStrong(cb);
}

// ---------------------------------------------------------------------------
// Stream & Session state
// ---------------------------------------------------------------------------
struct ConfiguredStream {
    int32_t id = -1;
    int32_t width = 0;
    int32_t height = 0;
    int32_t format = kHalFmtYuv420_888;
    int64_t usage = 0;
    int32_t data_space = 0;
};

struct DeviceContext {
    std::string camera_id;
};

struct SessionContext {
    std::string camera_id;
    vine::camera::CameraInfo info;
    AIBinder* callback = nullptr;
    std::mutex session_mu;
    std::vector<ConfiguredStream> streams;
    vine::camera::StreamConfig active_cfg;
    // The preview/YUV host stream config chosen at configureStreams, restored
    // after a JPEG still capture switched the host stream to JPEG.
    vine::camera::StreamConfig preview_cfg;
    std::atomic<bool> flushed{false};
    vine::camera::BufferCache buffer_cache;
    int req_fmq_fd = -1;
    int res_fmq_fd = -1;

    void clear_buffer_cache() {
        buffer_cache.clear();
    }

    ~SessionContext() {
        clear_buffer_cache();
        if (callback) {
            AIBinder_decStrong(callback);
            callback = nullptr;
        }
        if (req_fmq_fd >= 0) ::close(req_fmq_fd);
        if (res_fmq_fd >= 0) ::close(res_fmq_fd);
    }
};

// Drives ICameraDeviceCallback::notify (shutter or error)
void send_shutter_notify(AIBinder* cb, int32_t frame_number, int64_t timestamp_ns) {
    if (!cb) return;
    AParcel* in = nullptr;
    AParcel* out = nullptr;
    if (AIBinder_prepareTransaction(cb, &in) != STATUS_OK || !in) return;

    AParcel_writeInt32(in, 1);  // msgs.size()
    // NotifyMsg union (non-null; AIDL unions have NO parcelable size header)
    AParcel_writeInt32(in, 1);
    AParcel_writeInt32(in, kNotifyTagShutter);
    // ShutterMsg parcelable
    AParcel_writeInt32(in, 1);
    const int32_t s_start = AParcel_getDataPosition(in);
    AParcel_writeInt32(in, 0);
    AParcel_writeInt32(in, frame_number);
    AParcel_writeInt64(in, timestamp_ns);
    AParcel_writeInt64(in, timestamp_ns);  // readoutTimestamp
    const int32_t s_end = AParcel_getDataPosition(in);
    AParcel_setDataPosition(in, s_start);
    AParcel_writeInt32(in, s_end - s_start);
    AParcel_setDataPosition(in, s_end);

    AIBinder_transact(cb, TX_DEV_CB_NOTIFY, &in, &out, 0);
    if (out) AParcel_delete(out);
}

void send_error_notify(AIBinder* cb, int32_t frame_number, int32_t error_stream_id, int32_t error_code) {
    if (!cb) return;
    AParcel* in = nullptr;
    AParcel* out = nullptr;
    if (AIBinder_prepareTransaction(cb, &in) != STATUS_OK || !in) return;

    AParcel_writeInt32(in, 1);  // msgs.size()
    // NotifyMsg union (non-null; AIDL unions have NO parcelable size header)
    AParcel_writeInt32(in, 1);
    AParcel_writeInt32(in, kNotifyTagError);
    // ErrorMsg parcelable
    AParcel_writeInt32(in, 1);
    const int32_t e_start = AParcel_getDataPosition(in);
    AParcel_writeInt32(in, 0);
    AParcel_writeInt32(in, frame_number);
    AParcel_writeInt32(in, error_stream_id);
    AParcel_writeInt32(in, error_code);
    const int32_t e_end = AParcel_getDataPosition(in);
    AParcel_setDataPosition(in, e_start);
    AParcel_writeInt32(in, e_end - e_start);
    AParcel_setDataPosition(in, e_end);

    AIBinder_transact(cb, TX_DEV_CB_NOTIFY, &in, &out, 0);
    if (out) AParcel_delete(out);
}

struct OutBufferRef {
    int32_t stream_id = -1;
    int64_t buffer_id = 0;
    vine::camera::CachedBuffer buf;
    int32_t status = kBufferStatusOk;
};

void send_capture_result(AIBinder* cb, int32_t frame_number,
                         const std::vector<uint8_t>& result_meta,
                         const std::vector<OutBufferRef>& out_buffers) {
    if (!cb) return;
    AParcel* in = nullptr;
    AParcel* out = nullptr;
    if (AIBinder_prepareTransaction(cb, &in) != STATUS_OK || !in) return;

    AParcel_writeInt32(in, 1);  // results.size()
    // CaptureResult parcelable
    AParcel_writeInt32(in, 1);
    const int32_t r_start = AParcel_getDataPosition(in);
    AParcel_writeInt32(in, 0);
    AParcel_writeInt32(in, frame_number);
    AParcel_writeInt64(in, 0);  // fmqResultSize = 0 (inline metadata)
    write_camera_metadata_parcel(in, result_meta);

    // outputBuffers[]
    AParcel_writeInt32(in, static_cast<int32_t>(out_buffers.size()));
    for (const auto& b : out_buffers) {
        AParcel_writeInt32(in, 1);
        const int32_t b_start = AParcel_getDataPosition(in);
        AParcel_writeInt32(in, 0);
        AParcel_writeInt32(in, b.stream_id);
        AParcel_writeInt64(in, b.buffer_id);
        // Empty NativeHandle (buffer already held by framework via bufferId)
        write_empty_native_handle(in);

        AParcel_writeInt32(in, b.status);
        // StreamBuffer.aidl: acquireFence and releaseFence are non-nullable NativeHandle
        write_empty_native_handle(in);
        write_empty_native_handle(in);

        const int32_t b_end = AParcel_getDataPosition(in);
        AParcel_setDataPosition(in, b_start);
        AParcel_writeInt32(in, b_end - b_start);
        AParcel_setDataPosition(in, b_end);
    }

    // CaptureResult.aidl: inputBuffer is non-nullable StreamBuffer
    write_empty_stream_buffer(in);
    AParcel_writeInt32(in, 1);  // partialResult = 1
    AParcel_writeInt32(in, 0);  // physicalCameraMetadata[] empty

    const int32_t r_end = AParcel_getDataPosition(in);
    AParcel_setDataPosition(in, r_start);
    AParcel_writeInt32(in, r_end - r_start);
    AParcel_setDataPosition(in, r_end);

    AIBinder_transact(cb, TX_DEV_CB_PROCESS_CAPTURE_RESULT, &in, &out, 0);
    if (out) AParcel_delete(out);
}

// ---------------------------------------------------------------------------
// Runtime libnativewindow.so loader & AHardwareBuffer helpers
// ---------------------------------------------------------------------------
namespace {

struct AhbOpaque;
struct AhbRect {
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
};

struct AhbDesc {
    uint32_t width;
    uint32_t height;
    uint32_t layers;
    uint32_t format;
    uint64_t usage;
    uint32_t stride;
    uint32_t rfu0;
    uint64_t rfu1;
};

struct AhbPlane {
    void* data;
    uint32_t pixelStride;
    uint32_t rowStride;
};

struct AhbPlanes {
    uint32_t planeCount;
    AhbPlane planes[4];
};

// Binary layout of Android cutils/native_handle.h native_handle_t
struct NativeHandleRaw {
    int version;
    int numFds;
    int numInts;
    int data[1];
};

// From AOSP vndk/hardware_buffer.h (CreateFromHandleMethod)
constexpr int32_t kAhbCreateMethodRegister = 2;
constexpr int32_t kAhbCreateMethodClone = 3;
// From NDK android/hardware_buffer.h
constexpr uint64_t kAhbUsageCpuWriteOften = 3ULL << 4;

// From rootless/gralloc_gpu.c cb_handle_t layout (numFds=2, numInts=17)
constexpr uint32_t kCbHandleMagic = 0xABFABF05u;
constexpr size_t kCbHandleNumInts = 17;

using FnAhbCreateFromHandle = int (*)(const AhbDesc*, const NativeHandleRaw*, int32_t, AhbOpaque**);
using FnAhbLock = int (*)(AhbOpaque*, uint64_t, int32_t, const AhbRect*, void**);
using FnAhbLockPlanes = int (*)(AhbOpaque*, uint64_t, int32_t, const AhbRect*, AhbPlanes*);
using FnAhbUnlock = int (*)(AhbOpaque*, int32_t*);
using FnAhbRelease = void (*)(AhbOpaque*);
using FnAhbDescribe = void (*)(const AhbOpaque*, AhbDesc*);

struct NativeWindowApi {
    void* lib = nullptr;
    FnAhbCreateFromHandle create_from_handle = nullptr;
    FnAhbLock lock = nullptr;
    FnAhbLockPlanes lock_planes = nullptr;
    FnAhbUnlock unlock = nullptr;
    FnAhbRelease release = nullptr;
    FnAhbDescribe describe = nullptr;
    bool ready = false;
};

std::once_flag g_nw_once;
NativeWindowApi g_nw_api;
std::atomic<bool> g_logged_nw_load_fail{false};
std::atomic<bool> g_logged_nw_sym_fail{false};
std::atomic<bool> g_logged_ahb_import_fail{false};
std::atomic<bool> g_logged_ahb_lock_fail{false};

const NativeWindowApi& get_native_window_api() {
    std::call_once(g_nw_once, []() {
        g_nw_api.lib = ::dlopen("libnativewindow.so", RTLD_NOW | RTLD_LOCAL);
        if (!g_nw_api.lib) {
            if (!g_logged_nw_load_fail.exchange(true)) {
                LOGW("dlopen(libnativewindow.so) failed: %s; falling back to mmap",
                     ::dlerror());
            }
            return;
        }
        g_nw_api.create_from_handle = reinterpret_cast<FnAhbCreateFromHandle>(
            ::dlsym(g_nw_api.lib, "AHardwareBuffer_createFromHandle"));
        g_nw_api.lock = reinterpret_cast<FnAhbLock>(
            ::dlsym(g_nw_api.lib, "AHardwareBuffer_lock"));
        g_nw_api.lock_planes = reinterpret_cast<FnAhbLockPlanes>(
            ::dlsym(g_nw_api.lib, "AHardwareBuffer_lockPlanes"));
        g_nw_api.unlock = reinterpret_cast<FnAhbUnlock>(
            ::dlsym(g_nw_api.lib, "AHardwareBuffer_unlock"));
        g_nw_api.release = reinterpret_cast<FnAhbRelease>(
            ::dlsym(g_nw_api.lib, "AHardwareBuffer_release"));
        g_nw_api.describe = reinterpret_cast<FnAhbDescribe>(
            ::dlsym(g_nw_api.lib, "AHardwareBuffer_describe"));

        if (!g_nw_api.create_from_handle || !g_nw_api.lock ||
            !g_nw_api.unlock || !g_nw_api.release) {
            if (!g_logged_nw_sym_fail.exchange(true)) {
                LOGW("libnativewindow.so missing required AHardwareBuffer symbols; falling back to mmap");
            }
            return;
        }
        g_nw_api.ready = true;
    });
    return g_nw_api;
}

bool extract_cb_handle_info(const std::vector<int32_t>& ints,
                            uint32_t* out_width, uint32_t* out_height,
                            uint32_t* out_format, uint64_t* out_usage,
                            uint32_t* out_stride) {
    if (ints.size() != kCbHandleNumInts) return false;
    if (static_cast<uint32_t>(ints[7]) != kCbHandleMagic) return false;
    const uint64_t usage_lo = static_cast<uint32_t>(ints[1]);
    const uint64_t usage_hi = static_cast<uint32_t>(ints[2]);
    const uint32_t w = static_cast<uint32_t>(ints[3]);
    const uint32_t h = static_cast<uint32_t>(ints[4]);
    const uint32_t fmt = static_cast<uint32_t>(ints[9]);
    const uint32_t stride = static_cast<uint32_t>(ints[14]);
    if (out_width) *out_width = w;
    if (out_height) *out_height = h;
    if (out_format) *out_format = fmt;
    if (out_usage) *out_usage = usage_lo | (usage_hi << 32);
    if (out_stride) *out_stride = stride;
    return true;
}

AhbDesc build_ahb_desc(const vine::camera::CachedBuffer& buf, const ConfiguredStream& stream) {
    AhbDesc desc{};
    desc.width = stream.width > 0 ? static_cast<uint32_t>(stream.width) : 0u;
    desc.height = stream.height > 0 ? static_cast<uint32_t>(stream.height) : 0u;
    desc.layers = 1u;
    desc.format = static_cast<uint32_t>(stream.format);
    desc.usage = static_cast<uint64_t>(stream.usage);
    desc.stride = desc.width;

    // For goldfish cb_handle_t (gralloc_gpu.c), use the real allocated format,
    // usage, and stride from the handle ints (e.g. 0x22 IMPLEMENTATION_DEFINED
    // is allocated as RGBA_8888 = 1).
    uint32_t cb_w = 0, cb_h = 0, cb_fmt = 0, cb_stride = 0;
    uint64_t cb_usage = 0;
    if (extract_cb_handle_info(buf.ints, &cb_w, &cb_h, &cb_fmt, &cb_usage, &cb_stride)) {
        if (desc.width == 0 && cb_w > 0) desc.width = cb_w;
        if (desc.height == 0 && cb_h > 0) desc.height = cb_h;
        if (cb_fmt != 0) desc.format = cb_fmt;
        if (cb_usage != 0) desc.usage = cb_usage;
        if (cb_stride > 0) desc.stride = cb_stride;
    }
    return desc;
}

vine::camera::SharedOpaque import_buffer_ahb(const vine::camera::CachedBuffer& buf,
                                             const ConfiguredStream& stream) {
    // Keep BLOB/JPEG buffers on mmap: CPU/camera-only BLOBs are plain shm
    // (gralloc_gpu.c transfer() is a no-op) and variable-length JPEG writes
    // rely on fstat(fd[0]) byte capacity.
    if (stream.format == kHalFmtBlob) return {};
    if (buf.fds.empty()) return {};

    const auto& api = get_native_window_api();
    if (!api.ready) return {};

    const size_t nfds = buf.fds.size();
    const size_t nints = buf.ints.size();
    const size_t raw_bytes = sizeof(int) * 3 + sizeof(int) * (nfds + nints);
    std::vector<uint8_t> storage(raw_bytes, 0);
    auto* nh = reinterpret_cast<NativeHandleRaw*>(storage.data());
    nh->version = static_cast<int>(sizeof(int) * 3);  // sizeof(native_handle_t) == 12
    nh->numFds = static_cast<int>(nfds);
    nh->numInts = static_cast<int>(nints);
    for (size_t i = 0; i < nfds; ++i) {
        const int fd = vine::camera::shared_fd_get(buf.fds[i]);
        if (fd < 0) return {};
        nh->data[i] = fd;
    }
    for (size_t i = 0; i < nints; ++i) {
        nh->data[nfds + i] = buf.ints[i];
    }

    const AhbDesc desc = build_ahb_desc(buf, stream);
    AhbOpaque* ahb = nullptr;
    (void)kAhbCreateMethodRegister;  // METHOD_CLONE keeps SharedFd ownership independent
    const int rc = api.create_from_handle(&desc, nh, kAhbCreateMethodClone, &ahb);
    if (rc != 0 || !ahb) {
        if (!g_logged_ahb_import_fail.exchange(true)) {
            LOGW("AHardwareBuffer_createFromHandle failed (rc=%d fmt=0x%x %ux%u stride=%u usage=0x%llx); falling back to mmap",
                 rc, desc.format, desc.width, desc.height, desc.stride,
                 static_cast<unsigned long long>(desc.usage));
        }
        return {};
    }

    return vine::camera::SharedOpaque(ahb, [&api](void* p) {
        if (p && api.release) {
            api.release(static_cast<AhbOpaque*>(p));
        }
    });
}

enum class AhbFillResult {
    kFallback,
    kOk,
    kCopyError,
};

AhbFillResult try_fill_buffer_via_ahb(const vine::camera::CapturedFrame& frame,
                                      const ConfiguredStream& stream,
                                      const vine::camera::CachedBuffer& dst_buf,
                                      const uint8_t* src_bytes,
                                      size_t src_size,
                                      std::string* err) {
    if (!dst_buf.ahb || stream.format == kHalFmtBlob) {
        return AhbFillResult::kFallback;
    }
    const auto& api = get_native_window_api();
    if (!api.ready) {
        return AhbFillResult::kFallback;
    }
    auto* ahb = static_cast<AhbOpaque*>(dst_buf.ahb.get());

    const uint32_t w = stream.width > 0 ? static_cast<uint32_t>(stream.width) : 0u;
    const uint32_t h = stream.height > 0 ? static_cast<uint32_t>(stream.height) : 0u;
    if (w == 0 || h == 0) {
        return AhbFillResult::kFallback;
    }

    if (stream.format == kHalFmtYuv420_888 && api.lock_planes) {
        AhbPlanes planes{};
        const int lrc = api.lock_planes(ahb, kAhbUsageCpuWriteOften, -1, nullptr, &planes);
        if (lrc != 0 || planes.planeCount < 3 ||
            !planes.planes[0].data || !planes.planes[1].data || !planes.planes[2].data) {
            if (!g_logged_ahb_lock_fail.exchange(true)) {
                LOGW("AHardwareBuffer_lockPlanes failed (rc=%d count=%u); falling back to mmap",
                     lrc, planes.planeCount);
            }
            if (lrc == 0) api.unlock(ahb, nullptr);
            return AhbFillResult::kFallback;
        }
        const int32_t ch = (stream.height + 1) / 2;
        vine::camera::OutputPlaneDesc dst_planes[3]{};
        dst_planes[0] = {
            static_cast<uint8_t*>(planes.planes[0].data),
            static_cast<size_t>(planes.planes[0].rowStride) * static_cast<size_t>(h),
            static_cast<int32_t>(planes.planes[0].rowStride),
            static_cast<int32_t>(planes.planes[0].pixelStride > 0 ? planes.planes[0].pixelStride : 1u)
        };
        dst_planes[1] = {
            static_cast<uint8_t*>(planes.planes[1].data),
            static_cast<size_t>(planes.planes[1].rowStride) * static_cast<size_t>(ch),
            static_cast<int32_t>(planes.planes[1].rowStride),
            static_cast<int32_t>(planes.planes[1].pixelStride > 0 ? planes.planes[1].pixelStride : 1u)
        };
        dst_planes[2] = {
            static_cast<uint8_t*>(planes.planes[2].data),
            static_cast<size_t>(planes.planes[2].rowStride) * static_cast<size_t>(ch),
            static_cast<int32_t>(planes.planes[2].rowStride),
            static_cast<int32_t>(planes.planes[2].pixelStride > 0 ? planes.planes[2].pixelStride : 1u)
        };
        const bool ok = vine::camera::copy_yuv420_frame(src_bytes, src_size, frame.planes,
                                                        frame.width, frame.height, dst_planes, err);
        api.unlock(ahb, nullptr);
        return ok ? AhbFillResult::kOk : AhbFillResult::kCopyError;
    }

    if (stream.format == kHalFmtImplDefined) {
        // Prefer lockPlanes so we use the rowStride reported directly by lock.
        if (api.lock_planes) {
            AhbPlanes planes{};
            const int lrc = api.lock_planes(ahb, kAhbUsageCpuWriteOften, -1, nullptr, &planes);
            if (lrc == 0 && planes.planeCount >= 1 && planes.planes[0].data) {
                const int32_t row_stride = planes.planes[0].rowStride > 0
                                               ? static_cast<int32_t>(planes.planes[0].rowStride)
                                               : stream.width * 4;
                const size_t dst_size = static_cast<size_t>(row_stride) * static_cast<size_t>(h);
                const bool ok = vine::camera::copy_yuv420_to_rgba8888(
                    src_bytes, src_size, frame.planes, frame.width, frame.height,
                    static_cast<uint8_t*>(planes.planes[0].data), dst_size, row_stride, err);
                api.unlock(ahb, nullptr);
                return ok ? AhbFillResult::kOk : AhbFillResult::kCopyError;
            }
            if (lrc == 0) api.unlock(ahb, nullptr);
        }

        void* vaddr = nullptr;
        const int lrc = api.lock(ahb, kAhbUsageCpuWriteOften, -1, nullptr, &vaddr);
        if (lrc != 0 || !vaddr) {
            if (!g_logged_ahb_lock_fail.exchange(true)) {
                LOGW("AHardwareBuffer_lock failed (rc=%d fmt=0x%x); falling back to mmap",
                     lrc, stream.format);
            }
            if (lrc == 0) api.unlock(ahb, nullptr);
            return AhbFillResult::kFallback;
        }
        uint32_t px_stride = w;
        if (api.describe) {
            AhbDesc desc{};
            api.describe(ahb, &desc);
            if (desc.stride > 0) px_stride = desc.stride;
        } else {
            const AhbDesc desc = build_ahb_desc(dst_buf, stream);
            if (desc.stride > 0) px_stride = desc.stride;
        }
        const int32_t row_stride = static_cast<int32_t>(px_stride) * 4;
        const size_t dst_size = static_cast<size_t>(row_stride) * static_cast<size_t>(h);
        const bool ok = vine::camera::copy_yuv420_to_rgba8888(
            src_bytes, src_size, frame.planes, frame.width, frame.height,
            static_cast<uint8_t*>(vaddr), dst_size, row_stride, err);
        api.unlock(ahb, nullptr);
        return ok ? AhbFillResult::kOk : AhbFillResult::kCopyError;
    }

    if (stream.format == kHalFmtRaw16) {
        if (frame.planes.empty()) {
            if (err) *err = "RAW16 frame missing plane info";
            return AhbFillResult::kCopyError;
        }
        void* vaddr = nullptr;
        const int lrc = api.lock(ahb, kAhbUsageCpuWriteOften, -1, nullptr, &vaddr);
        if (lrc != 0 || !vaddr) {
            if (!g_logged_ahb_lock_fail.exchange(true)) {
                LOGW("AHardwareBuffer_lock failed (rc=%d fmt=0x%x); falling back to mmap",
                     lrc, stream.format);
            }
            if (lrc == 0) api.unlock(ahb, nullptr);
            return AhbFillResult::kFallback;
        }
        uint32_t px_stride = w;
        if (api.describe) {
            AhbDesc desc{};
            api.describe(ahb, &desc);
            if (desc.stride > 0) px_stride = desc.stride;
        } else {
            const AhbDesc desc = build_ahb_desc(dst_buf, stream);
            if (desc.stride > 0) px_stride = desc.stride;
        }
        const int32_t row_stride = static_cast<int32_t>(px_stride) * 2;
        const size_t dst_size = static_cast<size_t>(row_stride) * static_cast<size_t>(h);
        vine::camera::OutputPlaneDesc dst_plane{};
        dst_plane.data = static_cast<uint8_t*>(vaddr);
        dst_plane.size = dst_size;
        dst_plane.pixel_stride = 2;
        dst_plane.row_stride = row_stride;
        const bool ok = vine::camera::copy_raw16_frame(src_bytes, src_size, frame.planes[0],
                                                        frame.width, frame.height, dst_plane, err);
        api.unlock(ahb, nullptr);
        return ok ? AhbFillResult::kOk : AhbFillResult::kCopyError;
    }

    return AhbFillResult::kFallback;
}

}  // namespace

// Copies a host CapturedFrame (memfd) into a guest output gralloc buffer.
bool fill_output_buffer(const vine::camera::CapturedFrame& frame,
                        const ConfiguredStream& stream,
                        const vine::camera::CachedBuffer& dst_buf,
                        std::string* err) {
    const auto& dst_fds = dst_buf.fds;
    if (frame.memfd < 0 || dst_fds.empty()) {
        if (err) *err = "invalid src or dst buffer fd";
        return false;
    }
    const int dst_fd0 = vine::camera::shared_fd_get(dst_fds[0]);
    if (dst_fd0 < 0) {
        if (err) *err = "invalid dst buffer fd[0]";
        return false;
    }
    struct stat dst_st{};
    if (::fstat(dst_fd0, &dst_st) != 0 || dst_st.st_size <= 0) {
        if (err) *err = "fstat(dst_fd) failed";
        return false;
    }
    const size_t src_size = frame.total_bytes;
    const size_t dst_size = static_cast<size_t>(dst_st.st_size);
    if (src_size == 0) {
        if (err) *err = "source frame is empty";
        return false;
    }

    void* src_map = ::mmap(nullptr, src_size, PROT_READ, MAP_SHARED, frame.memfd, 0);
    if (src_map == MAP_FAILED) {
        if (err) *err = std::string("mmap(src) failed: ") + std::strerror(errno);
        return false;
    }
    const auto* src_bytes = static_cast<const uint8_t*>(src_map);
    bool ok = false;

    // Write via AHardwareBuffer lock/unlock when imported so GPU-backed buffers
    // (such as IMPLEMENTATION_DEFINED 0x22) upload shadow memory on unlock.
    // BLOB/JPEG buffers intentionally stay on the mmap path.
    const AhbFillResult ahb_res =
        try_fill_buffer_via_ahb(frame, stream, dst_buf, src_bytes, src_size, err);
    if (ahb_res != AhbFillResult::kFallback) {
        ::munmap(src_map, src_size);
        return ahb_res == AhbFillResult::kOk;
    }

    // Multi-fd YUV_420_888: if 3+ fds are supplied and fd[0] is smaller than a
    // full packed I420 frame, treat fd[0..2] as separate Y/U/V plane buffers.
    const int32_t cw = (stream.width + 1) / 2;
    const int32_t ch = (stream.height + 1) / 2;
    const size_t min_packed_yuv =
        (stream.width > 0 && stream.height > 0)
            ? static_cast<size_t>(stream.width) * static_cast<size_t>(stream.height) +
                  2u * static_cast<size_t>(cw) * static_cast<size_t>(ch)
            : 0;
    if (stream.format == kHalFmtYuv420_888 && dst_fds.size() >= 3 && dst_size < min_packed_yuv) {
        void* maps[3] = {MAP_FAILED, MAP_FAILED, MAP_FAILED};
        size_t sizes[3] = {0, 0, 0};
        vine::camera::OutputPlaneDesc dst_planes[3]{};
        bool mapped_all = true;
        for (int p = 0; p < 3; ++p) {
            const int pfd = vine::camera::shared_fd_get(dst_fds[static_cast<size_t>(p)]);
            struct stat pst{};
            if (pfd < 0 || ::fstat(pfd, &pst) != 0 || pst.st_size <= 0) {
                mapped_all = false;
                break;
            }
            sizes[p] = static_cast<size_t>(pst.st_size);
            maps[p] = ::mmap(nullptr, sizes[p], PROT_READ | PROT_WRITE, MAP_SHARED, pfd, 0);
            if (maps[p] == MAP_FAILED) {
                mapped_all = false;
                break;
            }
            const int32_t stride = (p == 0) ? stream.width : cw;
            dst_planes[p] = {static_cast<uint8_t*>(maps[p]), sizes[p], stride, 1};
        }
        if (mapped_all) {
            ok = vine::camera::copy_yuv420_frame(src_bytes, src_size, frame.planes,
                                                 frame.width, frame.height, dst_planes, err);
        } else if (err) {
            *err = "failed to mmap multi-fd YUV420 planes";
        }
        for (int p = 0; p < 3; ++p) {
            if (maps[p] != MAP_FAILED) ::munmap(maps[p], sizes[p]);
        }
        ::munmap(src_map, src_size);
        return ok;
    }

    void* dst_map = ::mmap(nullptr, dst_size, PROT_READ | PROT_WRITE, MAP_SHARED, dst_fd0, 0);
    if (dst_map == MAP_FAILED) {
        ::munmap(src_map, src_size);
        if (err) *err = std::string("mmap(dst) failed: ") + std::strerror(errno);
        return false;
    }
    auto* dst_bytes = static_cast<uint8_t*>(dst_map);

    if (stream.format == kHalFmtBlob) {
        // The consumer (ImageReader/Java Image) reads the camera3_jpeg_blob_v2
        // trailer at (logical blob size - 8), where the logical size is the
        // buffer width it sees - NOT the page-aligned allocation size we get
        // from fstat (gralloc rounds the shm allocation up to 4096). Writing
        // the trailer at dst_size - 8 put it past what the app reads, so it
        // fell back to "No JPEG/HEIC header detected" and could not save.
        size_t blob_capacity = dst_size;
        uint32_t cb_w = 0, cb_h = 0;
        if (extract_cb_handle_info(dst_buf.ints, &cb_w, &cb_h, nullptr, nullptr, nullptr) &&
            cb_w > 0 && cb_h > 0) {
            const uint64_t logical = static_cast<uint64_t>(cb_w) * cb_h;
            if (logical >= 8 && logical <= dst_size) {
                blob_capacity = static_cast<size_t>(logical);
            }
        }
        ok = vine::camera::copy_jpeg_blob(src_bytes, src_size, dst_bytes, blob_capacity, err);
    } else if (stream.format == kHalFmtRaw16) {
        if (!frame.planes.empty()) {
            vine::camera::OutputPlaneDesc dst_plane{};
            dst_plane.data = dst_bytes;
            dst_plane.size = dst_size;
            dst_plane.pixel_stride = 2;
            dst_plane.row_stride = stream.width * 2;
            ok = vine::camera::copy_raw16_frame(src_bytes, src_size, frame.planes[0],
                                                frame.width, frame.height, dst_plane, err);
        } else if (err) {
            *err = "RAW16 frame missing plane info";
        }
    } else if (stream.format == kHalFmtImplDefined) {
        // Guest allocates IMPLEMENTATION_DEFINED (0x22) buffers as RGBA_8888.
        int32_t row_stride = stream.width * 4;
        if (stream.height > 0 && dst_size >= static_cast<size_t>(row_stride) * static_cast<size_t>(stream.height)) {
            const size_t derived = dst_size / static_cast<size_t>(stream.height);
            if (derived >= static_cast<size_t>(row_stride) && (derived % 4u) == 0u) {
                row_stride = static_cast<int32_t>(derived);
            }
        }
        if (frame.width != stream.width || frame.height != stream.height) {
            ok = vine::camera::copy_yuv420_to_rgba8888_scaled(
                src_bytes, src_size, frame.planes, frame.width, frame.height,
                dst_bytes, dst_size, stream.width, stream.height, row_stride, err);
        } else {
            ok = vine::camera::copy_yuv420_to_rgba8888(src_bytes, src_size, frame.planes,
                                                       frame.width, frame.height,
                                                       dst_bytes, dst_size, row_stride, err);
        }
    } else {
        // Format 0x23 (YUV_420_888): single helper for destination plane layout.
        vine::camera::OutputPlaneDesc dst_planes[3]{};
        if (vine::camera::compute_yuv420_dst_planes(
                dst_bytes, dst_size, stream.width, stream.height, dst_planes, err)) {
            if (frame.width != stream.width || frame.height != stream.height) {
                ok = vine::camera::copy_yuv420_frame_scaled(
                    src_bytes, src_size, frame.planes, frame.width, frame.height,
                    dst_planes, stream.width, stream.height, err);
            } else {
                ok = vine::camera::copy_yuv420_frame(src_bytes, src_size, frame.planes,
                                                     frame.width, frame.height, dst_planes, err);
            }
        }
    }

    ::munmap(dst_map, dst_size);
    ::munmap(src_map, src_size);
    return ok;
}

// ---------------------------------------------------------------------------
// ICameraDeviceSession binder callbacks
// ---------------------------------------------------------------------------
void* on_session_create(void* args) { return args; }
void on_session_destroy(void* user_data) { delete static_cast<SessionContext*>(user_data); }

binder_status_t on_session_transact(AIBinder* binder, transaction_code_t code,
                                    const AParcel* in, AParcel* out) {
    auto* ctx = static_cast<SessionContext*>(AIBinder_getUserData(binder));
    if (!ctx) {
        return write_service_error(out, kStatusInternalError, "null session context");
    }

    switch (code) {
        case TX_GET_INTERFACE_VERSION:
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, kInterfaceVersion);
        case TX_GET_INTERFACE_HASH:
            AParcel_writeInt32(out, EX_NONE);
            return write_string(out, kInterfaceHash);

        case TX_SESSION_CLOSE: {
            LOGI("session.close(%s)", ctx->camera_id.c_str());
            ctx->flushed.store(true);
            {
                auto client = get_or_create_client();
                std::string err;
                client->close_camera(&err);
            }
            {
                std::lock_guard<std::mutex> slk(ctx->session_mu);
                if (ctx->callback) {
                    AIBinder_decStrong(ctx->callback);
                    ctx->callback = nullptr;
                }
                ctx->clear_buffer_cache();
                ctx->streams.clear();
            }
            return AParcel_writeInt32(out, EX_NONE);
        }

        case TX_SESSION_CONFIGURE_STREAMS: {
            int32_t non_null = 0;
            if (AParcel_readInt32(in, &non_null) != STATUS_OK || non_null == 0) {
                LOGE("configureStreams: null StreamConfiguration (non_null=%d)", non_null);
                return write_service_error(out, kStatusIllegalArgument, "null StreamConfiguration");
            }
            int32_t cfg_size = 0;
            if (AParcel_readInt32(in, &cfg_size) != STATUS_OK || cfg_size < 4) {
                LOGE("configureStreams: failed to read StreamConfiguration size (%d)", cfg_size);
                return write_service_error(out, kStatusIllegalArgument, "invalid StreamConfiguration size");
            }
            int32_t num_streams = 0;
            const binder_status_t nst = AParcel_readInt32(in, &num_streams);
            if (nst != STATUS_OK || num_streams <= 0 || num_streams > 64) {
                LOGE("configureStreams: invalid stream list (size=%d n=%d rc=%d)", cfg_size,
                     num_streams, static_cast<int>(nst));
                return write_service_error(out, kStatusIllegalArgument, "invalid stream list");
            }
            LOGI("configureStreams enter: non_null=%d cfg_size=%d num_streams=%d", non_null, cfg_size,
                 num_streams);

            std::vector<ConfiguredStream> parsed;
            parsed.reserve(static_cast<size_t>(num_streams));
            for (int32_t i = 0; i < num_streams; ++i) {
                int32_t sn = 0;
                if (AParcel_readInt32(in, &sn) != STATUS_OK) {
                    LOGE("configureStreams: failed to read null marker for stream %d", i);
                    return write_service_error(out, kStatusIllegalArgument, "truncated stream entry");
                }
                if (sn == 0) continue;
                const int32_t s_start = AParcel_getDataPosition(in);
                int32_t s_size = 0;
                if (AParcel_readInt32(in, &s_size) != STATUS_OK || s_size < 4) {
                    LOGE("configureStreams: failed to read size for stream %d (s_size=%d)", i, s_size);
                    return write_service_error(out, kStatusIllegalArgument, "invalid stream parcel size");
                }

                ConfiguredStream cs;
                int32_t stream_type = 0;
                if (AParcel_readInt32(in, &cs.id) != STATUS_OK ||
                    AParcel_readInt32(in, &stream_type) != STATUS_OK ||
                    AParcel_readInt32(in, &cs.width) != STATUS_OK ||
                    AParcel_readInt32(in, &cs.height) != STATUS_OK ||
                    AParcel_readInt32(in, &cs.format) != STATUS_OK ||
                    AParcel_readInt64(in, &cs.usage) != STATUS_OK ||
                    AParcel_readInt32(in, &cs.data_space) != STATUS_OK) {
                    LOGE("configureStreams: failed to read fields for stream %d", i);
                    return write_service_error(out, kStatusIllegalArgument, "truncated stream fields");
                }
                if (s_start < 0 || s_start > std::numeric_limits<int32_t>::max() - s_size ||
                    AParcel_setDataPosition(in, s_start + s_size) != STATUS_OK) {
                    LOGE("configureStreams: failed to advance past stream %d (start=%d size=%d)",
                         i, s_start, s_size);
                    return write_service_error(out, kStatusIllegalArgument, "bad stream parcel offset");
                }
                parsed.push_back(cs);
            }

            if (parsed.empty()) {
                return write_service_error(out, kStatusIllegalArgument, "no valid streams");
            }

            // Configure primary host stream (prefer preview/YUV if multiple, else first)
            const ConfiguredStream* primary = &parsed[0];
            for (const auto& s : parsed) {
                if (s.format == kHalFmtYuv420_888 || s.format == kHalFmtImplDefined) {
                    primary = &s;
                    break;
                }
            }
            vine::camera::StreamConfig req_cfg;
            req_cfg.width = primary->width > 0 ? primary->width : 1280;
            req_cfg.height = primary->height > 0 ? primary->height : 720;
            req_cfg.format = hal_fmt_to_bridge_name(primary->format);
            // Fastest advertised rate up to 30; the first range is often the slowest.
            req_cfg.fps = 0;
            for (size_t r = 1; r < ctx->info.fps_ranges.size(); r += 2) {
                const int32_t top = ctx->info.fps_ranges[r];
                if (top <= 30 && top > req_cfg.fps) req_cfg.fps = top;
            }
            if (req_cfg.fps == 0) req_cfg.fps = 30;

            vine::camera::StreamConfig actual_cfg;
            std::string cfg_err;
            bool ok = false;
            {
                auto client = get_or_create_client();
                ok = client->configure_stream(req_cfg, &actual_cfg, &cfg_err);
            }
            if (!ok) {
                LOGE("configureStreams: configure_stream(%s %dx%d fps=%d) failed: %s",
                     req_cfg.format.c_str(), req_cfg.width, req_cfg.height, req_cfg.fps, cfg_err.c_str());
                return write_service_error(out, map_host_error_to_status(cfg_err), cfg_err.c_str());
            }
            LOGI("configureStreams OK: %s %dx%d fps=%d (actual %s %dx%d)", req_cfg.format.c_str(),
                 req_cfg.width, req_cfg.height, req_cfg.fps, actual_cfg.format.c_str(),
                 actual_cfg.width, actual_cfg.height);

            {
                std::lock_guard<std::mutex> slk(ctx->session_mu);
                ctx->streams = parsed;
                ctx->active_cfg = actual_cfg;
                ctx->preview_cfg = req_cfg;
                ctx->flushed.store(false);
            }

            // Write HalStream[] response
            AParcel_writeInt32(out, EX_NONE);
            AParcel_writeInt32(out, static_cast<int32_t>(parsed.size()));
            for (const auto& s : parsed) {
                AParcel_writeInt32(out, 1);
                const int32_t h_start = AParcel_getDataPosition(out);
                AParcel_writeInt32(out, 0);
                // HalStream.aidl field order:
                //   id, overrideFormat, producerUsage, consumerUsage,
                //   maxBuffers, overrideDataSpace, physicalCameraId, supportOffline,
                //   enableHalBufferManager
                AParcel_writeInt32(out, s.id);
                AParcel_writeInt32(out, s.format);
                AParcel_writeInt64(out, s.usage | kUsageCameraOutput | kUsageSwWriteOften | kUsageSwReadOften);
                AParcel_writeInt64(out, 0);   // consumerUsage
                AParcel_writeInt32(out, 4);   // maxBuffers
                AParcel_writeInt32(out, s.data_space);  // overrideDataSpace (echo requested)
                write_string(out, "");        // physicalCameraId
                AParcel_writeBool(out, false);  // supportOffline
                AParcel_writeBool(out, false);  // enableHalBufferManager
                const int32_t h_end = AParcel_getDataPosition(out);
                AParcel_setDataPosition(out, h_start);
                AParcel_writeInt32(out, h_end - h_start);
                AParcel_setDataPosition(out, h_end);
            }
            return STATUS_OK;
        }

        case TX_SESSION_CONSTRUCT_DEFAULT_REQUEST_SETTINGS: {
            int32_t tmpl = 1;
            AParcel_readInt32(in, &tmpl);
            const auto blob = vine::camera::build_request_template_metadata(tmpl, ctx->info);
            AParcel_writeInt32(out, EX_NONE);
            return write_camera_metadata_parcel(out, blob);
        }

        case TX_SESSION_FLUSH: {
            ctx->flushed.store(true);
            return AParcel_writeInt32(out, EX_NONE);
        }

        case TX_SESSION_GET_CAPTURE_REQUEST_METADATA_QUEUE: {
            AParcel_writeInt32(out, EX_NONE);
            return write_mq_descriptor(out, ctx->req_fmq_fd, 1, 0);
        }

        case TX_SESSION_GET_CAPTURE_RESULT_METADATA_QUEUE: {
            AParcel_writeInt32(out, EX_NONE);
            return write_mq_descriptor(out, ctx->res_fmq_fd, 1, 0);
        }

        case TX_SESSION_IS_RECONFIGURATION_REQUIRED: {
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeBool(out, true);
        }

        case TX_SESSION_PROCESS_CAPTURE_REQUEST: {
            int32_t num_reqs = 0;
            if (AParcel_readInt32(in, &num_reqs) != STATUS_OK || num_reqs < 0) {
                return write_service_error(out, kStatusIllegalArgument, "invalid request array");
            }

            int32_t processed = 0;
            AIBinder* cb = nullptr;
            {
                std::lock_guard<std::mutex> slk(ctx->session_mu);
                if (ctx->callback) {
                    cb = ctx->callback;
                    AIBinder_incStrong(cb);
                }
            }

            for (int32_t r = 0; r < num_reqs; ++r) {
                int32_t rn = 0;
                if (AParcel_readInt32(in, &rn) != STATUS_OK || rn == 0) continue;
                const int32_t r_start = AParcel_getDataPosition(in);
                int32_t r_size = 0;
                AParcel_readInt32(in, &r_size);

                int32_t frame_number = 0;
                int64_t fmq_settings_size = 0;
                AParcel_readInt32(in, &frame_number);
                AParcel_readInt64(in, &fmq_settings_size);
                std::vector<uint8_t> settings_blob;
                read_camera_metadata_parcel(in, settings_blob);

                // Skip inputBuffer (StreamBuffer)
                int32_t has_input = 0;
                AParcel_readInt32(in, &has_input);
                if (has_input != 0) {
                    const int32_t i_start = AParcel_getDataPosition(in);
                    int32_t i_size = 0;
                    AParcel_readInt32(in, &i_size);
                    if (i_size >= 4) AParcel_setDataPosition(in, i_start + i_size);
                }

                // CaptureRequest.aidl: inputWidth and inputHeight precede outputBuffers[]
                int32_t input_width = 0;
                int32_t input_height = 0;
                AParcel_readInt32(in, &input_width);
                AParcel_readInt32(in, &input_height);

                // Read outputBuffers[]
                int32_t num_bufs = 0;
                AParcel_readInt32(in, &num_bufs);
                std::vector<OutBufferRef> bufs;
                for (int32_t b = 0; b < num_bufs; ++b) {
                    int32_t bn = 0;
                    AParcel_readInt32(in, &bn);
                    if (bn == 0) continue;
                    const int32_t b_start = AParcel_getDataPosition(in);
                    int32_t b_size = 0;
                    AParcel_readInt32(in, &b_size);

                    OutBufferRef ref;
                    AParcel_readInt32(in, &ref.stream_id);
                    AParcel_readInt64(in, &ref.buffer_id);
                    // NativeHandle
                    int32_t hn = 0;
                    AParcel_readInt32(in, &hn);
                    if (hn != 0) {
                        const int32_t h_start = AParcel_getDataPosition(in);
                        int32_t h_size = 0;
                        AParcel_readInt32(in, &h_size);
                        int32_t nfds = 0;
                        AParcel_readInt32(in, &nfds);
                        vine::camera::CachedBuffer new_buf;
                        if (nfds > 0 && nfds <= 64) {
                            new_buf.fds.reserve(static_cast<size_t>(nfds));
                            for (int32_t f = 0; f < nfds; ++f) {
                                int pfd = -1;
                                if (AParcel_readParcelFileDescriptor(in, &pfd) == STATUS_OK && pfd >= 0) {
                                    new_buf.fds.push_back(vine::camera::make_shared_fd(pfd));
                                }
                            }
                        }
                        int32_t nints = 0;
                        if (AParcel_readInt32(in, &nints) == STATUS_OK && nints > 0 && nints <= 256) {
                            new_buf.ints.reserve(static_cast<size_t>(nints));
                            for (int32_t k = 0; k < nints; ++k) {
                                int32_t iv = 0;
                                if (AParcel_readInt32(in, &iv) == STATUS_OK) {
                                    new_buf.ints.push_back(iv);
                                }
                            }
                        }
                        if (!new_buf.fds.empty()) {
                            ConfiguredStream match_stream;
                            bool have_stream = false;
                            {
                                std::lock_guard<std::mutex> slk(ctx->session_mu);
                                for (const auto& cs : ctx->streams) {
                                    if (cs.id == ref.stream_id) {
                                        match_stream = cs;
                                        have_stream = true;
                                        break;
                                    }
                                }
                            }
                            if (have_stream) {
                                new_buf.ahb = import_buffer_ahb(new_buf, match_stream);
                            }
                            {
                                std::lock_guard<std::mutex> slk(ctx->session_mu);
                                ctx->buffer_cache.put_buffer(ref.stream_id, ref.buffer_id, new_buf);
                            }
                            ref.buf = std::move(new_buf);
                        }
                        if (h_size >= 4) AParcel_setDataPosition(in, h_start + h_size);
                    }
                    if (ref.buf.fds.empty() && ref.buffer_id != 0) {
                        std::lock_guard<std::mutex> slk(ctx->session_mu);
                        ref.buf = ctx->buffer_cache.get_buffer(ref.stream_id, ref.buffer_id);
                    }
                    if (b_size >= 4) AParcel_setDataPosition(in, b_start + b_size);
                    bufs.push_back(ref);
                }

                if (r_size >= 4) AParcel_setDataPosition(in, r_start + r_size);

                // A JPEG/BLOB stream in this request needs a real still capture: the
                // host bridge carries one stream at a time, so the host stream is
                // switched to JPEG for the shot and back to the preview stream.
                ConfiguredStream jpeg_stream{};
                bool has_jpeg = false;
                {
                    std::lock_guard<std::mutex> slk(ctx->session_mu);
                    for (const auto& b : bufs) {
                        for (const auto& cs : ctx->streams) {
                            if (cs.id == b.stream_id && cs.format == kHalFmtBlob) {
                                jpeg_stream = cs;
                                has_jpeg = true;
                                break;
                            }
                        }
                        if (has_jpeg) break;
                    }
                }
                const bool still_shot = has_jpeg && jpeg_stream.width > 0 && jpeg_stream.height > 0;

                // Extract control overrides from request metadata
                vine::camera::CaptureRequest cap_req;
                std::string active_format;
                {
                    std::lock_guard<std::mutex> slk(ctx->session_mu);
                    active_format = ctx->active_cfg.format;
                }
                cap_req.template_name =
                    (still_shot || active_format == "JPEG" || active_format == "RAW_SENSOR")
                        ? "still"
                        : "preview";
                cap_req.repeating = (cap_req.template_name == "preview");
                if (!settings_blob.empty()) {
                    vine::camera::extract_request_controls(
                        settings_blob.data(), settings_blob.size(), cap_req);
                }

                vine::camera::CapturedFrame jpeg_frame;
                bool jpeg_ok = false;
                std::string jpeg_err;
                if (still_shot && !ctx->flushed.load()) {
                    auto client = get_or_create_client();
                    vine::camera::StreamConfig jpeg_cfg;
                    jpeg_cfg.width = jpeg_stream.width;
                    jpeg_cfg.height = jpeg_stream.height;
                    jpeg_cfg.format = "JPEG";
                    vine::camera::StreamConfig jpeg_actual;
                    std::string jcfg_err;
                    if (client->configure_stream(jpeg_cfg, &jpeg_actual, &jcfg_err)) {
                        jpeg_ok = client->capture_one(cap_req, jpeg_frame, &jpeg_err);
                    } else {
                        jpeg_err = "configure JPEG stream failed: " + jcfg_err;
                    }
                    // Restore the preview stream for the rest of this request and
                    // for the preview frames that follow the shot.
                    vine::camera::StreamConfig preview_cfg;
                    {
                        std::lock_guard<std::mutex> slk(ctx->session_mu);
                        preview_cfg = ctx->preview_cfg;
                    }
                    if (preview_cfg.width > 0 && preview_cfg.height > 0) {
                        vine::camera::StreamConfig pactual;
                        std::string perr;
                        if (client->configure_stream(preview_cfg, &pactual, &perr)) {
                            std::lock_guard<std::mutex> slk(ctx->session_mu);
                            ctx->active_cfg = pactual;
                        } else {
                            LOGW("restore preview stream failed: %s", perr.c_str());
                        }
                    }
                }

                vine::camera::CapturedFrame frame;
                std::string cap_err;
                bool cap_ok = false;
                bool have_preview = false;
                if (!ctx->flushed.load()) {
                    if (still_shot) {
                        if (jpeg_ok) {
                            cap_ok = true;
                            // The preview buffers of this request still need a frame.
                            vine::camera::CaptureRequest preview_req = cap_req;
                            preview_req.template_name = "preview";
                            preview_req.repeating = true;
                            auto client = get_or_create_client();
                            std::string perr;
                            have_preview = client->capture_one(preview_req, frame, &perr);
                            if (!have_preview) {
                                LOGW("catch preview after still frame=%d failed: %s",
                                     frame_number, perr.c_str());
                            }
                        } else {
                            cap_err = jpeg_err;
                        }
                    } else {
                        auto client = get_or_create_client();
                        cap_ok = client->capture_one(cap_req, frame, &cap_err);
                        have_preview = cap_ok;
                    }
                } else {
                    cap_err = "session flushed";
                }

                if (!cap_ok) {
                    {
                        static std::mutex log_mu;
                        static auto last_log = std::chrono::steady_clock::time_point{};
                        static uint64_t suppressed = 0;
                        const auto now = std::chrono::steady_clock::now();
                        std::lock_guard<std::mutex> llk(log_mu);
                        if (last_log.time_since_epoch().count() == 0 ||
                            now - last_log >= std::chrono::seconds(1)) {
                            if (suppressed > 0) {
                                LOGW("capture_one frame=%d failed: %s (suppressed=%llu)",
                                     frame_number, cap_err.c_str(),
                                     static_cast<unsigned long long>(suppressed));
                            } else {
                                LOGW("capture_one frame=%d failed: %s", frame_number,
                                     cap_err.c_str());
                            }
                            last_log = now;
                            suppressed = 0;
                        } else {
                            ++suppressed;
                        }
                    }
                    for (auto& b : bufs) {
                        b.status = kBufferStatusError;
                        b.buf = {};
                    }
                    if (is_device_lost_error(cap_err)) {
                        ctx->flushed.store(true);
                        send_error_notify(cb, frame_number, -1, kErrorDevice);
                    } else {
                        send_error_notify(cb, frame_number, -1, kErrorRequest);
                    }
                    send_capture_result(cb, frame_number, {}, bufs);
                    ++processed;
                    continue;
                }

                const vine::camera::CapturedFrame& shutter_src =
                    (still_shot && jpeg_ok) ? jpeg_frame : frame;
                send_shutter_notify(cb, frame_number, shutter_src.timestamp_ns);

                for (auto& b : bufs) {
                    const bool is_jpeg_buf = has_jpeg && b.stream_id == jpeg_stream.id && jpeg_ok;
                    const vine::camera::CapturedFrame& src = is_jpeg_buf ? jpeg_frame : frame;
                    if (!is_jpeg_buf && !have_preview) {
                        b.status = kBufferStatusError;
                        b.buf = {};
                        continue;
                    }
                    ConfiguredStream matched;
                    matched.width = src.width;
                    matched.height = src.height;
                    matched.format = is_jpeg_buf ? kHalFmtBlob : kHalFmtYuv420_888;
                    {
                        std::lock_guard<std::mutex> slk(ctx->session_mu);
                        for (const auto& cs : ctx->streams) {
                            if (cs.id == b.stream_id) {
                                matched = cs;
                                break;
                            }
                        }
                    }
                    std::string copy_err;
                    if (!b.buf.fds.empty() && !fill_output_buffer(src, matched, b.buf, &copy_err)) {
                        LOGW("fill_output_buffer frame=%d stream=%d failed: %s",
                             frame_number, b.stream_id, copy_err.c_str());
                        b.status = kBufferStatusError;
                        send_error_notify(cb, frame_number, b.stream_id, kErrorBuffer);
                    }
                    b.buf = {};  // release capture's shared ref; cache keeps its own
                }

                // SENSOR_TIMESTAMP must equal the shutter timestamp we just sent
                // (Camera3Device: "sensor timestamp ... doesn't match shutter
                // timestamp" -> ERROR_DEVICE -> app sees CAMERA_ERROR and closes
                // the camera). After a still shot the shutter timestamp is the
                // JPEG frame's, not the follow-up preview frame's.
                const auto res_meta = vine::camera::build_capture_result_metadata(
                    shutter_src, cap_req, ctx->info);
                send_capture_result(cb, frame_number, res_meta, bufs);
                ++processed;
            }

            // Read BufferCache[] cachesToRemove and evict closed fds
            int32_t num_remove = 0;
            if (AParcel_readInt32(in, &num_remove) == STATUS_OK && num_remove > 0) {
                std::lock_guard<std::mutex> slk(ctx->session_mu);
                for (int32_t i = 0; i < num_remove; ++i) {
                    int32_t cn = 0;
                    if (AParcel_readInt32(in, &cn) != STATUS_OK) break;
                    if (cn == 0) continue;
                    const int32_t c_start = AParcel_getDataPosition(in);
                    int32_t c_size = 0;
                    AParcel_readInt32(in, &c_size);
                    int32_t stream_id = -1;
                    int64_t buffer_id = 0;
                    AParcel_readInt32(in, &stream_id);
                    AParcel_readInt64(in, &buffer_id);
                    ctx->buffer_cache.erase(stream_id, buffer_id);
                    if (c_size >= 4) AParcel_setDataPosition(in, c_start + c_size);
                }
            }

            if (cb) AIBinder_decStrong(cb);
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, processed);
        }

        case TX_SESSION_SIGNAL_STREAM_FLUSH:
            // oneway method: must not write a status/reply header to out parcel
            return STATUS_OK;

        case TX_SESSION_REPEATING_REQUEST_END:
            return AParcel_writeInt32(out, EX_NONE);

        case TX_SESSION_SWITCH_TO_OFFLINE:
            return write_service_error(out, kStatusOperationNotSupported, "switchToOffline not supported");

        default:
            return STATUS_UNKNOWN_TRANSACTION;
    }
}

// ---------------------------------------------------------------------------
// ICameraDevice binder callbacks
// ---------------------------------------------------------------------------
void* on_device_create(void* args) { return args; }
void on_device_destroy(void* user_data) { delete static_cast<DeviceContext*>(user_data); }

binder_status_t on_device_transact(AIBinder* binder, transaction_code_t code,
                                   const AParcel* in, AParcel* out) {
    auto* ctx = static_cast<DeviceContext*>(AIBinder_getUserData(binder));
    const std::string cam_id = ctx ? ctx->camera_id : std::string();

    switch (code) {
        case TX_GET_INTERFACE_VERSION:
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, kInterfaceVersion);
        case TX_GET_INTERFACE_HASH:
            AParcel_writeInt32(out, EX_NONE);
            return write_string(out, kInterfaceHash);

        case TX_DEVICE_GET_RESOURCE_COST: {
            AParcel_writeInt32(out, EX_NONE);
            AParcel_writeInt32(out, 1);    // CameraResourceCost non-null
            const int32_t start = AParcel_getDataPosition(out);
            AParcel_writeInt32(out, 0);
            AParcel_writeInt32(out, 100);  // resourceCost
            AParcel_writeInt32(out, 0);    // conflictingDevices[] empty
            const int32_t end = AParcel_getDataPosition(out);
            AParcel_setDataPosition(out, start);
            AParcel_writeInt32(out, end - start);
            AParcel_setDataPosition(out, end);
            return STATUS_OK;
        }

        case TX_DEVICE_GET_CAMERA_CHARACTERISTICS: {
            vine::camera::CameraInfo info;
            std::string err;
            if (!ensure_camera_list(&err)) {
                return write_service_error(out, map_host_error_to_status(err), err.c_str());
            }
            {
                std::lock_guard<std::mutex> lk(g_mu);
                const auto* found = find_camera_locked(cam_id);
                if (!found) {
                    return write_service_error(out, kStatusIllegalArgument, "unknown camera id");
                }
                info = *found;
            }
            const auto blob = vine::camera::build_characteristics_metadata(info);
            LOGI("getCameraCharacteristics(%s): facing=%s blob=%zu", cam_id.c_str(),
                 info.facing.c_str(), blob.size());
            AParcel_writeInt32(out, EX_NONE);
            return write_camera_metadata_parcel(out, blob);
        }

        case TX_DEVICE_GET_PHYSICAL_CAMERA_CHARACTERISTICS:
            return write_service_error(out, kStatusIllegalArgument, "no physical sub-cameras");

        case TX_DEVICE_IS_STREAM_COMBINATION_SUPPORTED: {
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeBool(out, true);
        }

        case TX_DEVICE_OPEN: {
            AIBinder* callback = nullptr;
            if (AParcel_readStrongBinder(in, &callback) != STATUS_OK) {
                return write_service_error(out, kStatusIllegalArgument, "missing callback binder");
            }
            if (!associate_device_callback(callback)) {
                if (callback) AIBinder_decStrong(callback);
                LOGE("open(%s): callback is not an ICameraDeviceCallback", cam_id.c_str());
                return write_service_error(out, kStatusIllegalArgument, "bad callback binder");
            }
            vine::camera::CameraInfo info;
            std::string err;
            bool ok = false;
            if (ensure_camera_list(&err)) {
                {
                    std::lock_guard<std::mutex> lk(g_mu);
                    const auto* found = find_camera_locked(cam_id);
                    if (found) info = *found;
                }
                auto client = get_or_create_client();
                // The host ACameraManager_openCamera can take several seconds on
                // the first open (HAL init), close to the default 8 s IO timeout.
                // Give open its own budget, then go back to the default.
                client->set_io_timeout_ms(30000);
                ok = client->open_camera(cam_id, &err);
                client->set_io_timeout_ms(0);
            }
            if (!ok) {
                if (callback) AIBinder_decStrong(callback);
                LOGE("open_camera(%s) failed: %s", cam_id.c_str(), err.c_str());
                return write_service_error(out, map_host_error_to_status(err), err.c_str());
            }

            auto* sctx = new SessionContext();
            sctx->camera_id = cam_id;
            sctx->info = std::move(info);
            sctx->callback = callback;  // takes ownership of strong ref
            sctx->req_fmq_fd = create_fmq_backing_fd(4096);
            sctx->res_fmq_fd = create_fmq_backing_fd(4096);

            AIBinder* session_binder = AIBinder_new(g_session_class, sctx);
            if (!session_binder) {
                delete sctx;
                return write_service_error(out, kStatusInternalError, "failed to allocate session binder");
            }
            AParcel_writeInt32(out, EX_NONE);
            const binder_status_t st = AParcel_writeStrongBinder(out, session_binder);
            AIBinder_decStrong(session_binder);
            return st;
        }

        case TX_DEVICE_OPEN_INJECTION_SESSION:
            return write_service_error(out, kStatusOperationNotSupported, "injection session not supported");

        case TX_DEVICE_SET_TORCH_MODE: {
            bool enabled = false;
            if (AParcel_readBool(in, &enabled) != STATUS_OK) {
                return write_service_error(out, kStatusIllegalArgument, "missing enabled bool");
            }
            std::string err;
            if (!vine::camera::torch_set_mode(vine::camera::kDefaultTorchReqPath, enabled, &err)) {
                LOGE("torch_set_mode(%s, %d) failed: %s", cam_id.c_str(), enabled ? 1 : 0, err.c_str());
                return write_service_error(out, kStatusInternalError, err.c_str());
            }
            {
                std::lock_guard<std::mutex> lk(g_mu);
                g_torch_levels[cam_id] = enabled ? 1 : 0;
            }
            notify_torch_status(cam_id, enabled ? kTorchStatusAvailableOn : kTorchStatusAvailableOff);
            return AParcel_writeInt32(out, EX_NONE);
        }

        case TX_DEVICE_TURN_ON_TORCH_WITH_STRENGTH_LEVEL: {
            int32_t level = 0;
            if (AParcel_readInt32(in, &level) != STATUS_OK || level <= 0) {
                return write_service_error(out, kStatusIllegalArgument, "invalid torch strength level");
            }
            std::string err;
            if (!vine::camera::torch_set_strength(vine::camera::kDefaultTorchReqPath, level, &err)) {
                LOGE("torch_set_strength(%s, %d) failed: %s", cam_id.c_str(), level, err.c_str());
                return write_service_error(out, kStatusInternalError, err.c_str());
            }
            {
                std::lock_guard<std::mutex> lk(g_mu);
                g_torch_levels[cam_id] = level;
            }
            notify_torch_status(cam_id, kTorchStatusAvailableOn);
            return AParcel_writeInt32(out, EX_NONE);
        }

        case TX_DEVICE_GET_TORCH_STRENGTH_LEVEL: {
            int32_t level = 0;
            {
                std::lock_guard<std::mutex> lk(g_mu);
                auto it = g_torch_levels.find(cam_id);
                if (it != g_torch_levels.end()) level = it->second;
            }
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, level);
        }

        default:
            return STATUS_UNKNOWN_TRANSACTION;
    }
}

// ---------------------------------------------------------------------------
// ICameraProvider binder callbacks
// ---------------------------------------------------------------------------
void* on_provider_create(void* args) { return args; }
void on_provider_destroy(void*) {}

binder_status_t on_provider_transact(AIBinder*, transaction_code_t code,
                                     const AParcel* in, AParcel* out) {
    switch (code) {
        case TX_GET_INTERFACE_VERSION:
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, kInterfaceVersion);
        case TX_GET_INTERFACE_HASH:
            AParcel_writeInt32(out, EX_NONE);
            return write_string(out, kInterfaceHash);

        case TX_PROVIDER_SET_CALLBACK: {
            AIBinder* cb = nullptr;
            AParcel_readStrongBinder(in, &cb);
            if (cb && !associate_provider_callback(cb)) LOGW("provider callback has an unexpected class");
            {
                std::lock_guard<std::mutex> lk(g_mu);
                if (!g_provider_death_recipient) {
                    g_provider_death_recipient = AIBinder_DeathRecipient_new(on_provider_callback_died);
                }
                if (g_provider_callback) {
                    if (g_provider_death_recipient) {
                        AIBinder_unlinkToDeath(g_provider_callback, g_provider_death_recipient, nullptr);
                    }
                    AIBinder_decStrong(g_provider_callback);
                }
                g_provider_callback = cb;
                if (g_provider_callback && g_provider_death_recipient) {
                    AIBinder_linkToDeath(g_provider_callback, g_provider_death_recipient, nullptr);
                }
            }
            return AParcel_writeInt32(out, EX_NONE);
        }

        case TX_PROVIDER_GET_VENDOR_TAGS: {
            // vivo's OriginOS cameraserver looks these vendor tags up by name
            // via CameraMetadata::getTagFromName (Camera3Device::
            // initializeCommonLocked / RequestThread / VivoDevice). Missing
            // ones abort the client init ("get vendor_tag zoom_ratio failed" /
            // "Could not initialize client from HAL"). Advertise them all;
            // types are a best guess (INT32 unless zoom-related = FLOAT).
            struct VendorTagDef { const char* name; int32_t type; };
            static const VendorTagDef kVivoTags[] = {
                {"softLightFor3rdAPP", 1},         // INT32
                {"zoom_ratio", 2},                 // FLOAT
                {"engHFROisTest", 1},
                {"reprocessMode", 1},
                {"VivoLaserData", 1},
                {"aec_settled", 1},
                {"CameraType", 1},
                {"AecLux", 2},                     // FLOAT
                {"jpegdebugdata.size", 1},
            };
            constexpr int32_t kTagCount =
                static_cast<int32_t>(sizeof(kVivoTags) / sizeof(kVivoTags[0]));
            AParcel_writeInt32(out, EX_NONE);
            AParcel_writeInt32(out, 1);  // 1 VendorTagSection
            AParcel_writeInt32(out, 1);  // section present
            const int32_t sec_start = AParcel_getDataPosition(out);
            AParcel_writeInt32(out, 0);  // section size placeholder
            write_string(out, "vivo.control");
            AParcel_writeInt32(out, kTagCount);
            for (int32_t i = 0; i < kTagCount; ++i) {
                AParcel_writeInt32(out, 1);  // tag present
                const int32_t tag_start = AParcel_getDataPosition(out);
                AParcel_writeInt32(out, 0);  // tag size placeholder
                AParcel_writeInt32(out, 0x80000001 + i);  // tagId (vendor range)
                write_string(out, kVivoTags[i].name);
                AParcel_writeInt32(out, kVivoTags[i].type);
                const int32_t tag_end = AParcel_getDataPosition(out);
                AParcel_setDataPosition(out, tag_start);
                AParcel_writeInt32(out, tag_end - tag_start);
                AParcel_setDataPosition(out, tag_end);
            }
            const int32_t sec_end = AParcel_getDataPosition(out);
            AParcel_setDataPosition(out, sec_start);
            AParcel_writeInt32(out, sec_end - sec_start);
            AParcel_setDataPosition(out, sec_end);
            return STATUS_OK;
        }

        case TX_PROVIDER_GET_CAMERA_ID_LIST: {
            std::vector<std::string> ids;
            std::string err;
            if (!ensure_camera_list(&err)) {
                LOGW("VINE_CAM_LIST unavailable: %s", err.c_str());
            } else {
                std::lock_guard<std::mutex> lk(g_mu);
                for (const auto& c : g_cameras) {
                    ids.push_back(std::string(kDeviceNamePrefix) + c.camera_id);
                }
            }
            AParcel_writeInt32(out, EX_NONE);
            AParcel_writeInt32(out, static_cast<int32_t>(ids.size()));
            for (const auto& id : ids) {
                write_string(out, id);
            }
            return STATUS_OK;
        }

        case TX_PROVIDER_GET_CAMERA_DEVICE_INTERFACE: {
            std::string req_name;
            if (!read_string(in, req_name) || req_name.empty()) {
                return write_service_error(out, kStatusIllegalArgument, "empty cameraDeviceName");
            }
            const std::string cam_id = strip_device_prefix(req_name);
            auto* ctx = new DeviceContext{cam_id};
            AIBinder* dev_binder = AIBinder_new(g_device_class, ctx);
            if (!dev_binder) {
                delete ctx;
                return write_service_error(out, kStatusInternalError, "failed to allocate device binder");
            }
            AParcel_writeInt32(out, EX_NONE);
            const binder_status_t st = AParcel_writeStrongBinder(out, dev_binder);
            AIBinder_decStrong(dev_binder);
            return st;
        }

        case TX_PROVIDER_NOTIFY_DEVICE_STATE_CHANGE:
            return AParcel_writeInt32(out, EX_NONE);

        case TX_PROVIDER_GET_CONCURRENT_STREAMING_IDS:
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, 0);

        case TX_PROVIDER_IS_CONCURRENT_STREAM_SUPPORTED:
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeBool(out, false);

        default:
            return STATUS_UNKNOWN_TRANSACTION;
    }
}

}  // namespace

int main() {
    std::atexit(release_all_torches);
    std::signal(SIGTERM, on_signal);
    std::signal(SIGINT, on_signal);
    LOGI("starting %s (socket=%s, torch=%s)",
         kProviderInstance,
         vine::camera::VineCameraClient::kDefaultSocketPath,
         vine::camera::kDefaultTorchReqPath);

    g_session_class = AIBinder_Class_define(
        kSessionDescriptor, on_session_create, on_session_destroy, on_session_transact);
    g_device_class = AIBinder_Class_define(
        kDeviceDescriptor, on_device_create, on_device_destroy, on_device_transact);
    AIBinder_Class* provider_class = AIBinder_Class_define(
        kProviderDescriptor, on_provider_create, on_provider_destroy, on_provider_transact);

    if (!g_session_class || !g_device_class || !provider_class) {
        LOGE("AIBinder_Class_define failed");
        return 1;
    }

    AIBinder* binder = AIBinder_new(provider_class, nullptr);
    if (!binder) {
        LOGE("AIBinder_new failed");
        return 1;
    }

    const binder_exception_t ex = AServiceManager_addService(binder, kProviderInstance);
    if (ex != EX_NONE) {
        LOGE("AServiceManager_addService(%s) failed: %d", kProviderInstance, static_cast<int>(ex));
        return 1;
    }

    LOGI("registered %s", kProviderInstance);
    ABinderProcess_startThreadPool();
    ABinderProcess_joinThreadPool();
    return 0;
}
