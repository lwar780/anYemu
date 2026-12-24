// vendor.vine.graphics.allocator-service: AIDL IAllocator/default (V2)
// backed by our gralloc0 module (gralloc.vine.so / gralloc.default.so).
//
// ColorOS 17 libui's Gralloc4Allocator looks up
//   android.hardware.graphics.allocator.IAllocator/default
// (checked via AServiceManager_isDeclared, then AServiceManager_waitForService
// / getService) and calls allocate(descriptor, count=1).
//
// Runs inside the guest (Android 16/17 arm64) and links libbinder_ndk + liblog.

#include <aidl/android/hardware/graphics/allocator/AllocationError.h>
#include <aidl/android/hardware/graphics/allocator/AllocationResult.h>
#include <aidl/android/hardware/graphics/allocator/BnAllocator.h>
#include <aidl/android/hardware/graphics/allocator/BufferDescriptorInfo.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <android/log.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <memory>
#include <mutex>
#include <signal.h>
#include <string>
#include <unistd.h>
#include <vector>

#define LOG_TAG "VineAllocatorHal"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

using ::aidl::android::hardware::common::NativeHandle;
using ::aidl::android::hardware::graphics::allocator::AllocationError;
using ::aidl::android::hardware::graphics::allocator::AllocationResult;
using ::aidl::android::hardware::graphics::allocator::BnAllocator;
using ::aidl::android::hardware::graphics::allocator::BufferDescriptorInfo;
using ::aidl::android::hardware::graphics::allocator::IAllocator;
using ::aidl::android::hardware::graphics::common::PixelFormat;
using ::ndk::ScopedAStatus;
using ::ndk::ScopedFileDescriptor;

// Minimal hardware/hardware.h, hardware/gralloc.h, and cutils/native_handle.h
// definitions (the NDK does not ship these headers).
struct native_handle_t {
    int version;  // sizeof(native_handle_t)
    int numFds;
    int numInts;
    int data[0];
};
typedef const native_handle_t* buffer_handle_t;

struct hw_module_t;
struct hw_device_t;

struct hw_module_methods_t {
    int (*open)(const hw_module_t* module, const char* id, hw_device_t** device);
};

struct hw_module_t {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char* id;
    const char* name;
    const char* author;
    hw_module_methods_t* methods;
    void* dso;
    uint32_t reserved[32 - 7];
};

struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    hw_module_t* module;
    uint64_t reserved[12];
    int (*close)(hw_device_t* device);
};

struct alloc_device_t {
    hw_device_t common;
    int (*alloc)(alloc_device_t* dev, int w, int h, int format, int usage,
                 buffer_handle_t* handle, int* stride);
    int (*free)(alloc_device_t* dev, buffer_handle_t handle);
    void (*dump)(alloc_device_t* dev, char* buff, int buff_len);
    void* reserved_proc[7];
};

constexpr const char* kGrallocGpu0 = "gpu0";

// Minimal HIDL ABI layouts matching AOSP libhidlbase on arm64-v8a.
struct HidlVecU8 {
    const uint8_t* mBuffer;
    uint32_t mSize;
    bool mOwnsBuffer;
    uint8_t mPad[3];
};
static_assert(sizeof(HidlVecU8) == 16, "hidl_vec ABI mismatch");

struct HidlString {
    const char* mBuffer;
    uint32_t mSize;
    bool mOwnsBuffer;
    uint8_t mPad[3];
};
static_assert(sizeof(HidlString) == 16, "hidl_string ABI mismatch");

struct HidlBufferDescriptorInfo {
    HidlString name;
    uint32_t width;
    uint32_t height;
    uint32_t layerCount;
    int32_t format;
    uint64_t usage;
    uint64_t reservedSize;
};
static_assert(sizeof(HidlBufferDescriptorInfo) == 48,
              "IMapper@4.0::BufferDescriptorInfo ABI mismatch");

using DecodeDescFn = int32_t (*)(const HidlVecU8&, HidlBufferDescriptorInfo*);
using HidlStringDtorFn = void (*)(HidlString*);
using HwGetModuleFn = int (*)(const char*, const hw_module_t**);

bool load_gralloc_alloc_device(alloc_device_t** out_dev) {
    const hw_module_t* mod = nullptr;

    if (void* libhw = dlopen("libhardware.so", RTLD_NOW | RTLD_GLOBAL)) {
        auto fn = reinterpret_cast<HwGetModuleFn>(dlsym(libhw, "hw_get_module"));
        if (fn && fn("gralloc", &mod) == 0 && mod) {
            ALOGI("loaded gralloc via hw_get_module: id=%s name=%s",
                  mod->id ? mod->id : "?", mod->name ? mod->name : "?");
        } else {
            ALOGW("hw_get_module(\"gralloc\") failed, trying direct dlopen");
            mod = nullptr;
        }
    }

    if (!mod) {
        const char* candidates[] = {
            "/vendor/lib64/hw/gralloc.vine.so",
            "/vendor/lib64/hw/gralloc.default.so",
        };
        for (const char* path : candidates) {
            void* dso = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
            if (!dso) {
                ALOGW("dlopen %s failed: %s", path, dlerror());
                continue;
            }
            mod = reinterpret_cast<const hw_module_t*>(dlsym(dso, "HMI"));
            if (mod) {
                ALOGI("loaded gralloc via %s: name=%s", path, mod->name ? mod->name : "?");
                break;
            }
        }
    }

    if (!mod || !mod->methods || !mod->methods->open) {
        ALOGE("no usable gralloc module found");
        return false;
    }

    hw_device_t* hw_dev = nullptr;
    int rc = mod->methods->open(mod, kGrallocGpu0, &hw_dev);
    if (rc != 0 || !hw_dev) {
        ALOGE("gralloc open(\"%s\") failed: %d", kGrallocGpu0, rc);
        return false;
    }
    auto* alloc_dev = reinterpret_cast<alloc_device_t*>(hw_dev);
    if (!alloc_dev->alloc || !alloc_dev->free) {
        ALOGE("gralloc alloc_device_t missing alloc/free");
        return false;
    }
    *out_dev = alloc_dev;
    return true;
}

DecodeDescFn load_decode_desc_fn(HidlStringDtorFn* out_dtor) {
    *out_dtor = nullptr;
    if (void* hidl = dlopen("libhidlbase.so", RTLD_NOW | RTLD_GLOBAL)) {
        *out_dtor = reinterpret_cast<HidlStringDtorFn>(
            dlsym(hidl, "_ZN7android8hardware11hidl_stringD1Ev"));
    }
    void* dso = dlopen("libgralloctypes.so", RTLD_NOW | RTLD_GLOBAL);
    if (!dso) {
        ALOGE("dlopen libgralloctypes.so failed: %s", dlerror());
        return nullptr;
    }
    static constexpr const char* kSym =
        "_ZN7android8gralloc426decodeBufferDescriptorInfoERKNS_8hardware8hidl_vecIhEE"
        "PNS1_8graphics6mapper4V4_07IMapper20BufferDescriptorInfoE";
    auto fn = reinterpret_cast<DecodeDescFn>(dlsym(dso, kSym));
    if (!fn) {
        ALOGE("dlsym %s failed", kSym);
    }
    return fn;
}

ScopedAStatus service_error(AllocationError err) {
    return ScopedAStatus::fromServiceSpecificError(static_cast<int32_t>(err));
}

class VineAllocator final : public BnAllocator {
public:
    VineAllocator(alloc_device_t* alloc_dev, DecodeDescFn decode_fn, HidlStringDtorFn str_dtor)
        : mAllocDev(alloc_dev), mDecodeDesc(decode_fn), mHidlStringDtor(str_dtor) {}

    ScopedAStatus allocate(const std::vector<uint8_t>& descriptor, int32_t count,
                           AllocationResult* _aidl_return) override {
        if (!_aidl_return) {
            return service_error(AllocationError::BAD_DESCRIPTOR);
        }
        *_aidl_return = AllocationResult{};
        if (!mDecodeDesc || descriptor.empty()) {
            return service_error(AllocationError::BAD_DESCRIPTOR);
        }
        HidlVecU8 in{};
        in.mBuffer = descriptor.data();
        in.mSize = static_cast<uint32_t>(descriptor.size());
        in.mOwnsBuffer = false;

        HidlBufferDescriptorInfo info{};
        int32_t rc = mDecodeDesc(in, &info);
        if (rc != 0) {
            ALOGE("decodeBufferDescriptorInfo failed: %d (size=%zu)", rc, descriptor.size());
            if (mHidlStringDtor) mHidlStringDtor(&info.name);
            return service_error(AllocationError::BAD_DESCRIPTOR);
        }
        const uint32_t w = info.width;
        const uint32_t h = info.height;
        const uint32_t layers = info.layerCount;
        const int32_t fmt = info.format;
        const uint64_t usage = info.usage;
        if (mHidlStringDtor) mHidlStringDtor(&info.name);

        return doAllocate(w, h, layers, fmt, usage, count, _aidl_return);
    }

    ScopedAStatus allocate2(const BufferDescriptorInfo& descriptor, int32_t count,
                            AllocationResult* _aidl_return) override {
        if (!_aidl_return) {
            return service_error(AllocationError::BAD_DESCRIPTOR);
        }
        *_aidl_return = AllocationResult{};
        if (descriptor.width <= 0 || descriptor.height <= 0 || descriptor.layerCount <= 0) {
            return service_error(AllocationError::BAD_DESCRIPTOR);
        }
        return doAllocate(static_cast<uint32_t>(descriptor.width),
                          static_cast<uint32_t>(descriptor.height),
                          static_cast<uint32_t>(descriptor.layerCount),
                          static_cast<int32_t>(descriptor.format),
                          static_cast<uint64_t>(descriptor.usage),
                          count, _aidl_return);
    }

    ScopedAStatus isSupported(const BufferDescriptorInfo& descriptor,
                              bool* _aidl_return) override {
        if (!_aidl_return) return ScopedAStatus::ok();
        *_aidl_return = descriptor.width > 0 && descriptor.height > 0 &&
                        descriptor.layerCount >= 1 &&
                        descriptor.format != PixelFormat::UNSPECIFIED;
        return ScopedAStatus::ok();
    }

    ScopedAStatus getIMapperLibrarySuffix(std::string* _aidl_return) override {
        if (_aidl_return) _aidl_return->clear();
        // We pair with HIDL android.hardware.graphics.mapper@4.0, not AIMapper V5.
        return ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
    }

private:
    ScopedAStatus doAllocate(uint32_t width, uint32_t height, uint32_t layerCount,
                             int32_t format, uint64_t usage, int32_t count,
                             AllocationResult* out) {
        if (width == 0 || height == 0 || layerCount == 0 || count <= 0) {
            ALOGE("invalid allocate request: %ux%u layers=%u fmt=%d usage=0x%llx count=%d",
                  width, height, layerCount, format,
                  static_cast<unsigned long long>(usage), count);
            return service_error(AllocationError::BAD_DESCRIPTOR);
        }

        std::lock_guard<std::mutex> lock(mAllocMu);
        out->buffers.reserve(static_cast<size_t>(count));
        int32_t stride = 0;

        for (int32_t i = 0; i < count; ++i) {
            buffer_handle_t handle = nullptr;
            int s = 0;
            int rc = mAllocDev->alloc(mAllocDev,
                                      static_cast<int>(width),
                                      static_cast<int>(height),
                                      format,
                                      static_cast<int>(usage & 0xffffffffu),
                                      &handle, &s);
            if (rc != 0 || !handle) {
                ALOGE("gralloc alloc failed: %d (%ux%u fmt=%d usage=0x%llx)",
                      rc, width, height, format, static_cast<unsigned long long>(usage));
                out->buffers.clear();
                out->stride = 0;
                return service_error(AllocationError::NO_RESOURCES);
            }
            if (handle->version != static_cast<int>(sizeof(native_handle_t)) ||
                handle->numFds < 0 || handle->numInts < 0) {
                ALOGE("gralloc returned invalid handle: ver=%d fds=%d ints=%d",
                      handle->version, handle->numFds, handle->numInts);
                mAllocDev->free(mAllocDev, handle);
                out->buffers.clear();
                out->stride = 0;
                return service_error(AllocationError::NO_RESOURCES);
            }

            NativeHandle nh;
            nh.fds.reserve(static_cast<size_t>(handle->numFds));
            for (int j = 0; j < handle->numFds; ++j) {
                int duped = dup(handle->data[j]);
                if (duped < 0) {
                    ALOGE("dup(fd=%d) failed: %s", handle->data[j], strerror(errno));
                    mAllocDev->free(mAllocDev, handle);
                    out->buffers.clear();
                    out->stride = 0;
                    return service_error(AllocationError::NO_RESOURCES);
                }
                nh.fds.emplace_back(ScopedFileDescriptor(duped));
            }
            nh.ints.assign(handle->data + handle->numFds,
                           handle->data + handle->numFds + handle->numInts);

            mAllocDev->free(mAllocDev, handle);
            out->buffers.push_back(std::move(nh));
            if (i == 0) {
                stride = static_cast<int32_t>(s);
            }
        }
        out->stride = stride;
        return ScopedAStatus::ok();
    }

    alloc_device_t* mAllocDev;
    DecodeDescFn mDecodeDesc;
    HidlStringDtorFn mHidlStringDtor;
    std::mutex mAllocMu;
};

}  // namespace

int main() {
    signal(SIGPIPE, SIG_IGN);

    alloc_device_t* alloc_dev = nullptr;
    if (!load_gralloc_alloc_device(&alloc_dev)) {
        return 1;
    }

    HidlStringDtorFn str_dtor = nullptr;
    DecodeDescFn decode_fn = load_decode_desc_fn(&str_dtor);
    if (!decode_fn) {
        ALOGW("decodeBufferDescriptorInfo unavailable; allocate() will fail, allocate2() still works");
    }

    ABinderProcess_setThreadPoolMaxThreadCount(4);
    auto allocator = ::ndk::SharedRefBase::make<VineAllocator>(alloc_dev, decode_fn, str_dtor);
    const std::string instance = std::string(IAllocator::descriptor) + "/default";
    binder_status_t status =
        ::AServiceManager_addService(allocator->asBinder().get(), instance.c_str());
    if (status != STATUS_OK) {
        ALOGE("AServiceManager_addService(%s) failed: %d", instance.c_str(), status);
        return 1;
    }
    ALOGI("registered %s, joining threadpool", instance.c_str());
    ABinderProcess_joinThreadPool();
    return 0;
}
