/* Minimal android.hardware.graphics.mapper@4.0 passthrough HAL shim.
 *
 * ColorOS 17 SurfaceFlinger (libui) requires gralloc4 IMapper@4.0. The
 * guest's vendor mapper4 impl (mapper4_minigbm.so) returns nullptr from
 * HIDL_FETCH_IMapper when ro.hardware.gralloc != "minigbm". This shim
 * exports HIDL_FETCH_IMapper unconditionally and bridges IMapper@4.0 onto
 * our gralloc0 module (gralloc.vine.so / gralloc.default.so via HMI).
 *
 * Because the NDK does not ship HIDL generated headers, the minimal ABI
 * declarations below match android.hardware.graphics.mapper@4.0.so,
 * libhidlbase.so, and libutils.so as verified against mapper4_minigbm.so:
 *   - IBase : virtual public RefBase (isRemote first, 10 IBase methods, ~IBase)
 *   - IMapper : public IBase (17 IMapper@4.0 methods in .hal order)
 *   - Return<T> = Status(32) + bool mCheckedStatus(1) + pad/T (sret via x8)
 *   - hidl_vec<T> = { T* mBuffer; uint32_t mSize; bool mOwnsBuffer; } (16 B)
 *   - hidl_string = { const char* mBuffer; uint32_t mSize; bool mOwnsBuffer; } (16 B)
 *   - hidl_handle = { const native_handle_t* mHandle; bool mOwnsHandle; } (16 B)
 */

#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <unordered_map>

#define LOG_TAG "VineMapper4"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

/* --- Minimal hardware/hardware.h + hardware/gralloc.h (NDK lacks these) --- */

extern "C" {

typedef struct native_handle {
    int version;
    int numFds;
    int numInts;
    int data[1];
} native_handle_t;

typedef const native_handle_t* buffer_handle_t;

native_handle_t* native_handle_clone(const native_handle_t* handle);
int native_handle_close(const native_handle_t* handle);
int native_handle_delete(native_handle_t* handle);

struct hw_module_t;
struct hw_device_t;

typedef struct hw_module_methods_t {
    int (*open)(const struct hw_module_t*, const char* id, struct hw_device_t** device);
} hw_module_methods_t;

typedef struct hw_module_t {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char* id;
    const char* name;
    const char* author;
    hw_module_methods_t* methods;
    void* dso;
    uint64_t reserved[32 - 7];
} hw_module_t;

typedef struct hw_device_t {
    uint32_t tag;
    uint32_t version;
    struct hw_module_t* module;
    uint64_t reserved[12];
    int (*close)(struct hw_device_t* device);
} hw_device_t;

typedef struct gralloc_module_t {
    hw_module_t common;
    int (*registerBuffer)(const struct gralloc_module_t*, buffer_handle_t);
    int (*unregisterBuffer)(const struct gralloc_module_t*, buffer_handle_t);
    int (*lock)(const struct gralloc_module_t*, buffer_handle_t, int, int, int, int, int, void**);
    int (*unlock)(const struct gralloc_module_t*, buffer_handle_t);
    int (*perform)(const struct gralloc_module_t*, int, ...);
    int (*lock_ycbcr)(const struct gralloc_module_t*, buffer_handle_t, int, int, int, int, int, void*);
    int (*lockAsync)(const struct gralloc_module_t*, buffer_handle_t, int, int, int, int, int, void**, int);
    int (*unlockAsync)(const struct gralloc_module_t*, buffer_handle_t, int*);
    int (*lockAsync_ycbcr)(const struct gralloc_module_t*, buffer_handle_t, int, int, int, int, int, void*, int);
    int32_t (*getTransportSize)(const struct gralloc_module_t*, buffer_handle_t, uint32_t*, uint32_t*);
    int32_t (*validateBufferSize)(const struct gralloc_module_t*, buffer_handle_t, uint32_t, uint32_t, int32_t,
                                  int, uint32_t, uint32_t);
    void* reserved_proc[1];
} gralloc_module_t;

} /* extern "C" */

/* --- Minimal AOSP android:: / HIDL ABI declarations --- */

namespace android {

class RefBase {
  public:
    RefBase();
    virtual ~RefBase();
    virtual void onFirstRef();
    virtual void onLastStrongRef(const void* id);
    virtual bool onIncStrongAttempted(uint32_t flags, const void* id);
    virtual void onLastWeakRef(const void* id);

  private:
    void* mRefs;
};

static_assert(sizeof(RefBase) == 16, "RefBase ABI size mismatch");

template <typename T>
class sp {
  public:
    T* m_ptr = nullptr;
};

namespace hardware {

namespace details {
void logAlwaysFatal(const char* message);

class return_status {
  public:
    uint64_t mStatus[4] = {};  // android::hardware::Status (32 bytes)
    mutable bool mCheckedStatus = false;

    return_status() = default;
    ~return_status();
};
}  // namespace details

template <typename T>
class Return : public details::return_status {
  public:
    T mVal{};

    explicit Return(T v) : mVal(v) {}
    Return() = default;
};

template <>
class Return<void> : public details::return_status {
  public:
    Return() = default;
};

template <typename T>
struct hidl_vec {
    T* mBuffer = nullptr;
    uint32_t mSize = 0;
    bool mOwnsBuffer = false;
    uint8_t mPad[3] = {};

    const T* data() const { return mBuffer; }
    size_t size() const { return mSize; }
    bool empty() const { return mSize == 0; }
};

static_assert(sizeof(hidl_vec<uint8_t>) == 16, "hidl_vec ABI size mismatch");

template <typename T, size_t Size, size_t... Sizes>
struct hidl_array {
    T mBuffer[Size];
};

struct hidl_string {
    const char* mBuffer = nullptr;
    uint32_t mSize = 0;
    bool mOwnsBuffer = false;
    uint8_t mPad[3] = {};
};

static_assert(sizeof(hidl_string) == 16, "hidl_string ABI size mismatch");

struct hidl_handle {
    const native_handle_t* mHandle = nullptr;
    bool mOwnsHandle = false;
    uint8_t mPad[7] = {};

    hidl_handle() = default;
    explicit hidl_handle(const native_handle_t* h) : mHandle(h), mOwnsHandle(false) {}
    const native_handle_t* getNativeHandle() const { return mHandle; }
    operator const native_handle_t*() const { return mHandle; }
};

static_assert(sizeof(hidl_handle) == 16, "hidl_handle ABI size mismatch");

struct hidl_death_recipient;

}  // namespace hardware

namespace hidl {
namespace base {
namespace V1_0 {

struct DebugInfo {
    enum class Architecture : int32_t {
        UNKNOWN = 0,
        IS_64BIT = 1,
        IS_32BIT = 2,
    };
    int32_t pid = 0;
    uint64_t ptr = 0;
    Architecture arch = Architecture::UNKNOWN;
};

static_assert(sizeof(DebugInfo) == 24, "DebugInfo ABI size mismatch");

/* Vtable order verified against CrosGralloc4Mapper in mapper4_minigbm.so:
 *   [3]  isRemote
 *   [4]  interfaceChain
 *   [5]  debug
 *   [6]  interfaceDescriptor
 *   [7]  getHashChain
 *   [8]  setHALInstrumentation
 *   [9]  linkToDeath
 *   [10] ping
 *   [11] getDebugInfo
 *   [12] notifySyspropsChanged
 *   [13] unlinkToDeath
 *   [14..15] ~IBase (D1, D0)
 */
class IBase : virtual public android::RefBase {
  public:
    virtual bool isRemote() const { return false; }
    virtual hardware::Return<void> interfaceChain(
        std::function<void(const hardware::hidl_vec<hardware::hidl_string>&)> _hidl_cb);
    virtual hardware::Return<void> debug(
        const hardware::hidl_handle& fd,
        const hardware::hidl_vec<hardware::hidl_string>& options);
    virtual hardware::Return<void> interfaceDescriptor(
        std::function<void(const hardware::hidl_string&)> _hidl_cb);
    virtual hardware::Return<void> getHashChain(
        std::function<void(const hardware::hidl_vec<hardware::hidl_array<uint8_t, 32>>&)> _hidl_cb);
    virtual hardware::Return<void> setHALInstrumentation();
    virtual hardware::Return<bool> linkToDeath(
        const sp<hardware::hidl_death_recipient>& recipient, uint64_t cookie);
    virtual hardware::Return<void> ping();
    virtual hardware::Return<void> getDebugInfo(
        std::function<void(const DebugInfo&)> _hidl_cb);
    virtual hardware::Return<void> notifySyspropsChanged();
    virtual hardware::Return<bool> unlinkToDeath(
        const sp<hardware::hidl_death_recipient>& recipient);
    virtual ~IBase() = default;
};

}  // namespace V1_0
}  // namespace base
}  // namespace hidl

namespace hardware {
namespace graphics {
namespace common {
namespace V1_2 {

enum class PixelFormat : int32_t {
    RGBA_8888 = 1,
    RGBX_8888 = 2,
    RGB_888 = 3,
    RGB_565 = 4,
    BGRA_8888 = 5,
    YV12 = 0x32315659,
    IMPLEMENTATION_DEFINED = 0x22,
    YCBCR_420_888 = 0x23,
    RGBA_FP16 = 0x16,
    BLOB = 0x21,
    RGBA_1010102 = 0x2b,
};

}  // namespace V1_2
}  // namespace common

namespace mapper {
namespace V4_0 {

enum class Error : int32_t {
    NONE = 0,
    BAD_DESCRIPTOR = 1,
    BAD_BUFFER = 2,
    BAD_VALUE = 3,
    NO_RESOURCES = 5,
    UNSUPPORTED = 7,
};

/* Exact IMapper@4.0 vtable order verified against CrosGralloc4Mapper:
 *   [16] createDescriptor
 *   [17] importBuffer
 *   [18] freeBuffer
 *   [19] validateBufferSize
 *   [20] getTransportSize
 *   [21] lock
 *   [22] unlock
 *   [23] flushLockedBuffer
 *   [24] rereadLockedBuffer
 *   [25] isSupported
 *   [26] get
 *   [27] set
 *   [28] getFromBufferDescriptorInfo
 *   [29] listSupportedMetadataTypes
 *   [30] dumpBuffer
 *   [31] dumpBuffers
 *   [32] getReservedRegion
 */
class IMapper : public ::android::hidl::base::V1_0::IBase {
  public:
    struct BufferDescriptorInfo {
        hidl_string name;
        uint32_t width;
        uint32_t height;
        uint32_t layerCount;
        common::V1_2::PixelFormat format;
        uint64_t usage;
        uint64_t reservedSize;
    };

    struct Rect {
        int32_t left;
        int32_t top;
        int32_t width;
        int32_t height;
    };

    struct MetadataType {
        hidl_string name;
        int64_t value;
    };

    struct MetadataTypeDescription {
        MetadataType metadataType;
        hidl_string description;
        bool isGettable;
        bool isSettable;
    };

    struct MetadataDump {
        MetadataType metadataType;
        hidl_vec<uint8_t> metadata;
    };

    struct BufferDump {
        hidl_vec<MetadataDump> metadataDump;
    };

    using BufferDescriptor = hidl_vec<uint8_t>;

    /* IBase overrides defined below so no std::__ndk1 HIDL symbols remain undefined. */
    Return<void> interfaceChain(
        std::function<void(const hidl_vec<hidl_string>&)> _hidl_cb) override;
    Return<void> debug(
        const hidl_handle& fd,
        const hidl_vec<hidl_string>& options) override;
    Return<void> interfaceDescriptor(
        std::function<void(const hidl_string&)> _hidl_cb) override;
    Return<void> getHashChain(
        std::function<void(const hidl_vec<hidl_array<uint8_t, 32>>&)> _hidl_cb) override;
    Return<void> setHALInstrumentation() override;
    Return<bool> linkToDeath(
        const sp<hidl_death_recipient>& recipient, uint64_t cookie) override;
    Return<void> ping() override;
    Return<void> getDebugInfo(
        std::function<void(const ::android::hidl::base::V1_0::DebugInfo&)> _hidl_cb) override;
    Return<void> notifySyspropsChanged() override;
    Return<bool> unlinkToDeath(
        const sp<hidl_death_recipient>& recipient) override;

    using createDescriptor_cb = std::function<void(Error, const hidl_vec<uint8_t>&)>;
    virtual Return<void> createDescriptor(const BufferDescriptorInfo& description,
                                          createDescriptor_cb _hidl_cb) = 0;

    using importBuffer_cb = std::function<void(Error, void*)>;
    virtual Return<void> importBuffer(const hidl_handle& rawHandle,
                                      importBuffer_cb _hidl_cb) = 0;

    virtual Return<Error> freeBuffer(void* buffer) = 0;

    virtual Return<Error> validateBufferSize(void* buffer,
                                             const BufferDescriptorInfo& description,
                                             uint32_t stride) = 0;

    using getTransportSize_cb = std::function<void(Error, uint32_t, uint32_t)>;
    virtual Return<void> getTransportSize(void* buffer,
                                          getTransportSize_cb _hidl_cb) = 0;

    using lock_cb = std::function<void(Error, void*)>;
    virtual Return<void> lock(void* buffer, uint64_t cpuUsage, const Rect& accessRegion,
                              const hidl_handle& acquireFence, lock_cb _hidl_cb) = 0;

    using unlock_cb = std::function<void(Error, const hidl_handle&)>;
    virtual Return<void> unlock(void* buffer, unlock_cb _hidl_cb) = 0;

    using flushLockedBuffer_cb = std::function<void(Error, const hidl_handle&)>;
    virtual Return<void> flushLockedBuffer(void* buffer,
                                           flushLockedBuffer_cb _hidl_cb) = 0;

    virtual Return<Error> rereadLockedBuffer(void* buffer) = 0;

    using isSupported_cb = std::function<void(Error, bool)>;
    virtual Return<void> isSupported(const BufferDescriptorInfo& description,
                                     isSupported_cb _hidl_cb) = 0;

    using get_cb = std::function<void(Error, const hidl_vec<uint8_t>&)>;
    virtual Return<void> get(void* buffer, const MetadataType& metadataType,
                             get_cb _hidl_cb) = 0;

    virtual Return<Error> set(void* buffer, const MetadataType& metadataType,
                              const hidl_vec<uint8_t>& metadata) = 0;

    using getFromBufferDescriptorInfo_cb = std::function<void(Error, const hidl_vec<uint8_t>&)>;
    virtual Return<void> getFromBufferDescriptorInfo(
        const BufferDescriptorInfo& description,
        const MetadataType& metadataType,
        getFromBufferDescriptorInfo_cb _hidl_cb) = 0;

    using listSupportedMetadataTypes_cb =
        std::function<void(Error, const hidl_vec<MetadataTypeDescription>&)>;
    virtual Return<void> listSupportedMetadataTypes(
        listSupportedMetadataTypes_cb _hidl_cb) = 0;

    using dumpBuffer_cb = std::function<void(Error, const BufferDump&)>;
    virtual Return<void> dumpBuffer(void* buffer, dumpBuffer_cb _hidl_cb) = 0;

    using dumpBuffers_cb = std::function<void(Error, const hidl_vec<BufferDump>&)>;
    virtual Return<void> dumpBuffers(dumpBuffers_cb _hidl_cb) = 0;

    using getReservedRegion_cb = std::function<void(Error, void*, uint64_t)>;
    virtual Return<void> getReservedRegion(void* buffer,
                                           getReservedRegion_cb _hidl_cb) = 0;
};

static_assert(sizeof(IMapper::BufferDescriptorInfo) == 48,
              "BufferDescriptorInfo ABI size mismatch");
static_assert(sizeof(IMapper::Rect) == 16, "Rect ABI size mismatch");
static_assert(sizeof(IMapper::MetadataType) == 24, "MetadataType ABI size mismatch");
static_assert(sizeof(Return<Error>) == 40, "Return<Error> ABI size mismatch");

}  // namespace V4_0
}  // namespace mapper
}  // namespace graphics
}  // namespace hardware

/* Define IBase and IMapper HIDL base methods out-of-line (keeping vtable order
 * unchanged) so the static-libstdc++ .so does not depend on std::__ndk1-mangled
 * symbols that cannot resolve against guest libhidlbase/libui (std::__1).
 */
namespace {

constexpr char kMapper4Descriptor[] = "android.hardware.graphics.mapper@4.0::IMapper";
constexpr char kBaseDescriptor[] = "android.hidl.base@1.0::IBase";

hardware::Return<void> stubInterfaceChain(
    const std::function<void(const hardware::hidl_vec<hardware::hidl_string>&)>& _hidl_cb) {
    if (_hidl_cb) {
        static const hardware::hidl_string kChain[2] = {
            {kMapper4Descriptor, static_cast<uint32_t>(sizeof(kMapper4Descriptor) - 1), false, {}},
            {kBaseDescriptor, static_cast<uint32_t>(sizeof(kBaseDescriptor) - 1), false, {}},
        };
        hardware::hidl_vec<hardware::hidl_string> vec{
            const_cast<hardware::hidl_string*>(kChain), 2, false, {}};
        _hidl_cb(vec);
    }
    return hardware::Return<void>();
}

hardware::Return<void> stubInterfaceDescriptor(
    const std::function<void(const hardware::hidl_string&)>& _hidl_cb) {
    if (_hidl_cb) {
        hardware::hidl_string desc{
            kMapper4Descriptor, static_cast<uint32_t>(sizeof(kMapper4Descriptor) - 1), false, {}};
        _hidl_cb(desc);
    }
    return hardware::Return<void>();
}

hardware::Return<void> stubGetHashChain(
    const std::function<void(
        const hardware::hidl_vec<hardware::hidl_array<uint8_t, 32>>&)>& _hidl_cb) {
    if (_hidl_cb) {
        static const hardware::hidl_array<uint8_t, 32> kZeroHash[1] = {};
        hardware::hidl_vec<hardware::hidl_array<uint8_t, 32>> vec{
            const_cast<hardware::hidl_array<uint8_t, 32>*>(kZeroHash), 1, false, {}};
        _hidl_cb(vec);
    }
    return hardware::Return<void>();
}

hardware::Return<void> stubGetDebugInfo(
    const std::function<void(const hidl::base::V1_0::DebugInfo&)>& _hidl_cb) {
    if (_hidl_cb) {
        _hidl_cb(hidl::base::V1_0::DebugInfo{});
    }
    return hardware::Return<void>();
}

}  // namespace

namespace hidl {
namespace base {
namespace V1_0 {

hardware::Return<void> IBase::interfaceChain(
    std::function<void(const hardware::hidl_vec<hardware::hidl_string>&)> _hidl_cb) {
    return stubInterfaceChain(_hidl_cb);
}

hardware::Return<void> IBase::debug(
    const hardware::hidl_handle&,
    const hardware::hidl_vec<hardware::hidl_string>&) {
    return hardware::Return<void>();
}

hardware::Return<void> IBase::interfaceDescriptor(
    std::function<void(const hardware::hidl_string&)> _hidl_cb) {
    return stubInterfaceDescriptor(_hidl_cb);
}

hardware::Return<void> IBase::getHashChain(
    std::function<void(const hardware::hidl_vec<hardware::hidl_array<uint8_t, 32>>&)> _hidl_cb) {
    return stubGetHashChain(_hidl_cb);
}

hardware::Return<void> IBase::setHALInstrumentation() {
    return hardware::Return<void>();
}

hardware::Return<bool> IBase::linkToDeath(
    const sp<hardware::hidl_death_recipient>&, uint64_t) {
    return hardware::Return<bool>(false);
}

hardware::Return<void> IBase::ping() {
    return hardware::Return<void>();
}

hardware::Return<void> IBase::getDebugInfo(
    std::function<void(const DebugInfo&)> _hidl_cb) {
    return stubGetDebugInfo(_hidl_cb);
}

hardware::Return<void> IBase::notifySyspropsChanged() {
    return hardware::Return<void>();
}

hardware::Return<bool> IBase::unlinkToDeath(
    const sp<hardware::hidl_death_recipient>&) {
    return hardware::Return<bool>(false);
}

}  // namespace V1_0
}  // namespace base
}  // namespace hidl

namespace hardware {
namespace graphics {
namespace mapper {
namespace V4_0 {

Return<void> IMapper::interfaceChain(
    std::function<void(const hidl_vec<hidl_string>&)> _hidl_cb) {
    return stubInterfaceChain(_hidl_cb);
}

Return<void> IMapper::debug(
    const hidl_handle&,
    const hidl_vec<hidl_string>&) {
    return Return<void>();
}

Return<void> IMapper::interfaceDescriptor(
    std::function<void(const hidl_string&)> _hidl_cb) {
    return stubInterfaceDescriptor(_hidl_cb);
}

Return<void> IMapper::getHashChain(
    std::function<void(const hidl_vec<hidl_array<uint8_t, 32>>&)> _hidl_cb) {
    return stubGetHashChain(_hidl_cb);
}

Return<void> IMapper::setHALInstrumentation() {
    return Return<void>();
}

Return<bool> IMapper::linkToDeath(
    const sp<hidl_death_recipient>&, uint64_t) {
    return Return<bool>(false);
}

Return<void> IMapper::ping() {
    return Return<void>();
}

Return<void> IMapper::getDebugInfo(
    std::function<void(const ::android::hidl::base::V1_0::DebugInfo&)> _hidl_cb) {
    return stubGetDebugInfo(_hidl_cb);
}

Return<void> IMapper::notifySyspropsChanged() {
    return Return<void>();
}

Return<bool> IMapper::unlinkToDeath(
    const sp<hidl_death_recipient>&) {
    return Return<bool>(false);
}

}  // namespace V4_0
}  // namespace mapper
}  // namespace graphics
}  // namespace hardware
}  // namespace android

/* --- Implementation --- */

namespace {

using android::hardware::Return;
using android::hardware::hidl_handle;
using android::hardware::hidl_vec;
using android::hardware::graphics::common::V1_2::PixelFormat;
using android::hardware::graphics::mapper::V4_0::Error;
using android::hardware::graphics::mapper::V4_0::IMapper;

using EncodeDescFn = int32_t (*)(const IMapper::BufferDescriptorInfo&, hidl_vec<uint8_t>*);

const gralloc_module_t* load_gralloc0_module() {
    char prop[PROP_VALUE_MAX] = {};
    __system_property_get("ro.hardware.gralloc", prop);

    const char* candidates[3] = {nullptr, nullptr, nullptr};
    int n = 0;
    if (strcmp(prop, "vine") == 0) {
        candidates[n++] = "/vendor/lib64/hw/gralloc.vine.so";
        candidates[n++] = "/vendor/lib64/hw/gralloc.default.so";
    } else {
        candidates[n++] = "/vendor/lib64/hw/gralloc.default.so";
        candidates[n++] = "/vendor/lib64/hw/gralloc.vine.so";
    }
    candidates[n++] = "/vendor/lib64/hw/gralloc.default_real.so";

    for (int i = 0; i < n; ++i) {
        void* dso = dlopen(candidates[i], RTLD_NOW | RTLD_LOCAL);
        if (!dso) continue;
        auto* mod = reinterpret_cast<const gralloc_module_t*>(dlsym(dso, "HMI"));
        if (mod) {
            ALOGI("loaded gralloc0 module from %s (api=0x%x)",
                  candidates[i], mod->common.module_api_version);
            return mod;
        }
    }
    ALOGE("failed to load any gralloc0 module");
    return nullptr;
}

EncodeDescFn load_encode_descriptor_fn() {
    void* dso = dlopen("libgralloctypes.so", RTLD_NOW | RTLD_GLOBAL);
    if (!dso) {
        ALOGW("dlopen libgralloctypes.so failed: %s", dlerror());
        return nullptr;
    }
    static const char* kSym =
        "_ZN7android8gralloc426encodeBufferDescriptorInfoERKNS_8hardware8graphics"
        "6mapper4V4_07IMapper20BufferDescriptorInfoEPNS1_8hidl_vecIhEE";
    auto fn = reinterpret_cast<EncodeDescFn>(dlsym(dso, kSym));
    if (!fn) ALOGW("dlsym %s failed", kSym);
    return fn;
}

bool is_supported_format(PixelFormat fmt) {
    switch (fmt) {
        case PixelFormat::RGBA_8888:
        case PixelFormat::RGBX_8888:
        case PixelFormat::RGB_888:
        case PixelFormat::RGB_565:
        case PixelFormat::BGRA_8888:
        case PixelFormat::YV12:
        case PixelFormat::IMPLEMENTATION_DEFINED:
        case PixelFormat::YCBCR_420_888:
        case PixelFormat::RGBA_FP16:
        case PixelFormat::BLOB:
        case PixelFormat::RGBA_1010102:
            return true;
        default:
            return false;
    }
}

void wait_acquire_fence(const hidl_handle& fence) {
    const native_handle_t* h = fence.getNativeHandle();
    if (!h || h->numFds < 1 || h->data[0] < 0) return;
    struct pollfd pfd = {};
    pfd.fd = h->data[0];
    pfd.events = POLLIN;
    int ret;
    do {
        ret = poll(&pfd, 1, 3000);
    } while (ret < 0 && errno == EINTR);
}

/* StandardMetadataType values from android.hardware.graphics.common, and
 * libgralloctypes' encoding for IMapper@4.0 metadata blobs:
 *   string metadataType.name (int64 length + bytes), int64 metadataType.value,
 *   then the value as little-endian integers (validated by
 *   Gralloc4Mapper::get()'s decode*() helpers). */
constexpr const char kStandardMetadataName[] =
    "android.hardware.graphics.common.StandardMetadataType";
constexpr size_t kStandardMetadataNameLen = sizeof(kStandardMetadataName) - 1;

enum StandardMetadataValue : int64_t {
    kMetadataWidth = 3,
    kMetadataHeight = 4,
    kMetadataLayerCount = 5,
    kMetadataPixelFormatRequested = 6,
    kMetadataPixelFormatFourcc = 7,
    kMetadataPixelFormatModifier = 8,
    kMetadataUsage = 9,
    kMetadataAllocationSize = 10,
    kMetadataProtectedContent = 11,
    /* Values below follow android.hardware.graphics.common.StandardMetadataType.aidl */
    kMetadataCompression = 12,
    kMetadataInterlaced = 13,
    kMetadataChromaSiting = 14,
    kMetadataPlaneLayouts = 15,
    kMetadataCrop = 16,
    kMetadataDataspace = 17,
    kMetadataStride = 23,
};

constexpr uint32_t fourcc(char a, char b, char c, char d) {
    return static_cast<uint32_t>(static_cast<uint8_t>(a)) |
           (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24);
}

constexpr uint32_t kFourccYU12 = fourcc('Y', 'U', '1', '2');
constexpr uint32_t kFourccYV12 = fourcc('Y', 'V', '1', '2');
constexpr uint32_t kFourccNV12 = fourcc('N', 'V', '1', '2');

constexpr const char kCompressionName[] = "android.hardware.graphics.common.Compression";
constexpr const char kInterlacedName[] = "android.hardware.graphics.common.Interlaced";
constexpr const char kChromaSitingName[] = "android.hardware.graphics.common.ChromaSiting";
constexpr const char kPlaneComponentName[] =
    "android.hardware.graphics.common.PlaneLayoutComponentType";

/* PlaneLayoutComponentType bit values from android.hardware.graphics.common */
constexpr int64_t kComponentY = 1LL << 0;
constexpr int64_t kComponentCb = 1LL << 1;
constexpr int64_t kComponentCr = 1LL << 2;
constexpr int64_t kComponentR = 1LL << 10;
constexpr int64_t kComponentG = 1LL << 11;
constexpr int64_t kComponentB = 1LL << 12;
constexpr int64_t kComponentA = 1LL << 30;
constexpr int64_t kComponentRaw = 1LL << 31;

constexpr int64_t kChromaSitingNone = 0;
constexpr int64_t kChromaSitingSitedInterstitial = 2;

inline uint32_t align_up_u32(uint32_t v, uint32_t a) {
    return (v + (a - 1u)) & ~(a - 1u);
}

inline bool is_yuv_fourcc(uint32_t drm) {
    return drm == kFourccYU12 || drm == kFourccYV12 || drm == kFourccNV12;
}

/* gralloc_gpu.c's gfxstream cb_handle_t (ro.vendor.vine.gpu=1). Read only
 * after validating the same version/numFds/numInts/magic as gralloc_gpu.c. */
struct CbHandle {
    int32_t version, numFds, numInts;
    int32_t bufferFd, refcountFd;
    uint32_t pad;
    uint64_t usage;
    uint64_t dimensions; /* width | height << 32 */
    uint64_t bufferPtr64;
    uint32_t magic;
    uint32_t hostHandle;
    uint32_t format;
    uint32_t drmformat;
    uint32_t mmapedSize;
    uint32_t bufferSize;
    uint32_t externalMetadataOffset;
    uint32_t stride;
    uint32_t lockState;
    uint32_t pad2;
};
static_assert(sizeof(CbHandle) == 88, "cb_handle_t ABI size mismatch");
static_assert(offsetof(CbHandle, magic) == 48, "cb_handle_t magic offset mismatch");
constexpr uint32_t kCbMagic = 0xABFABF05u;

const CbHandle* as_cb_handle(const void* buffer) {
    if (!buffer) return nullptr;
    const auto* cb = reinterpret_cast<const CbHandle*>(buffer);
    if (cb->version != 12 || cb->numFds != 2 || cb->numInts != 17 ||
        cb->magic != kCbMagic) {
        return nullptr;
    }
    return cb;
}

struct MetadataPayload {
    /* 3-plane YUV PLANE_LAYOUTS is ~560 bytes with header and component names. */
    uint8_t bytes[1024];
    size_t size = 0;

    bool append(const void* data, size_t n) {
        if (n > sizeof(bytes) - size) return false;
        memcpy(bytes + size, data, n);
        size += n;
        return true;
    }
    bool append_i32(int32_t v) { return append(&v, sizeof(v)); }
    bool append_i64(int64_t v) { return append(&v, sizeof(v)); }
    bool append_u32(uint32_t v) { return append(&v, sizeof(v)); }
    bool append_u64(uint64_t v) { return append(&v, sizeof(v)); }
    bool append_extendable(const char* name, int64_t value) {
        size_t len = strlen(name);
        return append_i64(static_cast<int64_t>(len)) &&
               append(name, len) &&
               append_i64(value);
    }
};

struct PlaneCompSpec {
    int64_t type;
    int64_t offset_bits;
    int64_t size_bits;
};

bool append_plane(MetadataPayload* out,
                  const PlaneCompSpec* comps, size_t num_comps,
                  int64_t offset_bytes, int64_t sample_inc_bits,
                  int64_t stride_bytes, int64_t width_samples,
                  int64_t height_samples, int64_t total_size_bytes,
                  int64_t h_sub, int64_t v_sub) {
    if (!out->append_i64(static_cast<int64_t>(num_comps))) return false;
    for (size_t i = 0; i < num_comps; ++i) {
        if (!out->append_extendable(kPlaneComponentName, comps[i].type) ||
            !out->append_i64(comps[i].offset_bits) ||
            !out->append_i64(comps[i].size_bits)) {
            return false;
        }
    }
    return out->append_i64(offset_bytes) &&
           out->append_i64(sample_inc_bits) &&
           out->append_i64(stride_bytes) &&
           out->append_i64(width_samples) &&
           out->append_i64(height_samples) &&
           out->append_i64(total_size_bytes) &&
           out->append_i64(h_sub) &&
           out->append_i64(v_sub);
}

/* Matches gralloc_gpu.c's vine_yuv_layout_calc() byte-for-byte. */
bool append_plane_layouts(const CbHandle* cb, MetadataPayload* out) {
    if (!cb) return false;
    const uint32_t w = static_cast<uint32_t>(cb->dimensions);
    const uint32_t h = static_cast<uint32_t>(cb->dimensions >> 32);
    if (w == 0 || h == 0) return false;
    const int64_t cw = static_cast<int64_t>((w + 1u) / 2u);
    const int64_t ch = static_cast<int64_t>((h + 1u) / 2u);

    if (cb->drmformat == kFourccYU12) {
        /* Tightly packed I420 (CPU/camera-only FMT_YCBCR_420_888): Y, Cb, Cr */
        const int64_t ys = w;
        const int64_t cs = cw;
        const int64_t y_size = ys * h;
        const int64_t c_size = cs * ch;
        const PlaneCompSpec cy = {kComponentY, 0, 8};
        const PlaneCompSpec ccb = {kComponentCb, 0, 8};
        const PlaneCompSpec ccr = {kComponentCr, 0, 8};
        return out->append_i64(3) &&
               append_plane(out, &cy, 1, 0, 8, ys, w, h, y_size, 1, 1) &&
               append_plane(out, &ccb, 1, y_size, 8, cs, cw, ch, c_size, 2, 2) &&
               append_plane(out, &ccr, 1, y_size + c_size, 8, cs, cw, ch, c_size, 2, 2);
    }
    if (cb->drmformat == kFourccYV12) {
        /* Android YV12: Y, Cr, Cb with 16-byte aligned strides */
        const int64_t ys = align_up_u32(w, 16u);
        const int64_t cs = align_up_u32(static_cast<uint32_t>(ys) / 2u, 16u);
        const int64_t y_size = ys * h;
        const int64_t c_size = cs * ch;
        const PlaneCompSpec cy = {kComponentY, 0, 8};
        const PlaneCompSpec ccr = {kComponentCr, 0, 8};
        const PlaneCompSpec ccb = {kComponentCb, 0, 8};
        return out->append_i64(3) &&
               append_plane(out, &cy, 1, 0, 8, ys, w, h, y_size, 1, 1) &&
               append_plane(out, &ccr, 1, y_size, 8, cs, cw, ch, c_size, 2, 2) &&
               append_plane(out, &ccb, 1, y_size + c_size, 8, cs, cw, ch, c_size, 2, 2);
    }
    if (cb->drmformat == kFourccNV12) {
        /* GPU NV12: Y plane + interleaved CbCr plane (chroma_step = 2) */
        const int64_t ys = align_up_u32(w, 16u);
        const int64_t y_size = ys * h;
        const int64_t c_size = ys * ch;
        const PlaneCompSpec cy = {kComponentY, 0, 8};
        const PlaneCompSpec ccbcr[2] = {{kComponentCb, 0, 8}, {kComponentCr, 8, 8}};
        return out->append_i64(2) &&
               append_plane(out, &cy, 1, 0, 8, ys, w, h, y_size, 1, 1) &&
               append_plane(out, ccbcr, 2, y_size, 16, ys, cw, ch, c_size, 2, 2);
    }
    if (cb->format == static_cast<uint32_t>(PixelFormat::BLOB)) {
        const int64_t n = static_cast<int64_t>(w) * static_cast<int64_t>(h);
        const PlaneCompSpec craw = {kComponentRaw, 0, 8};
        return out->append_i64(1) &&
               append_plane(out, &craw, 1, 0, 8, n, n, 1, n, 1, 1);
    }
    /* Packed RGB / R8 formats */
    int64_t bpp = 0;
    PlaneCompSpec comps[4];
    size_t ncomps = 0;
    switch (static_cast<PixelFormat>(cb->format)) {
        case PixelFormat::RGBA_8888:
            bpp = 4;
            comps[0] = {kComponentR, 0, 8};
            comps[1] = {kComponentG, 8, 8};
            comps[2] = {kComponentB, 16, 8};
            comps[3] = {kComponentA, 24, 8};
            ncomps = 4;
            break;
        case PixelFormat::RGBX_8888:
            bpp = 4;
            comps[0] = {kComponentR, 0, 8};
            comps[1] = {kComponentG, 8, 8};
            comps[2] = {kComponentB, 16, 8};
            ncomps = 3;
            break;
        case PixelFormat::BGRA_8888:
            bpp = 4;
            comps[0] = {kComponentB, 0, 8};
            comps[1] = {kComponentG, 8, 8};
            comps[2] = {kComponentR, 16, 8};
            comps[3] = {kComponentA, 24, 8};
            ncomps = 4;
            break;
        case PixelFormat::RGB_565:
            bpp = 2;
            comps[0] = {kComponentB, 0, 5};
            comps[1] = {kComponentG, 5, 6};
            comps[2] = {kComponentR, 11, 5};
            ncomps = 3;
            break;
        case PixelFormat::RGBA_FP16:
            bpp = 8;
            comps[0] = {kComponentR, 0, 16};
            comps[1] = {kComponentG, 16, 16};
            comps[2] = {kComponentB, 32, 16};
            comps[3] = {kComponentA, 48, 16};
            ncomps = 4;
            break;
        case PixelFormat::RGBA_1010102:
            bpp = 4;
            comps[0] = {kComponentR, 0, 10};
            comps[1] = {kComponentG, 10, 10};
            comps[2] = {kComponentB, 20, 10};
            comps[3] = {kComponentA, 30, 2};
            ncomps = 4;
            break;
        default:
            return false;
    }
    const int64_t row_bytes = static_cast<int64_t>(cb->stride) * bpp;
    return out->append_i64(1) &&
           append_plane(out, comps, ncomps, 0, bpp * 8, row_bytes, w, h,
                        row_bytes * h, 1, 1);
}

bool begin_metadata(const IMapper::MetadataType& metadataType, MetadataPayload* out) {
    if (!metadataType.name.mBuffer ||
        metadataType.name.mSize != kStandardMetadataNameLen ||
        memcmp(metadataType.name.mBuffer, kStandardMetadataName,
               kStandardMetadataNameLen) != 0) {
        return false;
    }
    const int64_t nameSize = static_cast<int64_t>(metadataType.name.mSize);
    return out->append_i64(nameSize) &&
           out->append(metadataType.name.mBuffer, metadataType.name.mSize) &&
           out->append_i64(metadataType.value);
}

class VineMapper4 final : public IMapper {
  public:
    explicit VineMapper4(const gralloc_module_t* mod, EncodeDescFn encode_desc)
        : mMod(mod), mEncodeDesc(encode_desc) {}

    ~VineMapper4() override = default;

    Return<void> createDescriptor(const BufferDescriptorInfo& description,
                                  createDescriptor_cb _hidl_cb) override {
        hidl_vec<uint8_t> out{};
        if (description.width == 0 || description.height == 0 ||
            description.layerCount == 0) {
            _hidl_cb(Error::BAD_VALUE, out);
            return {};
        }
        if (!mEncodeDesc) {
            _hidl_cb(Error::UNSUPPORTED, out);
            return {};
        }
        int32_t rc = mEncodeDesc(description, &out);
        if (rc != 0) {
            ALOGE("encodeBufferDescriptorInfo failed: %d", rc);
            _hidl_cb(Error::BAD_VALUE, out);
            return {};
        }
        _hidl_cb(Error::NONE, out);
        return {};
    }

    Return<void> importBuffer(const hidl_handle& rawHandle,
                              importBuffer_cb _hidl_cb) override {
        if (!mMod || !mMod->registerBuffer) {
            _hidl_cb(Error::NO_RESOURCES, nullptr);
            return {};
        }
        const native_handle_t* src = rawHandle.getNativeHandle();
        if (!src) {
            _hidl_cb(Error::BAD_BUFFER, nullptr);
            return {};
        }
        native_handle_t* clone = native_handle_clone(src);
        if (!clone) {
            _hidl_cb(Error::NO_RESOURCES, nullptr);
            return {};
        }
        int rc = mMod->registerBuffer(mMod, clone);
        if (rc != 0) {
            ALOGE("registerBuffer failed: %d", rc);
            native_handle_close(clone);
            native_handle_delete(clone);
            _hidl_cb(Error::BAD_BUFFER, nullptr);
            return {};
        }
        std::lock_guard<std::mutex> lock(mLock);
        mImported.emplace(clone, true);
        _hidl_cb(Error::NONE, clone);
        return {};
    }

    Return<Error> freeBuffer(void* buffer) override {
        if (!mMod) return Return<Error>(Error::NO_RESOURCES);
        auto* h = reinterpret_cast<native_handle_t*>(buffer);
        if (!h) return Return<Error>(Error::BAD_BUFFER);
        {
            std::lock_guard<std::mutex> lock(mLock);
            mImported.erase(h);
        }
        if (mMod->unregisterBuffer) {
            int rc = mMod->unregisterBuffer(mMod, h);
            if (rc != 0) {
                ALOGW("unregisterBuffer failed: %d", rc);
            }
        }
        native_handle_close(h);
        native_handle_delete(h);
        return Return<Error>(Error::NONE);
    }

    Return<Error> validateBufferSize(void* buffer,
                                       const BufferDescriptorInfo& description,
                                       uint32_t stride) override {
        if (!mMod) return Return<Error>(Error::NO_RESOURCES);
        auto* h = reinterpret_cast<buffer_handle_t>(buffer);
        if (!h) return Return<Error>(Error::BAD_BUFFER);
        if (mMod->validateBufferSize) {
            int32_t rc = mMod->validateBufferSize(
                mMod, h, description.width, description.height,
                static_cast<int32_t>(description.format),
                static_cast<int>(description.usage),
                stride, description.layerCount);
            if (rc != 0) return Return<Error>(Error::BAD_VALUE);
        }
        return Return<Error>(Error::NONE);
    }

    Return<void> getTransportSize(void* buffer,
                                    getTransportSize_cb _hidl_cb) override {
        if (!mMod) {
            _hidl_cb(Error::NO_RESOURCES, 0, 0);
            return {};
        }
        auto* h = reinterpret_cast<buffer_handle_t>(buffer);
        if (!h) {
            _hidl_cb(Error::BAD_BUFFER, 0, 0);
            return {};
        }
        uint32_t numFds = 0;
        uint32_t numInts = 0;
        if (mMod->getTransportSize) {
            int32_t rc = mMod->getTransportSize(mMod, h, &numFds, &numInts);
            if (rc != 0) {
                _hidl_cb(Error::BAD_BUFFER, 0, 0);
                return {};
            }
        } else {
            numFds = static_cast<uint32_t>(h->numFds);
            numInts = static_cast<uint32_t>(h->numInts);
        }
        _hidl_cb(Error::NONE, numFds, numInts);
        return {};
    }

    Return<void> lock(void* buffer, uint64_t cpuUsage, const Rect& accessRegion,
                        const hidl_handle& acquireFence, lock_cb _hidl_cb) override {
        if (!mMod || !mMod->lock) {
            _hidl_cb(Error::NO_RESOURCES, nullptr);
            return {};
        }
        auto* h = reinterpret_cast<buffer_handle_t>(buffer);
        if (!h) {
            _hidl_cb(Error::BAD_BUFFER, nullptr);
            return {};
        }
        wait_acquire_fence(acquireFence);
        void* vaddr = nullptr;
        int rc = mMod->lock(mMod, h, static_cast<int>(cpuUsage),
                            accessRegion.left, accessRegion.top,
                            accessRegion.width, accessRegion.height, &vaddr);
        if (rc != 0) {
            ALOGE("gralloc0 lock failed: %d", rc);
            _hidl_cb(Error::BAD_VALUE, nullptr);
            return {};
        }
        _hidl_cb(Error::NONE, vaddr);
        return {};
    }

    Return<void> unlock(void* buffer, unlock_cb _hidl_cb) override {
        hidl_handle empty{};
        if (!mMod || !mMod->unlock) {
            _hidl_cb(Error::NO_RESOURCES, empty);
            return {};
        }
        auto* h = reinterpret_cast<buffer_handle_t>(buffer);
        if (!h) {
            _hidl_cb(Error::BAD_BUFFER, empty);
            return {};
        }
        int rc = mMod->unlock(mMod, h);
        if (rc != 0) {
            ALOGE("gralloc0 unlock failed: %d", rc);
            _hidl_cb(Error::BAD_BUFFER, empty);
            return {};
        }
        _hidl_cb(Error::NONE, empty);
        return {};
    }

    Return<void> flushLockedBuffer(void* buffer,
                                     flushLockedBuffer_cb _hidl_cb) override {
        hidl_handle empty{};
        if (!buffer) {
            _hidl_cb(Error::BAD_BUFFER, empty);
            return {};
        }
        _hidl_cb(Error::NONE, empty);
        return {};
    }

    Return<Error> rereadLockedBuffer(void* buffer) override {
        if (!buffer) return Return<Error>(Error::BAD_BUFFER);
        return Return<Error>(Error::NONE);
    }

    Return<void> isSupported(const BufferDescriptorInfo& description,
                               isSupported_cb _hidl_cb) override {
        bool supported = description.width > 0 &&
                         description.height > 0 &&
                         description.layerCount > 0 &&
                         is_supported_format(description.format);
        _hidl_cb(Error::NONE, supported);
        return {};
    }

    Return<void> get(void* buffer, const MetadataType& metadataType,
                       get_cb _hidl_cb) override {
        hidl_vec<uint8_t> out{};
        if (!buffer) {
            _hidl_cb(Error::BAD_BUFFER, out);
            return {};
        }

        MetadataPayload payload;
        if (!begin_metadata(metadataType, &payload)) {
            _hidl_cb(Error::UNSUPPORTED, out);
            return {};
        }

        const CbHandle* cb = as_cb_handle(buffer);
        bool ok = false;
        switch (metadataType.value) {
            case kMetadataDataspace:
                /* Dataspace is not stored in gralloc0/cb_handle; UNKNOWN is
                 * the required post-allocation value per Dataspace.aidl. */
                ok = payload.append_i32(0);
                break;
            case kMetadataWidth:
                ok = cb && payload.append_u64(static_cast<uint32_t>(cb->dimensions));
                break;
            case kMetadataHeight:
                ok = cb && payload.append_u64(static_cast<uint32_t>(cb->dimensions >> 32));
                break;
            case kMetadataLayerCount:
                ok = cb && payload.append_u64(1);
                break;
            case kMetadataPixelFormatRequested:
                ok = cb && payload.append_i32(static_cast<int32_t>(cb->format));
                break;
            case kMetadataPixelFormatFourcc:
                ok = cb && payload.append_u32(cb->drmformat);
                break;
            case kMetadataPixelFormatModifier:
                ok = cb && payload.append_u64(0);
                break;
            case kMetadataUsage:
                ok = cb && payload.append_u64(cb->usage);
                break;
            case kMetadataAllocationSize:
                ok = cb && payload.append_u64(cb->bufferSize);
                break;
            case kMetadataProtectedContent:
                ok = cb && payload.append_u64(0);
                break;
            case kMetadataCompression:
                ok = cb && payload.append_extendable(kCompressionName, 0);
                break;
            case kMetadataInterlaced:
                ok = cb && payload.append_extendable(kInterlacedName, 0);
                break;
            case kMetadataChromaSiting:
                ok = cb && payload.append_extendable(
                               kChromaSitingName,
                               is_yuv_fourcc(cb->drmformat) ? kChromaSitingSitedInterstitial
                                                            : kChromaSitingNone);
                break;
            case kMetadataPlaneLayouts:
                ok = append_plane_layouts(cb, &payload);
                break;
            case kMetadataStride:
                /* StandardMetadataType::STRIDE (pixel stride, added after V1). */
                ok = cb && payload.append_u32(cb->stride);
                break;
            default:
                break;
        }
        if (!ok) {
            _hidl_cb(Error::UNSUPPORTED, out);
            return {};
        }
        out.mBuffer = payload.bytes;
        out.mSize = static_cast<uint32_t>(payload.size);
        out.mOwnsBuffer = false;
        _hidl_cb(Error::NONE, out);
        return {};
    }

    Return<Error> set(void* buffer, const MetadataType& /*metadataType*/,
                      const hidl_vec<uint8_t>& /*metadata*/) override {
        if (!buffer) return Return<Error>(Error::BAD_BUFFER);
        return Return<Error>(Error::UNSUPPORTED);
    }

    Return<void> getFromBufferDescriptorInfo(
        const BufferDescriptorInfo& description,
        const MetadataType& metadataType,
        getFromBufferDescriptorInfo_cb _hidl_cb) override {
        hidl_vec<uint8_t> out{};
        MetadataPayload payload;
        if (!begin_metadata(metadataType, &payload)) {
            _hidl_cb(Error::UNSUPPORTED, out);
            return {};
        }
        bool ok = false;
        switch (metadataType.value) {
            case kMetadataDataspace:
                ok = payload.append_i32(0);
                break;
            case kMetadataWidth:
                ok = payload.append_u64(description.width);
                break;
            case kMetadataHeight:
                ok = payload.append_u64(description.height);
                break;
            case kMetadataLayerCount:
                ok = payload.append_u64(description.layerCount);
                break;
            case kMetadataPixelFormatRequested:
                ok = payload.append_i32(static_cast<int32_t>(description.format));
                break;
            case kMetadataPixelFormatModifier:
                ok = payload.append_u64(0);
                break;
            case kMetadataUsage:
                ok = payload.append_u64(description.usage);
                break;
            case kMetadataCompression:
                ok = payload.append_extendable(kCompressionName, 0);
                break;
            case kMetadataInterlaced:
                ok = payload.append_extendable(kInterlacedName, 0);
                break;
            case kMetadataChromaSiting: {
                const bool is_yuv =
                    description.format == PixelFormat::YCBCR_420_888 ||
                    description.format == PixelFormat::YV12;
                ok = payload.append_extendable(
                    kChromaSitingName,
                    is_yuv ? kChromaSitingSitedInterstitial : kChromaSitingNone);
                break;
            }
            default:
                break;
        }
        if (!ok) {
            _hidl_cb(Error::UNSUPPORTED, out);
            return {};
        }
        out.mBuffer = payload.bytes;
        out.mSize = static_cast<uint32_t>(payload.size);
        out.mOwnsBuffer = false;
        _hidl_cb(Error::NONE, out);
        return {};
    }

    Return<void> listSupportedMetadataTypes(
        listSupportedMetadataTypes_cb _hidl_cb) override {
        hidl_vec<MetadataTypeDescription> empty{};
        _hidl_cb(Error::NONE, empty);
        return {};
    }

    Return<void> dumpBuffer(void* buffer, dumpBuffer_cb _hidl_cb) override {
        BufferDump empty{};
        if (!buffer) {
            _hidl_cb(Error::BAD_BUFFER, empty);
            return {};
        }
        _hidl_cb(Error::NONE, empty);
        return {};
    }

    Return<void> dumpBuffers(dumpBuffers_cb _hidl_cb) override {
        hidl_vec<BufferDump> empty{};
        _hidl_cb(Error::NONE, empty);
        return {};
    }

    Return<void> getReservedRegion(void* buffer,
                                     getReservedRegion_cb _hidl_cb) override {
        if (!buffer) {
            _hidl_cb(Error::BAD_BUFFER, nullptr, 0);
            return {};
        }
        _hidl_cb(Error::UNSUPPORTED, nullptr, 0);
        return {};
    }

  private:
    const gralloc_module_t* mMod;
    EncodeDescFn mEncodeDesc;
    std::mutex mLock;
    std::unordered_map<native_handle_t*, bool> mImported;
};

}  // namespace

extern "C" __attribute__((visibility("default")))
android::hardware::graphics::mapper::V4_0::IMapper*
HIDL_FETCH_IMapper(const char* name) {
    static const gralloc_module_t* mod = load_gralloc0_module();
    static EncodeDescFn encode_desc = load_encode_descriptor_fn();
    if (!mod) {
        ALOGE("HIDL_FETCH_IMapper(%s): no gralloc0 module available",
              name ? name : "null");
        return nullptr;
    }
    ALOGI("HIDL_FETCH_IMapper(%s): returning VineMapper4 shim",
          name ? name : "null");
    return new VineMapper4(mod, encode_desc);
}
