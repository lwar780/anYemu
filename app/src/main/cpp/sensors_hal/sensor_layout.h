#pragma once

// Shared-memory layout of android.hardware.sensors.Event (AIDL @FixedSize,
// NDK backend) and the constants that go with it. Offsets were taken from the
// header `aidl --lang=ndk --structured --stability=vintf` generates from
// hardware/interfaces/sensors/aidl (android16-release), compiled for
// aarch64-linux-android. The frozen v2 and v3 definitions are identical.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace vine::sensors {

// Event.EventPayload is a tagged union: int8 tag, padding to 8, then the value.
// SensorService aborts on a tag that does not match the sensor type.
// Indices are the union's declaration order in Event.aidl (frozen for v2/v3).
enum class PayloadTag : int8_t {
    kVec3 = 0,
    kVec4 = 1,
    kUncal = 2,
    kMeta = 3,
    kScalar = 4,
    kData = 10,  // Data { float[16] values }: rotation vector and similar
};

struct EventFrame {
    int64_t timestamp;      // CLOCK_BOOTTIME ns
    int32_t sensor_handle;
    int32_t sensor_type;
    PayloadTag tag;
    uint8_t pad[7];
    union {
        struct {
            float x, y, z;
            int8_t status;  // SensorStatus
        } vec3;
        struct {
            float x, y, z, w;
        } vec4;
        float scalar;
        int32_t meta_what;
        struct {
            float values[16];  // EventPayload::Data
        } data;
        uint8_t raw[72];    // largest member: AdditionalInfo
    } value;
};

constexpr size_t kEventQuantum = 96;
static_assert(sizeof(EventFrame) == kEventQuantum);
static_assert(alignof(EventFrame) == 8);
static_assert(offsetof(EventFrame, timestamp) == 0);
static_assert(offsetof(EventFrame, sensor_handle) == 8);
static_assert(offsetof(EventFrame, sensor_type) == 12);
static_assert(offsetof(EventFrame, tag) == 16);
static_assert(offsetof(EventFrame, value) == 24);
static_assert(offsetof(EventFrame, value.vec3.status) == 36);

// SensorType.META_DATA / MetaDataEventType.META_DATA_FLUSH_COMPLETE.
constexpr int32_t kSensorTypeMetaData = 0;
constexpr int32_t kMetaFlushComplete = 1;

// ISensors.aidl event flag bits.
constexpr uint32_t kEventQueueReadAndProcess = 1u << 0;

// SensorInfo.aidl flags.
constexpr int32_t kFlagWakeUp = 1;
constexpr int32_t kFlagContinuous = 0;
constexpr int32_t kFlagOnChange = 2;

// SensorEventQueue::MAX_RECEIVE_BUFFER_EVENT_COUNT: AidlSensorHalWrapper
// allocates both FMQs with this many elements. The HAL never assumes it; the
// ring size always comes from the descriptor. Used by the host test.
constexpr size_t kSensorServiceQueueDepth = 256;

inline EventFrame make_frame(int32_t handle, int32_t type, int64_t timestamp_ns, PayloadTag tag) {
    EventFrame f;
    std::memset(&f, 0, sizeof(f));
    f.timestamp = timestamp_ns;
    f.sensor_handle = handle;
    f.sensor_type = type;
    f.tag = tag;
    return f;
}

}  // namespace vine::sensors
