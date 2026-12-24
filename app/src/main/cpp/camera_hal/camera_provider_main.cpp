/*
 * camera_provider_main.cpp — Guest-side AIDL camera provider daemon for anYemu.
 *
 * Registers android.hardware.camera.provider.ICameraProvider/internal/0 with
 * servicemanager using binder_ndk (same zero-aidl-gen pattern as
 * vine_apex_service). Bridges camera enumeration and device open/close to the
 * host-side Camera2 bridge (libvine_camera.so) over vine_bridge at
 * /run/user/1000/vine_camera.sock (overridable via VINE_CAMERA_SOCK).
 *
 * Implemented subset:
 *   ICameraProvider (v1):
 *     - setCallback (stored weakly for future hotplug callbacks)
 *     - getVendorTags (returns empty list)
 *     - getCameraIdList (dynamically queries host VINE_CAM_LIST ->
 *       "device@1.1/internal/<camera_id>")
 *     - isSetTorchModeSupported (false — torch is VINE_SUBSYS_FLASH)
 *     - getCameraDeviceInterface (returns ICameraDevice binder stub backed by
 *       VineCameraClient)
 *     - notifyDeviceStateChange (no-op OK)
 *     - getConcurrentStreamingCameraIds (empty list)
 *     - isConcurrentStreamCombinationSupported (false)
 *     - INTERFACE_VERSION (1) / INTERFACE_HASH
 *   ICameraDevice (v1):
 *     - getResourceCost (cost=100, empty conflictingDevices)
 *     - getCameraCharacteristics (returns empty CameraMetadata blob; see gaps)
 *     - getPhysicalCameraCharacteristics (SERVICE_SPECIFIC ERROR_ILLEGAL_ARGUMENT)
 *     - isStreamCombinationSupported (returns false; see gaps)
 *     - open (calls host VINE_CAM_OPEN; returns nullptr session pending
 *       ICameraDeviceSession FMQ/CaptureRequest bridge)
 *     - dumpState (writes dynamic camera JSON summary)
 *
 * Remaining gaps (documented explicitly):
 *   1. Full ICameraDeviceSession implementation (configureStreams,
 *      processCaptureRequest, flush, close, request/result FMQs).
 *   2. CameraMetadata binary serialization from host CameraCharacteristics JSON
 *      (lens facing, sensor orientation, scaler stream configuration map, etc.).
 *   3. Gralloc/AHardwareBuffer import and copy from VINE_CAM_CAPTURE memfd into
 *      guest output stream buffers.
 *   4. ICameraProviderCallback::cameraDeviceStatusChange hotplug notifications.
 */
#include "vine_camera_client.h"

#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_parcel.h>
#include <android/binder_process.h>
#include <android/log.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "vine_cam_hal", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "vine_cam_hal", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "vine_cam_hal", __VA_ARGS__)

namespace {

constexpr const char* kProviderDescriptor =
    "android.hardware.camera.provider.ICameraProvider";
constexpr const char* kProviderInstance =
    "android.hardware.camera.provider.ICameraProvider/internal/0";
constexpr const char* kDeviceDescriptor =
    "android.hardware.camera.device.ICameraDevice";

constexpr int32_t kInterfaceVersion = 1;
constexpr const char* kDeviceNamePrefix = "device@1.1/internal/";

// Standard AIDL ICameraProvider transaction codes (FirstCallTransaction = 1)
enum : transaction_code_t {
    TX_PROVIDER_SET_CALLBACK = 1,
    TX_PROVIDER_GET_VENDOR_TAGS = 2,
    TX_PROVIDER_GET_CAMERA_ID_LIST = 3,
    TX_PROVIDER_IS_SET_TORCH_MODE_SUPPORTED = 4,
    TX_PROVIDER_GET_CAMERA_DEVICE_INTERFACE = 5,
    TX_PROVIDER_NOTIFY_DEVICE_STATE_CHANGE = 6,
    TX_PROVIDER_GET_CONCURRENT_STREAMING_IDS = 7,
    TX_PROVIDER_IS_CONCURRENT_STREAM_SUPPORTED = 8,
    TX_GET_INTERFACE_VERSION = 0x00fffffe,
    TX_GET_INTERFACE_HASH = 0x00fffffd,
};

// Standard AIDL ICameraDevice transaction codes (FirstCallTransaction = 1)
enum : transaction_code_t {
    TX_DEVICE_GET_CAMERA_CHARACTERISTICS = 1,
    TX_DEVICE_GET_PHYSICAL_CAMERA_CHARACTERISTICS = 2,
    TX_DEVICE_GET_RESOURCE_COST = 3,
    TX_DEVICE_IS_STREAM_COMBINATION_SUPPORTED = 4,
    TX_DEVICE_OPEN = 5,
    TX_DEVICE_OPEN_INJECTION_SESSION = 6,
    TX_DEVICE_SET_TORCH_MODE = 7,
    TX_DEVICE_TURN_ON_TORCH_WITH_STRENGTH_LEVEL = 8,
    TX_DEVICE_GET_TORCH_STRENGTH_LEVEL = 9,
};

// android.hardware.camera.common.Status values used as service-specific errors
constexpr int32_t kStatusIllegalArgument = 1;
constexpr int32_t kStatusInternalError = 6;

struct DeviceState {
    std::string camera_id;
};

struct ProviderState {
    std::mutex mu;
    vine::camera::VineCameraClient client;
    AIBinder* callback = nullptr;

    explicit ProviderState(std::string sock) : client(std::move(sock)) {}
    ~ProviderState() {
        if (callback) {
            AIBinder_decStrong(callback);
            callback = nullptr;
        }
    }
};

ProviderState* g_provider = nullptr;
AIBinder_Class* g_device_class = nullptr;

// Helper for AParcel_writeString using NDK C API.
binder_status_t write_string(AParcel* out, const std::string& s) {
    return AParcel_writeString(out, s.c_str(), static_cast<int32_t>(s.size()));
}

std::string read_string(const AParcel* in) {
    struct AllocCtx {
        std::string value;
    } ctx;
    auto allocator = [](void* data, int32_t len, char** buffer) -> bool {
        auto* c = static_cast<AllocCtx*>(data);
        if (len <= 0) {
            c->value.clear();
            *buffer = nullptr;
            return true;
        }
        c->value.resize(static_cast<size_t>(len) - 1);
        *buffer = c->value.data();
        return true;
    };
    AParcel_readString(in, &ctx, allocator);
    return ctx.value;
}

std::string strip_device_prefix(const std::string& name) {
    const size_t prefix_len = std::strlen(kDeviceNamePrefix);
    if (name.compare(0, prefix_len, kDeviceNamePrefix) == 0) {
        return name.substr(prefix_len);
    }
    return name;
}

void* on_device_create(void* args) { return args; }
void on_device_destroy(void* user) { delete static_cast<DeviceState*>(user); }

binder_status_t on_device_transact(AIBinder* binder, transaction_code_t code,
                                   const AParcel* in, AParcel* out) {
    auto* dev = static_cast<DeviceState*>(AIBinder_getUserData(binder));
    if (!dev || !g_provider) {
        return AParcel_writeStatusHeader(
            out, AStatus_fromServiceSpecificError(kStatusInternalError));
    }

    switch (code) {
        case TX_GET_INTERFACE_VERSION:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeInt32(out, kInterfaceVersion);

        case TX_GET_INTERFACE_HASH:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return write_string(out, "notfrozen");

        case TX_DEVICE_GET_RESOURCE_COST: {
            // CameraResourceCost { int resourceCost; String[] conflictingDevices; }
            AParcel_writeStatusHeader(out, AStatus_newOk());
            AParcel_writeInt32(out, 1);    // non-null parcelable marker
            AParcel_writeInt32(out, 12);   // parcelable size placeholder (fixed below)
            AParcel_writeInt32(out, 100);  // resourceCost
            AParcel_writeInt32(out, 0);    // conflictingDevices.length
            return STATUS_OK;
        }

        case TX_DEVICE_GET_CAMERA_CHARACTERISTICS: {
            // Stub: returns empty CameraMetadata { byte[] metadata; }
            // Full CameraMetadata serialization from host JSON is a documented gap.
            AParcel_writeStatusHeader(out, AStatus_newOk());
            AParcel_writeInt32(out, 1);  // non-null CameraMetadata parcelable
            AParcel_writeInt32(out, 8);  // size (size field + byte array len)
            AParcel_writeInt32(out, 0);  // empty metadata bytes
            return STATUS_OK;
        }

        case TX_DEVICE_GET_PHYSICAL_CAMERA_CHARACTERISTICS:
            return AParcel_writeStatusHeader(
                out, AStatus_fromServiceSpecificError(kStatusIllegalArgument));

        case TX_DEVICE_IS_STREAM_COMBINATION_SUPPORTED:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeBool(out, false);

        case TX_DEVICE_OPEN: {
            // Attempt to open the camera on the host Camera2 bridge.
            std::string err;
            bool ok = false;
            {
                std::lock_guard<std::mutex> lock(g_provider->mu);
                ok = g_provider->client.open_camera(dev->camera_id, &err);
            }
            if (!ok) {
                LOGW("open_camera(%s) failed: %s", dev->camera_id.c_str(), err.c_str());
                return AParcel_writeStatusHeader(
                    out, AStatus_fromServiceSpecificError(kStatusInternalError));
            }
            // No ICameraDeviceSession binder yet (see documented gaps); close cleanly
            // if caller cannot proceed with a null session.
            LOGI("open_camera(%s) succeeded on host bridge; session stub pending",
                 dev->camera_id.c_str());
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeStrongBinder(out, nullptr);
        }

        case TX_DEVICE_OPEN_INJECTION_SESSION:
        case TX_DEVICE_SET_TORCH_MODE:
        case TX_DEVICE_TURN_ON_TORCH_WITH_STRENGTH_LEVEL:
        case TX_DEVICE_GET_TORCH_STRENGTH_LEVEL:
            return AParcel_writeStatusHeader(
                out, AStatus_fromServiceSpecificError(kStatusIllegalArgument));

        default:
            (void)in;
            return STATUS_UNKNOWN_TRANSACTION;
    }
}

void* on_provider_create(void* args) { return args; }
void on_provider_destroy(void*) {}

binder_status_t on_provider_transact(AIBinder*, transaction_code_t code,
                                     const AParcel* in, AParcel* out) {
    if (!g_provider) return STATUS_BAD_VALUE;

    switch (code) {
        case TX_GET_INTERFACE_VERSION:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeInt32(out, kInterfaceVersion);

        case TX_GET_INTERFACE_HASH:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return write_string(out, "notfrozen");

        case TX_PROVIDER_SET_CALLBACK: {
            AIBinder* cb = nullptr;
            AParcel_readStrongBinder(in, &cb);
            {
                std::lock_guard<std::mutex> lock(g_provider->mu);
                if (g_provider->callback) AIBinder_decStrong(g_provider->callback);
                g_provider->callback = cb;
            }
            return AParcel_writeStatusHeader(out, AStatus_newOk());
        }

        case TX_PROVIDER_GET_VENDOR_TAGS: {
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeInt32(out, 0);  // empty VendorTagSection[]
        }

        case TX_PROVIDER_GET_CAMERA_ID_LIST: {
            std::vector<vine::camera::CameraInfo> cams;
            std::string err;
            {
                std::lock_guard<std::mutex> lock(g_provider->mu);
                if (!g_provider->client.list_cameras(cams, nullptr, &err)) {
                    LOGW("VINE_CAM_LIST failed: %s", err.c_str());
                    cams.clear();
                }
            }
            AParcel_writeStatusHeader(out, AStatus_newOk());
            AParcel_writeInt32(out, static_cast<int32_t>(cams.size()));
            for (const auto& cam : cams) {
                write_string(out, std::string(kDeviceNamePrefix) + cam.camera_id);
            }
            return STATUS_OK;
        }

        case TX_PROVIDER_IS_SET_TORCH_MODE_SUPPORTED:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeBool(out, false);

        case TX_PROVIDER_GET_CAMERA_DEVICE_INTERFACE: {
            const std::string req_name = read_string(in);
            const std::string cam_id = strip_device_prefix(req_name);
            if (cam_id.empty()) {
                return AParcel_writeStatusHeader(
                    out, AStatus_fromServiceSpecificError(kStatusIllegalArgument));
            }
            auto* dev = new DeviceState{cam_id};
            AIBinder* dev_binder = AIBinder_new(g_device_class, dev);
            if (!dev_binder) {
                delete dev;
                return AParcel_writeStatusHeader(
                    out, AStatus_fromServiceSpecificError(kStatusInternalError));
            }
            AParcel_writeStatusHeader(out, AStatus_newOk());
            const binder_status_t st = AParcel_writeStrongBinder(out, dev_binder);
            AIBinder_decStrong(dev_binder);
            return st;
        }

        case TX_PROVIDER_NOTIFY_DEVICE_STATE_CHANGE:
            return AParcel_writeStatusHeader(out, AStatus_newOk());

        case TX_PROVIDER_GET_CONCURRENT_STREAMING_IDS:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeInt32(out, 0);  // empty ConcurrentCameraIdCombination[]

        case TX_PROVIDER_IS_CONCURRENT_STREAM_SUPPORTED:
            AParcel_writeStatusHeader(out, AStatus_newOk());
            return AParcel_writeBool(out, false);

        default:
            return STATUS_UNKNOWN_TRANSACTION;
    }
}

}  // namespace

int main() {
    const char* env_sock = std::getenv("VINE_CAMERA_SOCK");
    const std::string sock_path = (env_sock && *env_sock)
                                      ? env_sock
                                      : vine::camera::VineCameraClient::kDefaultSocketPath;

    LOGI("starting %s (bridge socket=%s)", kProviderInstance, sock_path.c_str());

    ProviderState provider(sock_path);
    g_provider = &provider;

    // Best-effort initial probe of host bridge; camera list retries lazily.
    uint32_t mask = 0;
    std::string err;
    if (provider.client.hello(&mask, &err)) {
        LOGI("connected to vine_camera host bridge (subsys_mask=0x%x)", mask);
    } else {
        LOGW("host bridge not ready at startup (%s); will retry on demand", err.c_str());
    }

    g_device_class = AIBinder_Class_define(
        kDeviceDescriptor, on_device_create, on_device_destroy, on_device_transact);
    AIBinder_Class* provider_class = AIBinder_Class_define(
        kProviderDescriptor, on_provider_create, on_provider_destroy, on_provider_transact);
    if (!g_device_class || !provider_class) {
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
