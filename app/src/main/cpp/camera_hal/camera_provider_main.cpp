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
#include <cstdint>
#include <cstdlib>
#include <cstring>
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
    return err.rfind("CAMERA_DISCONNECTED:", 0) == 0 ||
           err.rfind("CAMERA_DISABLED:", 0) == 0 ||
           err.rfind("CAMERA_IN_USE:", 0) == 0 ||
           err.rfind("PERMISSION_DENIED:", 0) == 0;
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
    vine::camera::SharedFdList fds;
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

// Copies a host CapturedFrame (memfd) into a guest output gralloc buffer fd.
bool fill_output_buffer(const vine::camera::CapturedFrame& frame,
                        const ConfiguredStream& stream,
                        const vine::camera::SharedFdList& dst_fds,
                        std::string* err) {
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
        ok = vine::camera::copy_jpeg_blob(src_bytes, src_size, dst_bytes, dst_size, err);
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
        ok = vine::camera::copy_yuv420_to_rgba8888(src_bytes, src_size, frame.planes,
                                                   frame.width, frame.height,
                                                   dst_bytes, dst_size, row_stride, err);
    } else {
        // Format 0x23 (YUV_420_888): single helper for destination plane layout.
        vine::camera::OutputPlaneDesc dst_planes[3]{};
        if (vine::camera::compute_yuv420_dst_planes(
                dst_bytes, dst_size, stream.width, stream.height, dst_planes, err)) {
            ok = vine::camera::copy_yuv420_frame(src_bytes, src_size, frame.planes,
                                                 frame.width, frame.height, dst_planes, err);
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
                return write_service_error(out, kStatusIllegalArgument, "null StreamConfiguration");
            }
            int32_t cfg_size = 0;
            AParcel_readInt32(in, &cfg_size);
            int32_t num_streams = 0;
            if (AParcel_readInt32(in, &num_streams) != STATUS_OK || num_streams <= 0) {
                return write_service_error(out, kStatusIllegalArgument, "empty stream list");
            }

            std::vector<ConfiguredStream> parsed;
            parsed.reserve(static_cast<size_t>(num_streams));
            for (int32_t i = 0; i < num_streams; ++i) {
                int32_t sn = 0;
                AParcel_readInt32(in, &sn);
                if (sn == 0) continue;
                const int32_t s_start = AParcel_getDataPosition(in);
                int32_t s_size = 0;
                AParcel_readInt32(in, &s_size);

                ConfiguredStream cs;
                AParcel_readInt32(in, &cs.id);
                int32_t stream_type = 0;
                AParcel_readInt32(in, &stream_type);
                AParcel_readInt32(in, &cs.width);
                AParcel_readInt32(in, &cs.height);
                AParcel_readInt32(in, &cs.format);
                AParcel_readInt64(in, &cs.usage);
                AParcel_readInt32(in, &cs.data_space);
                if (s_size >= 4) {
                    AParcel_setDataPosition(in, s_start + s_size);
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
            req_cfg.fps = 30;
            if (ctx->info.fps_ranges.size() >= 2) {
                req_cfg.fps = ctx->info.fps_ranges[1];
            }

            vine::camera::StreamConfig actual_cfg;
            std::string cfg_err;
            bool ok = false;
            {
                auto client = get_or_create_client();
                ok = client->configure_stream(req_cfg, &actual_cfg, &cfg_err);
            }
            if (!ok) {
                LOGE("configure_stream failed: %s", cfg_err.c_str());
                return write_service_error(out, map_host_error_to_status(cfg_err), cfg_err.c_str());
            }

            {
                std::lock_guard<std::mutex> slk(ctx->session_mu);
                ctx->streams = parsed;
                ctx->active_cfg = actual_cfg;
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
                        if (nfds > 0 && nfds <= 64) {
                            vine::camera::SharedFdList new_fds;
                            new_fds.reserve(static_cast<size_t>(nfds));
                            for (int32_t f = 0; f < nfds; ++f) {
                                int pfd = -1;
                                if (AParcel_readParcelFileDescriptor(in, &pfd) == STATUS_OK && pfd >= 0) {
                                    new_fds.push_back(vine::camera::make_shared_fd(pfd));
                                }
                            }
                            if (!new_fds.empty()) {
                                std::lock_guard<std::mutex> slk(ctx->session_mu);
                                ctx->buffer_cache.put(ref.stream_id, ref.buffer_id, new_fds);
                                ref.fds = std::move(new_fds);
                            }
                        }
                        if (h_size >= 4) AParcel_setDataPosition(in, h_start + h_size);
                    }
                    if (ref.fds.empty() && ref.buffer_id != 0) {
                        std::lock_guard<std::mutex> slk(ctx->session_mu);
                        ref.fds = ctx->buffer_cache.get(ref.stream_id, ref.buffer_id);
                    }
                    if (b_size >= 4) AParcel_setDataPosition(in, b_start + b_size);
                    bufs.push_back(ref);
                }

                if (r_size >= 4) AParcel_setDataPosition(in, r_start + r_size);

                // Extract control overrides from request metadata
                vine::camera::CaptureRequest cap_req;
                std::string active_format;
                {
                    std::lock_guard<std::mutex> slk(ctx->session_mu);
                    active_format = ctx->active_cfg.format;
                }
                cap_req.template_name =
                    (active_format == "JPEG" || active_format == "RAW_SENSOR")
                        ? "still"
                        : "preview";
                cap_req.repeating = (cap_req.template_name == "preview");
                if (!settings_blob.empty()) {
                    vine::camera::extract_request_controls(
                        settings_blob.data(), settings_blob.size(), cap_req);
                }

                vine::camera::CapturedFrame frame;
                std::string cap_err;
                bool cap_ok = false;
                if (!ctx->flushed.load()) {
                    auto client = get_or_create_client();
                    cap_ok = client->capture_one(cap_req, frame, &cap_err);
                } else {
                    cap_err = "session flushed";
                }

                if (!cap_ok) {
                    LOGW("capture_one frame=%d failed: %s", frame_number, cap_err.c_str());
                    for (auto& b : bufs) {
                        b.status = kBufferStatusError;
                        b.fds.clear();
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

                send_shutter_notify(cb, frame_number, frame.timestamp_ns);

                for (auto& b : bufs) {
                    ConfiguredStream matched;
                    matched.width = frame.width;
                    matched.height = frame.height;
                    matched.format = kHalFmtYuv420_888;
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
                    if (!b.fds.empty() && !fill_output_buffer(frame, matched, b.fds, &copy_err)) {
                        LOGW("fill_output_buffer frame=%d stream=%d failed: %s",
                             frame_number, b.stream_id, copy_err.c_str());
                        b.status = kBufferStatusError;
                        send_error_notify(cb, frame_number, b.stream_id, kErrorBuffer);
                    }
                    b.fds.clear();  // release capture's shared ref; cache keeps its own

                const auto res_meta = vine::camera::build_capture_result_metadata(frame, cap_req, ctx->info);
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
                ok = client->open_camera(cam_id, &err);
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

        case TX_PROVIDER_GET_VENDOR_TAGS:
            AParcel_writeInt32(out, EX_NONE);
            return AParcel_writeInt32(out, 0);  // empty VendorTagSection[]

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
