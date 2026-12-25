/*
 * camera_metadata_builder.h — Self-contained AOSP camera_metadata_t binary
 * serializer, validator, and reader.
 *
 * Produces little-endian binary blobs strictly matching the AOSP
 * system/media/camera/src/camera_metadata.c layout (version 1, 8-byte aligned
 * header / entry array / data section, entries sorted ascending by tag,
 * inline storage for payloads <= 4 bytes, offset-indexed aligned storage for
 * larger payloads).
 */
#pragma once

#include "vine_camera_client.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vine::camera {

// Matches AOSP camera_metadata_type_t
enum MetadataType : uint8_t {
    TYPE_BYTE     = 0,  // uint8_t,  1 byte
    TYPE_INT32    = 1,  // int32_t,  4 bytes
    TYPE_FLOAT    = 2,  // float,    4 bytes
    TYPE_INT64    = 3,  // int64_t,  8 bytes
    TYPE_DOUBLE   = 4,  // double,   8 bytes
    TYPE_RATIONAL = 5,  // struct { int32_t numerator; int32_t denominator; }, 8 bytes
    NUM_TYPES     = 6,
};

struct MetadataRational {
    int32_t numerator = 0;
    int32_t denominator = 1;
};

// Matches AOSP camera_metadata_section_start values (system/media/camera/include/system/camera_metadata_tags.h)
enum CameraMetadataTag : uint32_t {
    // ANDROID_CONTROL (section 1 << 16)
    TAG_CONTROL_AE_ANTIBANDING_MODE          = 0x00010000u,
    TAG_CONTROL_AE_EXPOSURE_COMPENSATION     = 0x00010001u,
    TAG_CONTROL_AE_LOCK                      = 0x00010002u,
    TAG_CONTROL_AE_MODE                      = 0x00010003u,
    TAG_CONTROL_AE_REGIONS                   = 0x00010004u,
    TAG_CONTROL_AE_TARGET_FPS_RANGE          = 0x00010005u,
    TAG_CONTROL_AE_PRECAPTURE_TRIGGER        = 0x00010006u,
    TAG_CONTROL_AF_MODE                      = 0x00010007u,
    TAG_CONTROL_AF_REGIONS                   = 0x00010008u,
    TAG_CONTROL_AF_TRIGGER                   = 0x00010009u,
    TAG_CONTROL_AWB_LOCK                     = 0x0001000au,
    TAG_CONTROL_AWB_MODE                     = 0x0001000bu,
    TAG_CONTROL_AWB_REGIONS                  = 0x0001000cu,
    TAG_CONTROL_CAPTURE_INTENT               = 0x0001000du,
    TAG_CONTROL_EFFECT_MODE                  = 0x0001000eu,
    TAG_CONTROL_MODE                         = 0x0001000fu,
    TAG_CONTROL_SCENE_MODE                   = 0x00010010u,
    TAG_CONTROL_VIDEO_STABILIZATION_MODE     = 0x00010011u,
    TAG_CONTROL_AE_AVAILABLE_ANTIBANDING_MODES = 0x00010012u,
    TAG_CONTROL_AE_AVAILABLE_MODES           = 0x00010013u,
    TAG_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES = 0x00010014u,
    TAG_CONTROL_AE_COMPENSATION_RANGE        = 0x00010015u,
    TAG_CONTROL_AE_COMPENSATION_STEP         = 0x00010016u,
    TAG_CONTROL_AF_AVAILABLE_MODES           = 0x00010017u,
    TAG_CONTROL_AVAILABLE_EFFECTS            = 0x00010018u,
    TAG_CONTROL_AVAILABLE_SCENE_MODES        = 0x00010019u,
    TAG_CONTROL_AVAILABLE_VIDEO_STABILIZATION_MODES = 0x0001001au,
    TAG_CONTROL_AWB_AVAILABLE_MODES          = 0x0001001bu,
    TAG_CONTROL_MAX_REGIONS                  = 0x0001001cu,
    TAG_CONTROL_AE_STATE                     = 0x0001001fu,
    TAG_CONTROL_AF_STATE                     = 0x00010020u,
    TAG_CONTROL_AWB_STATE                    = 0x00010022u,
    TAG_CONTROL_AVAILABLE_MODES              = 0x00010026u,

    // ANDROID_FLASH (section 4 << 16)
    TAG_FLASH_MODE                           = 0x00040002u,
    TAG_FLASH_STATE                          = 0x00040005u,

    // ANDROID_FLASH_INFO (section 5 << 16)
    TAG_FLASH_INFO_AVAILABLE                 = 0x00050000u,

    // ANDROID_JPEG (section 7 << 16)
    TAG_JPEG_ORIENTATION                     = 0x00070003u,
    TAG_JPEG_QUALITY                         = 0x00070004u,
    TAG_JPEG_THUMBNAIL_QUALITY               = 0x00070005u,
    TAG_JPEG_THUMBNAIL_SIZE                  = 0x00070006u,
    TAG_JPEG_AVAILABLE_THUMBNAIL_SIZES       = 0x00070007u,
    TAG_JPEG_MAX_SIZE                        = 0x00070008u,

    // ANDROID_LENS (section 8 << 16)
    TAG_LENS_APERTURE                        = 0x00080000u,
    TAG_LENS_FACING                          = 0x00080005u,
    TAG_LENS_FOCAL_LENGTH                    = 0x00080002u,
    TAG_LENS_FOCUS_DISTANCE                  = 0x00080003u,
    TAG_LENS_STATE                           = 0x00080009u,

    // ANDROID_LENS_INFO (section 9 << 16)
    TAG_LENS_INFO_AVAILABLE_APERTURES        = 0x00090000u,
    TAG_LENS_INFO_AVAILABLE_FOCAL_LENGTHS    = 0x00090002u,
    TAG_LENS_INFO_MINIMUM_FOCUS_DISTANCE     = 0x00090005u,

    // ANDROID_REQUEST (section 12 << 16)
    TAG_REQUEST_MAX_NUM_OUTPUT_STREAMS       = 0x000c0006u,
    TAG_REQUEST_PIPELINE_MAX_DEPTH           = 0x000c000au,
    TAG_REQUEST_PARTIAL_RESULT_COUNT         = 0x000c000bu,
    TAG_REQUEST_AVAILABLE_CAPABILITIES       = 0x000c000cu,
    TAG_REQUEST_AVAILABLE_REQUEST_KEYS       = 0x000c000du,
    TAG_REQUEST_AVAILABLE_RESULT_KEYS        = 0x000c000eu,
    TAG_REQUEST_AVAILABLE_CHARACTERISTICS_KEYS = 0x000c000fu,

    // ANDROID_SCALER (section 13 << 16)
    TAG_SCALER_CROP_REGION                   = 0x000d0000u,
    TAG_SCALER_AVAILABLE_MAX_DIGITAL_ZOOM    = 0x000d0004u,
    TAG_SCALER_AVAILABLE_STREAM_CONFIGURATIONS = 0x000d000au,
    TAG_SCALER_AVAILABLE_MIN_FRAME_DURATIONS = 0x000d000bu,
    TAG_SCALER_AVAILABLE_STALL_DURATIONS     = 0x000d000cu,
    TAG_SCALER_CROPPING_TYPE                 = 0x000d000du,

    // ANDROID_SENSOR (section 14 << 16)
    TAG_SENSOR_EXPOSURE_TIME                 = 0x000e0000u,
    TAG_SENSOR_FRAME_DURATION                = 0x000e0001u,
    TAG_SENSOR_SENSITIVITY                   = 0x000e0002u,
    TAG_SENSOR_REFERENCE_ILLUMINANT1         = 0x000e0003u,
    TAG_SENSOR_REFERENCE_ILLUMINANT2         = 0x000e0004u,
    TAG_SENSOR_CALIBRATION_TRANSFORM1        = 0x000e0005u,
    TAG_SENSOR_CALIBRATION_TRANSFORM2        = 0x000e0006u,
    TAG_SENSOR_COLOR_TRANSFORM1              = 0x000e0007u,
    TAG_SENSOR_COLOR_TRANSFORM2              = 0x000e0008u,
    TAG_SENSOR_FORWARD_MATRIX1               = 0x000e0009u,
    TAG_SENSOR_FORWARD_MATRIX2               = 0x000e000au,
    TAG_SENSOR_BLACK_LEVEL_PATTERN           = 0x000e000cu,
    TAG_SENSOR_TIMESTAMP                     = 0x000e0010u,
    TAG_SENSOR_ORIENTATION                   = 0x000e000eu,
    TAG_SENSOR_NOISE_PROFILE                 = 0x000e0013u,

    // ANDROID_SENSOR_INFO (section 15 << 16)
    TAG_SENSOR_INFO_ACTIVE_ARRAY_SIZE        = 0x000f0000u,
    TAG_SENSOR_INFO_SENSITIVITY_RANGE        = 0x000f0001u,
    TAG_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT = 0x000f0002u,
    TAG_SENSOR_INFO_EXPOSURE_TIME_RANGE      = 0x000f0003u,
    TAG_SENSOR_INFO_MAX_FRAME_DURATION       = 0x000f0004u,
    TAG_SENSOR_INFO_PHYSICAL_SIZE            = 0x000f0005u,
    TAG_SENSOR_INFO_PIXEL_ARRAY_SIZE         = 0x000f0006u,
    TAG_SENSOR_INFO_WHITE_LEVEL              = 0x000f0007u,
    TAG_SENSOR_INFO_TIMESTAMP_SOURCE         = 0x000f0008u,

    // ANDROID_STATISTICS (section 17 << 16)
    TAG_STATISTICS_FACE_DETECT_MODE          = 0x00110000u,
    TAG_STATISTICS_INFO_AVAILABLE_FACE_DETECT_MODES = 0x00120000u,
    TAG_STATISTICS_INFO_MAX_FACE_COUNT       = 0x00120002u,

    // ANDROID_SYNC (section 23 << 16)
    TAG_SYNC_MAX_LATENCY                     = 0x00170001u,

    // ANDROID_INFO (section 24 << 16)
    TAG_INFO_SUPPORTED_HARDWARE_LEVEL        = 0x00150000u,
};

// Android image format constants used in SCALER_AVAILABLE_STREAM_CONFIGURATIONS
constexpr int32_t kFmtRawSensor            = 0x20;   // HAL_PIXEL_FORMAT_RAW16
constexpr int32_t kFmtBlob                 = 0x21;   // HAL_PIXEL_FORMAT_BLOB (JPEG)
constexpr int32_t kFmtImplementationDefined = 0x22;  // HAL_PIXEL_FORMAT_IMPLEMENTATION_DEFINED
constexpr int32_t kFmtYCbCr420_888         = 0x23;   // HAL_PIXEL_FORMAT_YCbCr_420_888

// AOSP camera_metadata_t header (32 bytes, 8-byte aligned)
// Matches system/media/camera/src/camera_metadata.c
struct alignas(8) CameraMetadataHeader {
    uint32_t size;              // Total size in bytes
    uint32_t version;           // CURRENT_METADATA_VERSION = 1
    uint32_t flags;             // FLAG_SORTED = 0x00000001
    uint32_t entry_count;       // Number of entries populated
    uint32_t entry_capacity;    // Capacity of entry array
    uint32_t entries_start;     // Offset from start of header to first entry
    uint32_t data_count;        // Bytes used in data section
    uint32_t data_capacity;     // Capacity of data section in bytes
    uint32_t data_start;        // Offset from start of header to data section
    uint32_t padding;           // Align header to 8 bytes (total 40 bytes? AOSP uses 40 bytes + 4? Let's check!)
};

// AOSP camera_metadata_buffer_entry_t is 16 bytes:
//   uint32_t tag;
//   uint32_t count;
//   union { uint32_t offset; uint8_t value[4]; } data;
//   uint8_t  type;
//   uint8_t  reserved[3];
struct CameraMetadataEntryRaw {
    uint32_t tag;
    uint32_t count;
    union {
        uint32_t offset;
        uint8_t  value[4];
    } data;
    uint8_t  type;
    uint8_t  reserved[3];
};

static_assert(sizeof(CameraMetadataEntryRaw) == 16, "entry size must match AOSP layout");

// In AOSP camera_metadata.c:
//   struct camera_metadata {
//     metadata_size_t          size;           // 0
//     uint32_t                 version;        // 4
//     uint32_t                 flags;          // 8
//     metadata_size_t          entry_count;    // 12
//     metadata_size_t          entry_capacity; // 16
//     metadata_uptrdiff_t      entries_start;  // 20
//     metadata_size_t          data_count;     // 24
//     metadata_size_t          data_capacity;  // 28
//     metadata_uptrdiff_t      data_start;     // 32
//     uint32_t                 padding;        // 36 (for 8-byte alignment)
//     metadata_vendor_id_t     vendor_id;      // 40 (uint64_t)
//   }; -> sizeof == 48 bytes
struct alignas(8) AospCameraMetadataHeader {
    uint32_t size;
    uint32_t version;
    uint32_t flags;
    uint32_t entry_count;
    uint32_t entry_capacity;
    uint32_t entries_start;
    uint32_t data_count;
    uint32_t data_capacity;
    uint32_t data_start;
    uint32_t padding;
    uint64_t vendor_id;
};

static_assert(sizeof(AospCameraMetadataHeader) == 48, "AOSP camera_metadata_t header must be 48 bytes");

constexpr uint32_t kMetadataVersion = 1u;
constexpr uint32_t kMetadataFlagSorted = 0x00000001u;
constexpr uint64_t kInvalidVendorId = UINT64_MAX;
constexpr size_t   kMetadataAlignment = 8u;

size_t metadata_type_size(uint8_t type);

class CameraMetadataBuilder {
public:
    CameraMetadataBuilder() = default;

    // Duplicate tags replace the previous entry.
    void set_u8(uint32_t tag, const uint8_t* data, size_t count);
    void set_i32(uint32_t tag, const int32_t* data, size_t count);
    void set_f32(uint32_t tag, const float* data, size_t count);
    void set_i64(uint32_t tag, const int64_t* data, size_t count);
    void set_d64(uint32_t tag, const double* data, size_t count);
    void set_rational(uint32_t tag, const MetadataRational* data, size_t count);

    void set_u8(uint32_t tag, uint8_t v) { set_u8(tag, &v, 1); }
    void set_i32(uint32_t tag, int32_t v) { set_i32(tag, &v, 1); }
    void set_f32(uint32_t tag, float v) { set_f32(tag, &v, 1); }
    void set_i64(uint32_t tag, int64_t v) { set_i64(tag, &v, 1); }

    void set_u8(uint32_t tag, const std::vector<uint8_t>& v) {
        if (!v.empty()) set_u8(tag, v.data(), v.size());
    }
    void set_i32(uint32_t tag, const std::vector<int32_t>& v) {
        if (!v.empty()) set_i32(tag, v.data(), v.size());
    }
    void set_f32(uint32_t tag, const std::vector<float>& v) {
        if (!v.empty()) set_f32(tag, v.data(), v.size());
    }
    void set_i64(uint32_t tag, const std::vector<int64_t>& v) {
        if (!v.empty()) set_i64(tag, v.data(), v.size());
    }
    void set_d64(uint32_t tag, const std::vector<double>& v) {
        if (!v.empty()) set_d64(tag, v.data(), v.size());
    }
    void set_rational(uint32_t tag, const std::vector<MetadataRational>& v) {
        if (!v.empty()) set_rational(tag, v.data(), v.size());
    }

    size_t entry_count() const { return entries_.size(); }

    // Serializes into AOSP camera_metadata_t binary layout with sorted entries
    // and 8-byte aligned sections/data.
    std::vector<uint8_t> build() const;

private:
    struct PendingEntry {
        uint32_t tag = 0;
        uint8_t  type = 0;
        uint32_t count = 0;
        std::vector<uint8_t> bytes;
    };

    void set_raw(uint32_t tag, uint8_t type, uint32_t count, const void* data);
    std::vector<PendingEntry> entries_;
};

struct ParsedMetadataEntry {
    uint32_t tag = 0;
    uint8_t  type = 0;
    uint32_t count = 0;
    std::vector<uint8_t> bytes;
};

// Validates a serialized camera_metadata_t binary buffer (header fields,
// alignment, sorted tags, inline vs offset bounds, no overflow).
bool validate_camera_metadata(const uint8_t* data, size_t size, std::string* err = nullptr);

// Reads all entries from a validated camera_metadata_t buffer.
bool parse_camera_metadata(const uint8_t* data, size_t size,
                           std::vector<ParsedMetadataEntry>& out_entries,
                           std::string* err = nullptr);

// Looks up a single tag via binary search (requires sorted buffer).
bool find_metadata_entry(const uint8_t* data, size_t size, uint32_t tag,
                         ParsedMetadataEntry& out_entry);

// Helper: returns true if info has the RAW capability AND all required RAW static keys.
bool camera_has_complete_raw(const CameraInfo& info);

// Builds static CameraCharacteristics metadata blob from host CameraInfo.
std::vector<uint8_t> build_characteristics_metadata(const CameraInfo& info);

// Builds default CaptureRequest metadata for a RequestTemplate (1=PREVIEW, 2=STILL, 3=VIDEO_RECORD, etc.).
std::vector<uint8_t> build_request_template_metadata(int32_t template_id, const CameraInfo& info);

// Builds CaptureResult metadata from a host CapturedFrame.
std::vector<uint8_t> build_capture_result_metadata(const CapturedFrame& frame,
                                                   const CaptureRequest& req,
                                                   const CameraInfo& info);

// Extracts CaptureRequest control overrides from a serialized camera_metadata_t request parcel.
void extract_request_controls(const uint8_t* data, size_t size, CaptureRequest& out_req);

}  // namespace vine::camera
