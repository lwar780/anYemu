/*
 * camera_metadata_builder.cpp — AOSP camera_metadata_t binary serializer,
 * validator, reader, and characteristics/request/result builders.
 */
#include "camera_metadata_builder.h"

#include <algorithm>
#include <cstring>

namespace vine::camera {

namespace {

size_t align_up(size_t val, size_t alignment) {
    if (alignment <= 1) return val;
    const size_t rem = val % alignment;
    return rem == 0 ? val : val + (alignment - rem);
}

uint8_t facing_name_to_u8(const std::string& s) {
    if (s == "front")    return 0;  // ANDROID_LENS_FACING_FRONT
    if (s == "back")     return 1;  // ANDROID_LENS_FACING_BACK
    if (s == "external") return 2;  // ANDROID_LENS_FACING_EXTERNAL
    return 1;
}

uint8_t hw_level_name_to_u8(const std::string& s) {
    if (s == "limited")  return 0;  // LIMITED
    if (s == "full")     return 1;  // FULL
    if (s == "legacy")   return 2;  // LEGACY
    if (s == "level_3")  return 3;  // LEVEL_3
    if (s == "external") return 4;  // EXTERNAL
    return 0;
}

int32_t format_name_to_hal(const std::string& s) {
    if (s == "RAW_SENSOR" || s == "RAW16") return kFmtRawSensor;
    if (s == "JPEG" || s == "BLOB")        return kFmtBlob;
    if (s == "IMPLEMENTATION_DEFINED")     return kFmtImplementationDefined;
    if (s == "YUV_420_888")                return kFmtYCbCr420_888;
    return 0;
}

std::vector<MetadataRational> ints_to_rationals(const std::vector<int32_t>& ints) {
    std::vector<MetadataRational> out;
    out.reserve(ints.size() / 2);
    for (size_t i = 0; i + 1 < ints.size(); i += 2) {
        MetadataRational r{};
        r.numerator = ints[i];
        r.denominator = ints[i + 1] != 0 ? ints[i + 1] : 1;
        out.push_back(r);
    }
    return out;
}

bool has_raw_capability(const CameraInfo& info) {
    for (const auto& c : info.capabilities) {
        if (c == "raw" || c == "RAW") return true;
    }
    for (uint8_t id : info.capability_ids) {
        if (id == 3) return true;  // ANDROID_REQUEST_AVAILABLE_CAPABILITIES_RAW
    }
    return false;
}

bool has_capability_id(const CameraInfo& info, uint8_t target) {
    for (uint8_t id : info.capability_ids) {
        if (id == target) return true;
    }
    return false;
}

}  // namespace

size_t metadata_type_size(uint8_t type) {
    switch (type) {
        case TYPE_BYTE:     return 1;
        case TYPE_INT32:    return 4;
        case TYPE_FLOAT:    return 4;
        case TYPE_INT64:    return 8;
        case TYPE_DOUBLE:   return 8;
        case TYPE_RATIONAL: return 8;
        default:            return 0;
    }
}

void CameraMetadataBuilder::set_raw(uint32_t tag, uint8_t type, uint32_t count, const void* data) {
    const size_t elem_sz = metadata_type_size(type);
    if (elem_sz == 0) return;
    const size_t nbytes = elem_sz * static_cast<size_t>(count);

    PendingEntry pe;
    pe.tag = tag;
    pe.type = type;
    pe.count = count;
    if (nbytes > 0 && data) {
        pe.bytes.resize(nbytes);
        std::memcpy(pe.bytes.data(), data, nbytes);
    }

    for (auto& existing : entries_) {
        if (existing.tag == tag) {
            existing = std::move(pe);
            return;
        }
    }
    entries_.push_back(std::move(pe));
}

void CameraMetadataBuilder::set_u8(uint32_t tag, const uint8_t* data, size_t count) {
    set_raw(tag, TYPE_BYTE, static_cast<uint32_t>(count), data);
}
void CameraMetadataBuilder::set_i32(uint32_t tag, const int32_t* data, size_t count) {
    set_raw(tag, TYPE_INT32, static_cast<uint32_t>(count), data);
}
void CameraMetadataBuilder::set_f32(uint32_t tag, const float* data, size_t count) {
    set_raw(tag, TYPE_FLOAT, static_cast<uint32_t>(count), data);
}
void CameraMetadataBuilder::set_i64(uint32_t tag, const int64_t* data, size_t count) {
    set_raw(tag, TYPE_INT64, static_cast<uint32_t>(count), data);
}
void CameraMetadataBuilder::set_d64(uint32_t tag, const double* data, size_t count) {
    set_raw(tag, TYPE_DOUBLE, static_cast<uint32_t>(count), data);
}
void CameraMetadataBuilder::set_rational(uint32_t tag, const MetadataRational* data, size_t count) {
    set_raw(tag, TYPE_RATIONAL, static_cast<uint32_t>(count), data);
}

std::vector<uint8_t> CameraMetadataBuilder::build() const {
    // Sort entries ascending by tag (required for AOSP binary search).
    std::vector<const PendingEntry*> sorted;
    sorted.reserve(entries_.size());
    for (const auto& e : entries_) {
        sorted.push_back(&e);
    }
    std::sort(sorted.begin(), sorted.end(), [](const PendingEntry* a, const PendingEntry* b) {
        return a->tag < b->tag;
    });

    const size_t entries_start = align_up(sizeof(AospCameraMetadataHeader), kMetadataAlignment);
    const size_t entries_bytes = sorted.size() * sizeof(CameraMetadataEntryRaw);
    const size_t data_start = align_up(entries_start + entries_bytes, kMetadataAlignment);

    // Precompute data offsets with per-type alignment.
    std::vector<uint32_t> offsets(sorted.size(), 0);
    size_t data_cursor = 0;
    for (size_t i = 0; i < sorted.size(); ++i) {
        const size_t nbytes = sorted[i]->bytes.size();
        if (nbytes > 4) {
            // AOSP validate_camera_metadata_structure() requires every out-of-line
            // entry's data to be aligned to DATA_ALIGNMENT (8) and its data size
            // padded to a multiple of 8 (camera_metadata.c: ALIGN_TO(data_bytes, 8)).
            data_cursor = align_up(data_cursor, kMetadataAlignment);
            offsets[i] = static_cast<uint32_t>(data_cursor);
            data_cursor += align_up(nbytes, kMetadataAlignment);
        }
    }
    const size_t data_capacity = align_up(data_cursor, kMetadataAlignment);
    const size_t total_size = data_start + data_capacity;

    std::vector<uint8_t> out(total_size, 0);

    AospCameraMetadataHeader hdr{};
    hdr.size = static_cast<uint32_t>(total_size);
    hdr.version = kMetadataVersion;
    hdr.flags = kMetadataFlagSorted;
    hdr.entry_count = static_cast<uint32_t>(sorted.size());
    hdr.entry_capacity = static_cast<uint32_t>(sorted.size());
    hdr.entries_start = static_cast<uint32_t>(entries_start);
    hdr.data_count = static_cast<uint32_t>(data_cursor);
    hdr.data_capacity = static_cast<uint32_t>(data_capacity);
    hdr.data_start = static_cast<uint32_t>(data_start);
    hdr.padding = 0;
    hdr.vendor_id = kInvalidVendorId;
    std::memcpy(out.data(), &hdr, sizeof(hdr));

    for (size_t i = 0; i < sorted.size(); ++i) {
        const PendingEntry* pe = sorted[i];
        CameraMetadataEntryRaw raw{};
        raw.tag = pe->tag;
        raw.count = pe->count;
        raw.type = pe->type;
        const size_t nbytes = pe->bytes.size();
        if (nbytes <= 4) {
            if (nbytes > 0) {
                std::memcpy(raw.data.value, pe->bytes.data(), nbytes);
            }
        } else {
            raw.data.offset = offsets[i];
            std::memcpy(out.data() + data_start + offsets[i], pe->bytes.data(), nbytes);
        }
        std::memcpy(out.data() + entries_start + i * sizeof(CameraMetadataEntryRaw),
                    &raw, sizeof(raw));
    }

    return out;
}

bool validate_camera_metadata(const uint8_t* data, size_t size, std::string* err) {
    if (!data || size < sizeof(AospCameraMetadataHeader)) {
        if (err) *err = "metadata buffer smaller than header";
        return false;
    }
    AospCameraMetadataHeader hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (hdr.version != kMetadataVersion) {
        if (err) *err = "unsupported metadata version";
        return false;
    }
    if (hdr.size != size) {
        if (err) *err = "metadata header size mismatch";
        return false;
    }
    if (hdr.entry_count > hdr.entry_capacity) {
        if (err) *err = "entry_count exceeds entry_capacity";
        return false;
    }
    if (hdr.data_count > hdr.data_capacity) {
        if (err) *err = "data_count exceeds data_capacity";
        return false;
    }
    if ((hdr.entries_start % kMetadataAlignment) != 0 ||
        hdr.entries_start < sizeof(AospCameraMetadataHeader)) {
        if (err) *err = "misaligned or invalid entries_start";
        return false;
    }
    const size_t entries_bytes = static_cast<size_t>(hdr.entry_capacity) * sizeof(CameraMetadataEntryRaw);
    if (entries_bytes > size || hdr.entries_start > size - entries_bytes) {
        if (err) *err = "entries section out of bounds";
        return false;
    }
    if ((hdr.data_start % kMetadataAlignment) != 0 ||
        hdr.data_start < hdr.entries_start + entries_bytes) {
        if (err) *err = "misaligned or overlapping data_start";
        return false;
    }
    if (hdr.data_capacity > size || hdr.data_start > size - hdr.data_capacity) {
        if (err) *err = "data section out of bounds";
        return false;
    }

    const bool expect_sorted = (hdr.flags & kMetadataFlagSorted) != 0;
    uint32_t prev_tag = 0;
    for (uint32_t i = 0; i < hdr.entry_count; ++i) {
        CameraMetadataEntryRaw raw{};
        std::memcpy(&raw, data + hdr.entries_start + static_cast<size_t>(i) * sizeof(raw), sizeof(raw));
        if (expect_sorted && i > 0 && raw.tag <= prev_tag) {
            if (err) *err = "metadata entries not strictly sorted ascending by tag";
            return false;
        }
        prev_tag = raw.tag;
        const size_t elem_sz = metadata_type_size(raw.type);
        if (elem_sz == 0) {
            if (err) *err = "invalid metadata entry type";
            return false;
        }
        if (raw.count > SIZE_MAX / elem_sz) {
            if (err) *err = "metadata entry byte size overflow";
            return false;
        }
        const size_t nbytes = elem_sz * static_cast<size_t>(raw.count);
        if (nbytes > 4) {
            if ((raw.data.offset % kMetadataAlignment) != 0) {
                if (err) *err = "metadata entry data offset misaligned";
                return false;
            }
            const size_t padded = align_up(nbytes, kMetadataAlignment);
            if (raw.data.offset > hdr.data_count ||
                padded > static_cast<size_t>(hdr.data_count) - raw.data.offset) {
                if (err) *err = "metadata entry data out of bounds";
                return false;
            }
        }
    }
    return true;
}

bool parse_camera_metadata(const uint8_t* data, size_t size,
                           std::vector<ParsedMetadataEntry>& out_entries,
                           std::string* err) {
    out_entries.clear();
    if (!validate_camera_metadata(data, size, err)) return false;

    AospCameraMetadataHeader hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    out_entries.reserve(hdr.entry_count);

    for (uint32_t i = 0; i < hdr.entry_count; ++i) {
        CameraMetadataEntryRaw raw{};
        std::memcpy(&raw, data + hdr.entries_start + static_cast<size_t>(i) * sizeof(raw), sizeof(raw));
        const size_t nbytes = metadata_type_size(raw.type) * static_cast<size_t>(raw.count);
        ParsedMetadataEntry pe;
        pe.tag = raw.tag;
        pe.type = raw.type;
        pe.count = raw.count;
        if (nbytes > 0) {
            pe.bytes.resize(nbytes);
            if (nbytes <= 4) {
                std::memcpy(pe.bytes.data(), raw.data.value, nbytes);
            } else {
                std::memcpy(pe.bytes.data(), data + hdr.data_start + raw.data.offset, nbytes);
            }
        }
        out_entries.push_back(std::move(pe));
    }
    return true;
}

bool find_metadata_entry(const uint8_t* data, size_t size, uint32_t tag,
                         ParsedMetadataEntry& out_entry) {
    if (!validate_camera_metadata(data, size, nullptr)) return false;

    AospCameraMetadataHeader hdr{};
    std::memcpy(&hdr, data, sizeof(hdr));
    if (hdr.entry_count == 0) return false;

    int32_t lo = 0;
    int32_t hi = static_cast<int32_t>(hdr.entry_count) - 1;
    while (lo <= hi) {
        const int32_t mid = lo + (hi - lo) / 2;
        CameraMetadataEntryRaw raw{};
        std::memcpy(&raw, data + hdr.entries_start + static_cast<size_t>(mid) * sizeof(raw), sizeof(raw));
        if (raw.tag == tag) {
            const size_t nbytes = metadata_type_size(raw.type) * static_cast<size_t>(raw.count);
            out_entry.tag = raw.tag;
            out_entry.type = raw.type;
            out_entry.count = raw.count;
            out_entry.bytes.resize(nbytes);
            if (nbytes > 0) {
                if (nbytes <= 4) {
                    std::memcpy(out_entry.bytes.data(), raw.data.value, nbytes);
                } else {
                    std::memcpy(out_entry.bytes.data(), data + hdr.data_start + raw.data.offset, nbytes);
                }
            }
            return true;
        }
        if (raw.tag < tag) lo = mid + 1;
        else hi = mid - 1;
    }
    return false;
}

bool camera_has_complete_raw(const CameraInfo& info) {
    if (!has_raw_capability(info)) return false;
    const auto& r = info.raw;
    return r.has_color_filter_arrangement &&
           r.has_white_level &&
           r.black_level_pattern.size() == 4 &&
           r.has_ref_illuminant1 &&
           r.color_transform1.size() == 18 &&
           r.calibration_transform1.size() == 18 &&
           r.forward_matrix1.size() == 18 &&
           !r.noise_profile.empty();
}

std::vector<uint8_t> build_characteristics_metadata(const CameraInfo& info) {
    CameraMetadataBuilder b;
    const bool emit_raw = camera_has_complete_raw(info);

    // Core identity
    b.set_u8(TAG_LENS_FACING, facing_name_to_u8(info.facing));
    b.set_i32(TAG_SENSOR_ORIENTATION, info.sensor_orientation);
    b.set_u8(TAG_INFO_SUPPORTED_HARDWARE_LEVEL, hw_level_name_to_u8(info.hardware_level));
    b.set_u8(TAG_FLASH_INFO_AVAILABLE, info.flash_available ? 1 : 0);

    // Capabilities — strip RAW if incomplete
    std::vector<uint8_t> caps;
    if (!info.capability_ids.empty()) {
        for (uint8_t c : info.capability_ids) {
            if (c == 3 && !emit_raw) continue;
            // LOGICAL_MULTI_CAMERA (11) makes the framework read
            // LOGICAL_MULTI_CAMERA_PHYSICAL_IDS (CameraMetadataNative.
            // getPhysicalCameraIds). The host camera's capability list
            // carries it but the guest HAL never lists physical ids, so
            // CameraX (ExtensionManager) NPEs on the null array.
            if (c == 11) continue;
            caps.push_back(c);
        }
    } else if (!info.capabilities.empty()) {
        for (const auto& name : info.capabilities) {
            if (name == "backward_compatible") caps.push_back(0);
            else if (name == "manual_sensor") caps.push_back(1);
            else if (name == "manual_post_processing") caps.push_back(2);
            else if (name == "raw") {
                if (emit_raw) caps.push_back(3);
            } else if (name == "burst_capture") caps.push_back(6);
            else if (name == "read_sensor_settings") caps.push_back(5);
        }
    }
    if (caps.empty()) {
        caps.push_back(0);  // BACKWARD_COMPATIBLE
    }
    std::sort(caps.begin(), caps.end());
    caps.erase(std::unique(caps.begin(), caps.end()), caps.end());
    b.set_u8(TAG_REQUEST_AVAILABLE_CAPABILITIES, caps);

    // Geometry / optics
    if (info.active_array.size() == 4) {
        b.set_i32(TAG_SENSOR_INFO_ACTIVE_ARRAY_SIZE, info.active_array);
    }
    if (info.pixel_array.size() == 2) {
        b.set_i32(TAG_SENSOR_INFO_PIXEL_ARRAY_SIZE, info.pixel_array);
    }
    if (info.physical_size_mm.size() == 2) {
        b.set_f32(TAG_SENSOR_INFO_PHYSICAL_SIZE, info.physical_size_mm);
    }
    if (!info.focal_lengths.empty()) {
        b.set_f32(TAG_LENS_INFO_AVAILABLE_FOCAL_LENGTHS, info.focal_lengths);
    }
    if (!info.apertures.empty()) {
        b.set_f32(TAG_LENS_INFO_AVAILABLE_APERTURES, info.apertures);
    }
    b.set_f32(TAG_LENS_INFO_MINIMUM_FOCUS_DISTANCE, info.minimum_focus_distance);

    // Stream configurations, min frame durations, stall durations
    std::vector<int32_t> stream_cfgs;
    std::vector<int64_t> min_durs;
    std::vector<int64_t> stall_durs;
    for (const auto& s : info.streams) {
        const int32_t fmt = format_name_to_hal(s.format);
        if (fmt == 0 || s.width <= 0 || s.height <= 0) continue;
        if (fmt == kFmtRawSensor && !emit_raw) continue;

        auto emit_one = [&](int32_t f) {
            stream_cfgs.push_back(f);
            stream_cfgs.push_back(s.width);
            stream_cfgs.push_back(s.height);
            stream_cfgs.push_back(0);  // OUTPUT

            min_durs.push_back(static_cast<int64_t>(f));
            min_durs.push_back(static_cast<int64_t>(s.width));
            min_durs.push_back(static_cast<int64_t>(s.height));
            min_durs.push_back(s.min_frame_duration_ns > 0 ? s.min_frame_duration_ns : 33333333LL);

            stall_durs.push_back(static_cast<int64_t>(f));
            stall_durs.push_back(static_cast<int64_t>(s.width));
            stall_durs.push_back(static_cast<int64_t>(s.height));
            stall_durs.push_back(s.stall_duration_ns >= 0 ? s.stall_duration_ns : 0LL);
        };

        emit_one(fmt);
        if (fmt == kFmtYCbCr420_888) {
            emit_one(kFmtImplementationDefined);
        }
    }
    if (!stream_cfgs.empty()) {
        b.set_i32(TAG_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, stream_cfgs);
        b.set_i64(TAG_SCALER_AVAILABLE_MIN_FRAME_DURATIONS, min_durs);
        b.set_i64(TAG_SCALER_AVAILABLE_STALL_DURATIONS, stall_durs);
    }

    if (info.jpeg_max_size > 0) {
        b.set_i32(TAG_JPEG_MAX_SIZE, info.jpeg_max_size);
    }
    // Camera1 clients (Camera2-Parameters::initialize) require at least one
    // entry; 0x0 means "no thumbnail is available".
    {
        const int32_t thumb_sizes[] = {0, 0, 320, 240};
        b.set_i32(TAG_JPEG_AVAILABLE_THUMBNAIL_SIZES, thumb_sizes, 4);
    }

    // AE / AF / AWB / control modes and ranges
    if (!info.ae_available_modes.empty()) {
        b.set_u8(TAG_CONTROL_AE_AVAILABLE_MODES, info.ae_available_modes);
    } else {
        const uint8_t def_ae[] = {0, 1};  // OFF, ON
        b.set_u8(TAG_CONTROL_AE_AVAILABLE_MODES, def_ae, 2);
    }
    if (!info.ae_available_antibanding_modes.empty()) {
        b.set_u8(TAG_CONTROL_AE_AVAILABLE_ANTIBANDING_MODES, info.ae_available_antibanding_modes);
    } else {
        const uint8_t def_ab[] = {0, 3};  // OFF, AUTO
        b.set_u8(TAG_CONTROL_AE_AVAILABLE_ANTIBANDING_MODES, def_ab, 2);
    }
    if (!info.fps_ranges.empty()) {
        b.set_i32(TAG_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES, info.fps_ranges);
    }
    if (info.ae_compensation_range.size() == 2) {
        b.set_i32(TAG_CONTROL_AE_COMPENSATION_RANGE, info.ae_compensation_range);
    }
    if (info.has_ae_compensation_step) {
        MetadataRational step{info.ae_compensation_step_num, info.ae_compensation_step_den};
        b.set_rational(TAG_CONTROL_AE_COMPENSATION_STEP, &step, 1);
    }
    if (!info.af_available_modes.empty()) {
        b.set_u8(TAG_CONTROL_AF_AVAILABLE_MODES, info.af_available_modes);
    } else {
        const uint8_t def_af[] = {0};  // OFF
        b.set_u8(TAG_CONTROL_AF_AVAILABLE_MODES, def_af, 1);
    }
    if (!info.awb_available_modes.empty()) {
        b.set_u8(TAG_CONTROL_AWB_AVAILABLE_MODES, info.awb_available_modes);
    } else {
        const uint8_t def_awb[] = {1};  // AUTO
        b.set_u8(TAG_CONTROL_AWB_AVAILABLE_MODES, def_awb, 1);
    }
    if (!info.available_effects.empty()) {
        b.set_u8(TAG_CONTROL_AVAILABLE_EFFECTS, info.available_effects);
    } else {
        b.set_u8(TAG_CONTROL_AVAILABLE_EFFECTS, uint8_t{0});
    }
    if (!info.available_scene_modes.empty()) {
        b.set_u8(TAG_CONTROL_AVAILABLE_SCENE_MODES, info.available_scene_modes);
    } else {
        b.set_u8(TAG_CONTROL_AVAILABLE_SCENE_MODES, uint8_t{0});
    }
    if (info.max_regions.size() == 3) {
        b.set_i32(TAG_CONTROL_MAX_REGIONS, info.max_regions);
    }
    const uint8_t ctrl_modes[] = {0, 1};  // OFF, AUTO
    b.set_u8(TAG_CONTROL_AVAILABLE_MODES, ctrl_modes, 2);
    b.set_f32(TAG_SCALER_AVAILABLE_MAX_DIGITAL_ZOOM, info.max_digital_zoom >= 1.0f ? info.max_digital_zoom : 1.0f);
    b.set_u8(TAG_SCALER_CROPPING_TYPE, uint8_t{0});  // CENTER_ONLY

    // Sensor ranges
    if (info.sensitivity_range.size() == 2) {
        b.set_i32(TAG_SENSOR_INFO_SENSITIVITY_RANGE, info.sensitivity_range);
    }
    if (info.exposure_time_range.size() == 2) {
        b.set_i64(TAG_SENSOR_INFO_EXPOSURE_TIME_RANGE, info.exposure_time_range);
    }
    if (info.max_frame_duration_ns > 0) {
        b.set_i64(TAG_SENSOR_INFO_MAX_FRAME_DURATION, info.max_frame_duration_ns);
    }
    b.set_u8(TAG_SENSOR_INFO_TIMESTAMP_SOURCE, info.timestamp_source);

    // Pipeline / request metadata
    const int32_t max_streams[3] = {emit_raw ? 1 : 0, 2, 1};  // {raw, yuv/impl, jpeg}
    b.set_i32(TAG_REQUEST_MAX_NUM_OUTPUT_STREAMS, max_streams, 3);
    b.set_u8(TAG_REQUEST_PIPELINE_MAX_DEPTH, uint8_t{4});
    b.set_i32(TAG_REQUEST_PARTIAL_RESULT_COUNT, 1);
    b.set_i32(TAG_SYNC_MAX_LATENCY, 0);  // PER_FRAME_CONTROL or UNKNOWN (-1); 0=PER_FRAME_CONTROL
    b.set_u8(TAG_STATISTICS_INFO_AVAILABLE_FACE_DETECT_MODES, uint8_t{0});
    b.set_i32(TAG_STATISTICS_INFO_MAX_FACE_COUNT, 0);

    // RAW static keys — emitted strictly when capability + all required keys are present
    if (emit_raw) {
        const auto& r = info.raw;
        b.set_u8(TAG_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT, static_cast<uint8_t>(r.color_filter_arrangement));
        b.set_i32(TAG_SENSOR_INFO_WHITE_LEVEL, r.white_level);
        b.set_i32(TAG_SENSOR_BLACK_LEVEL_PATTERN, r.black_level_pattern);
        b.set_u8(TAG_SENSOR_REFERENCE_ILLUMINANT1, static_cast<uint8_t>(r.reference_illuminant1));
        if (r.has_ref_illuminant2) {
            b.set_u8(TAG_SENSOR_REFERENCE_ILLUMINANT2, static_cast<uint8_t>(r.reference_illuminant2));
        }
        b.set_rational(TAG_SENSOR_COLOR_TRANSFORM1, ints_to_rationals(r.color_transform1));
        if (r.color_transform2.size() == 18) {
            b.set_rational(TAG_SENSOR_COLOR_TRANSFORM2, ints_to_rationals(r.color_transform2));
        }
        b.set_rational(TAG_SENSOR_CALIBRATION_TRANSFORM1, ints_to_rationals(r.calibration_transform1));
        if (r.calibration_transform2.size() == 18) {
            b.set_rational(TAG_SENSOR_CALIBRATION_TRANSFORM2, ints_to_rationals(r.calibration_transform2));
        }
        b.set_rational(TAG_SENSOR_FORWARD_MATRIX1, ints_to_rationals(r.forward_matrix1));
        if (r.forward_matrix2.size() == 18) {
            b.set_rational(TAG_SENSOR_FORWARD_MATRIX2, ints_to_rationals(r.forward_matrix2));
        }
        b.set_d64(TAG_SENSOR_NOISE_PROFILE, r.noise_profile);
    }

    (void)has_capability_id;
    return b.build();
}

std::vector<uint8_t> build_request_template_metadata(int32_t template_id, const CameraInfo& info) {
    CameraMetadataBuilder b;
    // CONTROL_CAPTURE_INTENT matches RequestTemplate enum values (1=PREVIEW, 2=STILL, 3=VIDEO_RECORD, etc.)
    const uint8_t intent = (template_id >= 1 && template_id <= 6)
                               ? static_cast<uint8_t>(template_id)
                               : uint8_t{1};
    b.set_u8(TAG_CONTROL_CAPTURE_INTENT, intent);
    b.set_u8(TAG_CONTROL_MODE, uint8_t{1});  // AUTO
    b.set_u8(TAG_CONTROL_AE_MODE, static_cast<uint8_t>(template_id == 6 ? 0 : 1));
    b.set_u8(TAG_CONTROL_AE_ANTIBANDING_MODE, uint8_t{3});  // AUTO
    b.set_i32(TAG_CONTROL_AE_EXPOSURE_COMPENSATION, 0);
    b.set_u8(TAG_CONTROL_AE_LOCK, uint8_t{0});
    b.set_u8(TAG_CONTROL_AE_PRECAPTURE_TRIGGER, uint8_t{0});

    int32_t fps[2] = {30, 30};
    if (info.fps_ranges.size() >= 2) {
        fps[0] = info.fps_ranges[0];
        fps[1] = info.fps_ranges[1];
    }
    b.set_i32(TAG_CONTROL_AE_TARGET_FPS_RANGE, fps, 2);

    uint8_t af_mode = 0;
    for (uint8_t m : info.af_available_modes) {
        if (intent == 3 && m == 3) { af_mode = 3; break; }  // CONTINUOUS_VIDEO
        if (m == 4) { af_mode = 4; break; }                 // CONTINUOUS_PICTURE
        if (m == 1 && af_mode == 0) af_mode = 1;            // AUTO
    }
    b.set_u8(TAG_CONTROL_AF_MODE, af_mode);
    b.set_u8(TAG_CONTROL_AF_TRIGGER, uint8_t{0});
    b.set_u8(TAG_CONTROL_AWB_MODE, uint8_t{1});  // AUTO
    b.set_u8(TAG_CONTROL_AWB_LOCK, uint8_t{0});
    b.set_u8(TAG_CONTROL_EFFECT_MODE, uint8_t{0});
    b.set_u8(TAG_CONTROL_SCENE_MODE, uint8_t{0});
    b.set_u8(TAG_CONTROL_VIDEO_STABILIZATION_MODE, uint8_t{0});
    b.set_u8(TAG_FLASH_MODE, uint8_t{0});  // OFF
    b.set_u8(TAG_JPEG_QUALITY, uint8_t{95});
    b.set_i32(TAG_JPEG_ORIENTATION, info.sensor_orientation);
    b.set_u8(TAG_STATISTICS_FACE_DETECT_MODE, uint8_t{0});
    if (info.active_array.size() == 4) {
        b.set_i32(TAG_SCALER_CROP_REGION, info.active_array);
    }
    if (!info.focal_lengths.empty()) {
        b.set_f32(TAG_LENS_FOCAL_LENGTH, info.focal_lengths[0]);
    }
    if (!info.apertures.empty()) {
        b.set_f32(TAG_LENS_APERTURE, info.apertures[0]);
    }
    return b.build();
}

std::vector<uint8_t> build_capture_result_metadata(const CapturedFrame& frame,
                                                   const CaptureRequest& req,
                                                   const CameraInfo& info) {
    CameraMetadataBuilder b;
    b.set_i64(TAG_SENSOR_TIMESTAMP, frame.timestamp_ns);
    if (frame.exposure_time_ns > 0) {
        b.set_i64(TAG_SENSOR_EXPOSURE_TIME, frame.exposure_time_ns);
    }
    if (frame.sensitivity > 0) {
        b.set_i32(TAG_SENSOR_SENSITIVITY, frame.sensitivity);
    }
    b.set_u8(TAG_CONTROL_AE_MODE, req.ae_mode >= 0 ? static_cast<uint8_t>(req.ae_mode) : uint8_t{1});
    b.set_u8(TAG_CONTROL_AE_STATE, frame.ae_state >= 0 ? static_cast<uint8_t>(frame.ae_state) : uint8_t{2});  // CONVERGED
    b.set_u8(TAG_CONTROL_AF_MODE, req.af_mode >= 0 ? static_cast<uint8_t>(req.af_mode) : uint8_t{0});
    b.set_u8(TAG_CONTROL_AF_STATE, frame.af_state >= 0 ? static_cast<uint8_t>(frame.af_state) : uint8_t{0});
    b.set_u8(TAG_CONTROL_AWB_STATE, uint8_t{2});  // CONVERGED
    b.set_u8(TAG_FLASH_MODE, req.flash_mode >= 0 ? static_cast<uint8_t>(req.flash_mode) : uint8_t{0});
    b.set_u8(TAG_FLASH_STATE, frame.flash_state >= 0 ? static_cast<uint8_t>(frame.flash_state) : uint8_t{0});
    if (frame.focus_distance >= 0.0f) {
        b.set_f32(TAG_LENS_FOCUS_DISTANCE, frame.focus_distance);
    }
    b.set_u8(TAG_LENS_STATE, uint8_t{0});  // STATIONARY
    if (!info.focal_lengths.empty()) {
        b.set_f32(TAG_LENS_FOCAL_LENGTH, info.focal_lengths[0]);
    }
    if (req.jpeg_quality >= 1 && req.jpeg_quality <= 100) {
        b.set_u8(TAG_JPEG_QUALITY, static_cast<uint8_t>(req.jpeg_quality));
    }
    return b.build();
}

void extract_request_controls(const uint8_t* data, size_t size, CaptureRequest& out_req) {
    if (!data || size == 0) return;
    ParsedMetadataEntry e;
    if (find_metadata_entry(data, size, TAG_SENSOR_EXPOSURE_TIME, e) &&
        e.type == TYPE_INT64 && e.bytes.size() >= 8) {
        int64_t v = 0;
        std::memcpy(&v, e.bytes.data(), sizeof(v));
        if (v > 0) out_req.exposure_time_ns = v;
    }
    if (find_metadata_entry(data, size, TAG_SENSOR_SENSITIVITY, e) &&
        e.type == TYPE_INT32 && e.bytes.size() >= 4) {
        int32_t v = 0;
        std::memcpy(&v, e.bytes.data(), sizeof(v));
        if (v > 0) out_req.sensitivity = v;
    }
    if (find_metadata_entry(data, size, TAG_JPEG_QUALITY, e) &&
        e.type == TYPE_BYTE && !e.bytes.empty()) {
        out_req.jpeg_quality = static_cast<int32_t>(e.bytes[0]);
    }
    if (find_metadata_entry(data, size, TAG_CONTROL_AE_MODE, e) &&
        e.type == TYPE_BYTE && !e.bytes.empty()) {
        out_req.ae_mode = static_cast<int32_t>(e.bytes[0]);
    }
    if (find_metadata_entry(data, size, TAG_CONTROL_AF_MODE, e) &&
        e.type == TYPE_BYTE && !e.bytes.empty()) {
        out_req.af_mode = static_cast<int32_t>(e.bytes[0]);
    }
    if (find_metadata_entry(data, size, TAG_LENS_FOCUS_DISTANCE, e) &&
        e.type == TYPE_FLOAT && e.bytes.size() >= 4) {
        float v = -1.0f;
        std::memcpy(&v, e.bytes.data(), sizeof(v));
        if (v >= 0.0f) out_req.focus_distance = v;
    }
    if (find_metadata_entry(data, size, TAG_FLASH_MODE, e) &&
        e.type == TYPE_BYTE && !e.bytes.empty()) {
        out_req.flash_mode = static_cast<int32_t>(e.bytes[0]);
    }
    if (find_metadata_entry(data, size, TAG_SCALER_CROP_REGION, e) &&
        e.type == TYPE_INT32 && e.bytes.size() >= 16) {
        for (int i = 0; i < 4; ++i) {
            int32_t v = 0;
            std::memcpy(&v, e.bytes.data() + static_cast<size_t>(i) * 4, sizeof(v));
            out_req.crop_region[i] = v;
        }
    }
}

}  // namespace vine::camera
