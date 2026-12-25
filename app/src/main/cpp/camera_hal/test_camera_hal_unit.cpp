/*
 * test_camera_hal_unit.cpp — Host-runnable unit test (plain clang++ -std=c++17)
 * covering:
 *   - camera_metadata_t binary layout (sorting, alignment, inline vs offsets, validation)
 *   - characteristics metadata round-trip (non-RAW, incomplete RAW, complete RAW)
 *   - request template / control extraction / capture result metadata round-trip
 *   - YUV_420_888 planar & semi-planar stride copy
 *   - RAW16 stride copy
 *   - BLOB JPEG copy + camera3_jpeg_blob_t trailer + overflow rejection
 *   - torch atomic file write (on, on <level>, off, failure path)
 *   - extended VINE_CAM_LIST and frame metadata JSON parsing
 */
#include "buffer_copy.h"
#include "buffer_cache.h"
#include "camera_metadata_builder.h"
#include "torch_control.h"
#include "vine_camera_client.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <cstring>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

using namespace vine::camera;

namespace {

int32_t read_i32(const ParsedMetadataEntry& e, size_t idx = 0) {
    assert(e.type == TYPE_INT32 && (idx + 1) * 4 <= e.bytes.size());
    int32_t v = 0;
    std::memcpy(&v, e.bytes.data() + idx * 4, 4);
    return v;
}

int64_t read_i64(const ParsedMetadataEntry& e, size_t idx = 0) {
    assert(e.type == TYPE_INT64 && (idx + 1) * 8 <= e.bytes.size());
    int64_t v = 0;
    std::memcpy(&v, e.bytes.data() + idx * 8, 8);
    return v;
}

uint8_t read_u8(const ParsedMetadataEntry& e, size_t idx = 0) {
    assert(e.type == TYPE_BYTE && idx < e.bytes.size());
    return e.bytes[idx];
}

double read_d64(const ParsedMetadataEntry& e, size_t idx = 0) {
    assert(e.type == TYPE_DOUBLE && (idx + 1) * 8 <= e.bytes.size());
    double v = 0.0;
    std::memcpy(&v, e.bytes.data() + idx * 8, 8);
    return v;
}

MetadataRational read_rational(const ParsedMetadataEntry& e, size_t idx = 0) {
    assert(e.type == TYPE_RATIONAL && (idx + 1) * 8 <= e.bytes.size());
    MetadataRational r{};
    std::memcpy(&r, e.bytes.data() + idx * 8, 8);
    return r;
}

void test_metadata_sorting_alignment_offsets() {
    CameraMetadataBuilder b;
    // Insert intentionally out of tag order, mixing inline (<=4 bytes) and out-of-line (>4 bytes)
    const int64_t exp_range[2] = {100000LL, 200000000LL};
    const double noise[2] = {1.25e-5, 3.5e-7};
    const int32_t active[4] = {0, 0, 4032, 3024};
    const uint8_t ae_modes[3] = {0, 1, 2};
    const MetadataRational step{1, 3};

    b.set_i32(TAG_SENSOR_ORIENTATION, 90);
    b.set_d64(TAG_SENSOR_NOISE_PROFILE, noise, 2);
    b.set_i64(TAG_SENSOR_INFO_EXPOSURE_TIME_RANGE, exp_range, 2);
    b.set_u8(TAG_LENS_FACING, uint8_t{1});
    b.set_u8(TAG_CONTROL_AE_AVAILABLE_MODES, ae_modes, 3);
    b.set_i32(TAG_SENSOR_INFO_ACTIVE_ARRAY_SIZE, active, 4);
    b.set_rational(TAG_CONTROL_AE_COMPENSATION_STEP, &step, 1);
    // Duplicate overwrite test
    b.set_i32(TAG_SENSOR_ORIENTATION, 270);

    const auto blob = b.build();
    std::string err;
    assert(validate_camera_metadata(blob.data(), blob.size(), &err));

    // Verify header alignment and sorted flag
    AospCameraMetadataHeader hdr{};
    std::memcpy(&hdr, blob.data(), sizeof(hdr));
    assert(hdr.version == kMetadataVersion);
    assert((hdr.flags & kMetadataFlagSorted) != 0);
    assert(hdr.size == blob.size());
    assert(hdr.entry_count == 7);
    assert((hdr.entries_start % 8) == 0);
    assert((hdr.data_start % 8) == 0);
    assert((hdr.data_capacity % 8) == 0);

    // Verify entries are strictly sorted ascending and offsets properly aligned
    uint32_t prev = 0;
    for (uint32_t i = 0; i < hdr.entry_count; ++i) {
        CameraMetadataEntryRaw raw{};
        std::memcpy(&raw, blob.data() + hdr.entries_start + i * sizeof(raw), sizeof(raw));
        if (i > 0) assert(raw.tag > prev);
        prev = raw.tag;
    }

    // Round-trip values via binary search
    ParsedMetadataEntry e;
    assert(find_metadata_entry(blob.data(), blob.size(), TAG_SENSOR_ORIENTATION, e));
    assert(read_i32(e) == 270);

    assert(find_metadata_entry(blob.data(), blob.size(), TAG_LENS_FACING, e));
    assert(read_u8(e) == 1);

    assert(find_metadata_entry(blob.data(), blob.size(), TAG_CONTROL_AE_AVAILABLE_MODES, e));
    assert(e.count == 3 && read_u8(e, 0) == 0 && read_u8(e, 1) == 1 && read_u8(e, 2) == 2);

    assert(find_metadata_entry(blob.data(), blob.size(), TAG_SENSOR_INFO_ACTIVE_ARRAY_SIZE, e));
    assert(read_i32(e, 2) == 4032 && read_i32(e, 3) == 3024);

    assert(find_metadata_entry(blob.data(), blob.size(), TAG_SENSOR_INFO_EXPOSURE_TIME_RANGE, e));
    assert(read_i64(e, 0) == 100000LL && read_i64(e, 1) == 200000000LL);

    assert(find_metadata_entry(blob.data(), blob.size(), TAG_SENSOR_NOISE_PROFILE, e));
    assert(std::fabs(read_d64(e, 0) - 1.25e-5) < 1e-12);
    assert(std::fabs(read_d64(e, 1) - 3.5e-7) < 1e-12);

    assert(find_metadata_entry(blob.data(), blob.size(), TAG_CONTROL_AE_COMPENSATION_STEP, e));
    const MetadataRational r = read_rational(e);
    assert(r.numerator == 1 && r.denominator == 3);

    // Corruption checks
    auto bad_size = blob;
    bad_size[0] ^= 0xFF;
    assert(!validate_camera_metadata(bad_size.data(), bad_size.size()));

    auto bad_sort = blob;
    CameraMetadataEntryRaw e0{}, e1{};
    std::memcpy(&e0, bad_sort.data() + hdr.entries_start, sizeof(e0));
    std::memcpy(&e1, bad_sort.data() + hdr.entries_start + sizeof(e1), sizeof(e1));
    std::memcpy(bad_sort.data() + hdr.entries_start, &e1, sizeof(e1));
    std::memcpy(bad_sort.data() + hdr.entries_start + sizeof(e0), &e0, sizeof(e0));
    assert(!validate_camera_metadata(bad_sort.data(), bad_sort.size()));

    std::printf("[PASS] test_metadata_sorting_alignment_offsets\n");
}

void test_characteristics_raw_gating() {
    CameraInfo non_raw;
    non_raw.camera_id = "1";
    non_raw.facing = "front";
    non_raw.sensor_orientation = 270;
    non_raw.hardware_level = "limited";
    non_raw.flash_available = false;
    non_raw.capabilities = {"backward_compatible"};
    non_raw.active_array = {0, 0, 1920, 1080};
    non_raw.pixel_array = {1920, 1080};
    non_raw.streams = {{"YUV_420_888", 1280, 720, 33333333, 0}, {"JPEG", 1920, 1080, 33333333, 100000000}};
    non_raw.jpeg_max_size = 4 * 1024 * 1024;
    non_raw.sensitivity_range = {100, 1600};
    non_raw.exposure_time_range = {100000, 100000000};

    assert(!camera_has_complete_raw(non_raw));
    const auto non_raw_blob = build_characteristics_metadata(non_raw);
    assert(validate_camera_metadata(non_raw_blob.data(), non_raw_blob.size()));
    ParsedMetadataEntry e;
    assert(!find_metadata_entry(non_raw_blob.data(), non_raw_blob.size(), TAG_SENSOR_INFO_WHITE_LEVEL, e));
    assert(!find_metadata_entry(non_raw_blob.data(), non_raw_blob.size(), TAG_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT, e));
    assert(find_metadata_entry(non_raw_blob.data(), non_raw_blob.size(), TAG_FLASH_INFO_AVAILABLE, e));
    assert(read_u8(e) == 0);

    // Camera advertising RAW capability but missing required RAW keys -> MUST strip RAW
    CameraInfo incomplete_raw = non_raw;
    incomplete_raw.camera_id = "0";
    incomplete_raw.capabilities = {"backward_compatible", "raw"};
    incomplete_raw.streams.push_back({"RAW_SENSOR", 4032, 3024, 66666666, 0});
    incomplete_raw.raw.has_white_level = true;
    incomplete_raw.raw.white_level = 1023;
    assert(!camera_has_complete_raw(incomplete_raw));
    const auto inc_blob = build_characteristics_metadata(incomplete_raw);
    assert(find_metadata_entry(inc_blob.data(), inc_blob.size(), TAG_REQUEST_AVAILABLE_CAPABILITIES, e));
    for (size_t i = 0; i < e.count; ++i) {
        assert(read_u8(e, i) != 3);  // RAW stripped
    }
    assert(!find_metadata_entry(inc_blob.data(), inc_blob.size(), TAG_SENSOR_INFO_WHITE_LEVEL, e));

    // Complete RAW camera -> MUST expose RAW capability + all RAW keys
    CameraInfo full_raw = incomplete_raw;
    full_raw.facing = "back";
    full_raw.hardware_level = "full";
    full_raw.flash_available = true;
    full_raw.raw.has_color_filter_arrangement = true;
    full_raw.raw.color_filter_arrangement = 0;  // RGGB
    full_raw.raw.black_level_pattern = {64, 64, 64, 64};
    full_raw.raw.has_ref_illuminant1 = true;
    full_raw.raw.reference_illuminant1 = 21;  // D65
    full_raw.raw.has_ref_illuminant2 = true;
    full_raw.raw.reference_illuminant2 = 17;  // Standard A
    full_raw.raw.color_transform1.assign(18, 1);
    full_raw.raw.color_transform2.assign(18, 1);
    full_raw.raw.calibration_transform1.assign(18, 1);
    full_raw.raw.forward_matrix1.assign(18, 1);
    full_raw.raw.noise_profile = {1.0e-5, 2.0e-7, 1.0e-5, 2.0e-7, 1.0e-5, 2.0e-7, 1.0e-5, 2.0e-7};

    assert(camera_has_complete_raw(full_raw));
    const auto raw_blob = build_characteristics_metadata(full_raw);
    assert(validate_camera_metadata(raw_blob.data(), raw_blob.size()));

    bool saw_raw_cap = false;
    assert(find_metadata_entry(raw_blob.data(), raw_blob.size(), TAG_REQUEST_AVAILABLE_CAPABILITIES, e));
    for (size_t i = 0; i < e.count; ++i) {
        if (read_u8(e, i) == 3) saw_raw_cap = true;
    }
    assert(saw_raw_cap);
    assert(find_metadata_entry(raw_blob.data(), raw_blob.size(), TAG_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT, e));
    assert(read_u8(e) == 0);
    assert(find_metadata_entry(raw_blob.data(), raw_blob.size(), TAG_SENSOR_INFO_WHITE_LEVEL, e));
    assert(read_i32(e) == 1023);
    assert(find_metadata_entry(raw_blob.data(), raw_blob.size(), TAG_SENSOR_BLACK_LEVEL_PATTERN, e));
    assert(e.count == 4 && read_i32(e, 0) == 64 && read_i32(e, 3) == 64);
    assert(find_metadata_entry(raw_blob.data(), raw_blob.size(), TAG_SENSOR_NOISE_PROFILE, e));
    assert(e.count == 8);
    assert(find_metadata_entry(raw_blob.data(), raw_blob.size(), TAG_FLASH_INFO_AVAILABLE, e));
    assert(read_u8(e) == 1);

    std::printf("[PASS] test_characteristics_raw_gating\n");
}

void test_request_controls_and_result_metadata() {
    CameraMetadataBuilder req_b;
    req_b.set_u8(TAG_CONTROL_AE_MODE, uint8_t{0});
    req_b.set_i64(TAG_SENSOR_EXPOSURE_TIME, 8333333LL);
    req_b.set_i32(TAG_SENSOR_SENSITIVITY, 400);
    req_b.set_u8(TAG_CONTROL_AF_MODE, uint8_t{0});
    req_b.set_f32(TAG_LENS_FOCUS_DISTANCE, 2.5f);
    req_b.set_u8(TAG_FLASH_MODE, uint8_t{2});  // TORCH
    req_b.set_u8(TAG_JPEG_QUALITY, uint8_t{92});
    const auto req_blob = req_b.build();

    CaptureRequest req;
    extract_request_controls(req_blob.data(), req_blob.size(), req);
    assert(req.ae_mode == 0);
    assert(req.exposure_time_ns == 8333333LL);
    assert(req.sensitivity == 400);
    assert(req.af_mode == 0);
    assert(std::fabs(req.focus_distance - 2.5f) < 1e-5f);
    assert(req.flash_mode == 2);
    assert(req.jpeg_quality == 92);

    CapturedFrame frame;
    frame.timestamp_ns = 123456789LL;
    frame.exposure_time_ns = 8333333LL;
    frame.sensitivity = 400;
    frame.ae_state = 2;
    frame.af_state = 4;
    frame.flash_state = 3;
    frame.focus_distance = 2.5f;

    CameraInfo info;
    info.focal_lengths = {4.7f};
    const auto res_blob = build_capture_result_metadata(frame, req, info);
    assert(validate_camera_metadata(res_blob.data(), res_blob.size()));

    ParsedMetadataEntry e;
    assert(find_metadata_entry(res_blob.data(), res_blob.size(), TAG_SENSOR_TIMESTAMP, e));
    assert(read_i64(e) == 123456789LL);
    assert(find_metadata_entry(res_blob.data(), res_blob.size(), TAG_CONTROL_AE_STATE, e));
    assert(find_metadata_entry(res_blob.data(), res_blob.size(), TAG_CONTROL_AF_STATE, e));
    assert(find_metadata_entry(res_blob.data(), res_blob.size(), TAG_CONTROL_AWB_STATE, e));
    assert(find_metadata_entry(res_blob.data(), res_blob.size(), TAG_SENSOR_SENSITIVITY, e));
    assert(read_i32(e) == 400);
    assert(find_metadata_entry(res_blob.data(), res_blob.size(), TAG_FLASH_STATE, e));
    assert(read_u8(e) == 3);

    std::printf("[PASS] test_request_controls_and_result_metadata\n");
}

void test_yuv_raw_jpeg_copy() {
    // 1. YUV_420_888 semi-planar NV12 source (padded row strides, UV pixel_stride=2) -> planar I420 dst (padded row stride)
    constexpr int32_t W = 6, H = 4;
    constexpr int32_t SRC_Y_RS = 8;
    constexpr int32_t SRC_UV_RS = 8;  // 3 chroma samples * pixel_stride 2 = 6 bytes + 2 padding
    constexpr int32_t DST_Y_RS = 10;
    constexpr int32_t DST_UV_RS = 5;

    std::vector<uint8_t> src(SRC_Y_RS * H + SRC_UV_RS * (H / 2), 0xAA);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            src[y * SRC_Y_RS + x] = static_cast<uint8_t>(y * 16 + x);
        }
    }
    const size_t uv_off = SRC_Y_RS * H;
    for (int y = 0; y < H / 2; ++y) {
        for (int x = 0; x < W / 2; ++x) {
            src[uv_off + y * SRC_UV_RS + x * 2 + 0] = static_cast<uint8_t>(100 + y * 10 + x);  // U
            src[uv_off + y * SRC_UV_RS + x * 2 + 1] = static_cast<uint8_t>(200 + y * 10 + x);  // V
        }
    }

    std::vector<PlaneInfo> src_planes{
        {0, static_cast<uint32_t>(SRC_Y_RS * H), SRC_Y_RS, 1},
        {static_cast<uint32_t>(uv_off), static_cast<uint32_t>(SRC_UV_RS * (H / 2)), SRC_UV_RS, 2},
        {static_cast<uint32_t>(uv_off + 1), static_cast<uint32_t>(SRC_UV_RS * (H / 2) - 1), SRC_UV_RS, 2},
    };

    std::vector<uint8_t> dst_y(DST_Y_RS * H, 0);
    std::vector<uint8_t> dst_u(DST_UV_RS * (H / 2), 0);
    std::vector<uint8_t> dst_v(DST_UV_RS * (H / 2), 0);
    OutputPlaneDesc dst_planes[3]{
        {dst_y.data(), dst_y.size(), DST_Y_RS, 1},
        {dst_u.data(), dst_u.size(), DST_UV_RS, 1},
        {dst_v.data(), dst_v.size(), DST_UV_RS, 1},
    };
    std::string err;
    assert(copy_yuv420_frame(src.data(), src.size(), src_planes, W, H, dst_planes, &err));
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            assert(dst_y[y * DST_Y_RS + x] == static_cast<uint8_t>(y * 16 + x));
        }
    }
    for (int y = 0; y < H / 2; ++y) {
        for (int x = 0; x < W / 2; ++x) {
            assert(dst_u[y * DST_UV_RS + x] == static_cast<uint8_t>(100 + y * 10 + x));
            assert(dst_v[y * DST_UV_RS + x] == static_cast<uint8_t>(200 + y * 10 + x));
        }
    }

    // 2. RAW16 copy with mismatched row strides
    constexpr int32_t RW = 4, RH = 3;
    constexpr int32_t R_SRC_RS = 12;
    constexpr int32_t R_DST_RS = 16;
    std::vector<uint8_t> raw_src(R_SRC_RS * RH, 0xEE);
    for (int y = 0; y < RH; ++y) {
        for (int x = 0; x < RW; ++x) {
            const uint16_t px = static_cast<uint16_t>(0x1000 + y * 256 + x);
            std::memcpy(raw_src.data() + y * R_SRC_RS + x * 2, &px, 2);
        }
    }
    std::vector<uint8_t> raw_dst(R_DST_RS * RH, 0);
    PlaneInfo rsp{0, static_cast<uint32_t>(raw_src.size()), R_SRC_RS, 2};
    OutputPlaneDesc rdp{raw_dst.data(), raw_dst.size(), R_DST_RS, 2};
    assert(copy_raw16_frame(raw_src.data(), raw_src.size(), rsp, RW, RH, rdp, &err));
    for (int y = 0; y < RH; ++y) {
        for (int x = 0; x < RW; ++x) {
            uint16_t got = 0;
            std::memcpy(&got, raw_dst.data() + y * R_DST_RS + x * 2, 2);
            assert(got == static_cast<uint16_t>(0x1000 + y * 256 + x));
        }
    }

    // 3. JPEG BLOB copy + camera3_jpeg_blob_t trailer + overflow rejection
    const std::vector<uint8_t> jpeg_data = {0xFF, 0xD8, 0xFF, 0xE0, 0x01, 0x02, 0xFF, 0xD9};
    std::vector<uint8_t> blob_dst(64, 0);
    assert(copy_jpeg_blob(jpeg_data.data(), jpeg_data.size(), blob_dst.data(), blob_dst.size(), &err));
    assert(std::memcmp(blob_dst.data(), jpeg_data.data(), jpeg_data.size()) == 0);
    Camera3JpegBlob trailer{};
    std::memcpy(&trailer, blob_dst.data() + blob_dst.size() - sizeof(trailer), sizeof(trailer));
    assert(trailer.jpeg_blob_id == kCameraBlobIdJpeg);
    assert(trailer.jpeg_size == jpeg_data.size());

    std::vector<uint8_t> too_small(jpeg_data.size() + 4, 0);
    assert(!copy_jpeg_blob(jpeg_data.data(), jpeg_data.size(), too_small.data(), too_small.size(), &err));

    std::printf("[PASS] test_yuv_raw_jpeg_copy\n");
}

void test_torch_atomic_write() {
    const std::string path = "/tmp/vine_test_torch_" + std::to_string(static_cast<long>(::getpid())) + ".req";
    ::unlink(path.c_str());

    auto read_all = [&]() {
        std::ifstream f(path);
        std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return s;
    };

    std::string err;
    assert(torch_set_mode(path, true, &err));
    assert(read_all() == "on\n");

    assert(torch_set_strength(path, 3, &err));
    assert(read_all() == "on 3\n");

    assert(torch_set_mode(path, false, &err));
    assert(read_all() == "off\n");

    assert(!torch_set_strength(path, 0, &err));
    assert(!torch_set_mode("/nonexistent_dir_vine_test/torch.req", true, &err));
    ::unlink(path.c_str());

    std::printf("[PASS] test_torch_atomic_write\n");
}

void test_extended_json_parsing() {
    const std::string cam_json =
        R"([{"camera_id":"0","facing":"back","sensor_orientation":90,"hardware_level":"full","flash_available":true,)"
        R"("capabilities":["backward_compatible","raw"],"active_array":[0,0,4032,3024],"pixel_array":[4032,3024],)"
        R"("jpeg_max_size":12000000,"ae_available_modes":[0,1,2],"af_available_modes":[0,1,4],)"
        R"("fps_ranges":[[15,30],[30,30]],"ae_compensation_range":[-6,6],"ae_compensation_step":[1,3],)"
        R"("sensitivity_range":[100,3200],"exposure_time_range":[100000,100000000],)"
        R"("streams":[{"format":"YUV_420_888","width":1280,"height":720,"min_frame_duration_ns":33333333,"stall_duration_ns":0},)"
        R"({"format":"RAW_SENSOR","width":4032,"height":3024,"min_frame_duration_ns":66666666,"stall_duration_ns":0}],)"
        R"("raw":{"color_filter_arrangement":0,"white_level":1023,"black_level_pattern":[64,64,64,64],)"
        R"("reference_illuminant1":21,"color_transform1":[1,1,0,1,0,1,0,1,1,1,0,1,0,1,0,1,1,1],)"
        R"("calibration_transform1":[1,1,0,1,0,1,0,1,1,1,0,1,0,1,0,1,1,1],)"
        R"("forward_matrix1":[1,1,0,1,0,1,0,1,1,1,0,1,0,1,0,1,1,1],)"
        R"("noise_profile":[1e-5,2e-7]}}])";

    std::vector<CameraInfo> cams;
    assert(VineCameraClient::parse_camera_list_json(cam_json, cams));
    assert(cams.size() == 1);
    assert(cams[0].jpeg_max_size == 12000000);
    assert(cams[0].streams.size() == 2);
    assert(cams[0].streams[0].min_frame_duration_ns == 33333333);
    assert(cams[0].has_ae_compensation_step && cams[0].ae_compensation_step_num == 1 && cams[0].ae_compensation_step_den == 3);
    assert(camera_has_complete_raw(cams[0]));

    const std::string frame_json =
        R"({"format":"YUV_420_888","width":1280,"height":720,"timestamp_ns":999,"exposure_time_ns":16666666,)"
        R"("sensitivity":200,"ae_state":2,"af_state":4,"flash_state":0,"focus_distance":1.5,"frame_number":7,)"
        R"("total_bytes":100,"planes":[{"offset":0,"length":100,"row_stride":1280,"pixel_stride":1}]})";
    CapturedFrame f;
    assert(VineCameraClient::parse_frame_metadata_json(frame_json, f));
    assert(f.ae_state == 2 && f.af_state == 4 && f.frame_number == 7);
    assert(std::fabs(f.focus_distance - 1.5f) < 1e-5f);

    std::printf("[PASS] test_extended_json_parsing\n");
}


void test_aosp_tag_ids_and_camera_info_keys() {
    // Verify exact AOSP camera_metadata_tags.h (android-16.0.0_r1) numeric IDs
    // for every tag that was previously misaligned or mis-sectioned.
    assert(TAG_CONTROL_AVAILABLE_MODES           == 0x00010026u);
    assert(TAG_REQUEST_PIPELINE_MAX_DEPTH        == 0x000c000au);
    assert(TAG_REQUEST_PARTIAL_RESULT_COUNT      == 0x000c000bu);
    assert(TAG_REQUEST_AVAILABLE_CAPABILITIES    == 0x000c000cu);
    assert(TAG_SCALER_AVAILABLE_MAX_DIGITAL_ZOOM == 0x000d0004u);
    assert(TAG_SENSOR_ORIENTATION                == 0x000e000eu);
    assert(TAG_SENSOR_NOISE_PROFILE              == 0x000e0013u);
    assert(TAG_INFO_SUPPORTED_HARDWARE_LEVEL     == 0x00150000u);
    assert(TAG_LENS_FACING                       == 0x00080005u);

    CameraInfo info;
    info.camera_id = "0";
    info.facing = "back";
    info.sensor_orientation = 90;
    info.hardware_level = "limited";
    info.capability_ids = {0, 11};  // BACKWARD_COMPATIBLE + LOGICAL_MULTI_CAMERA (stripped: no physical ids)
    const auto blob = build_characteristics_metadata(info);
    assert(validate_camera_metadata(blob.data(), blob.size()));

    ParsedMetadataEntry e;
    // DeviceInfo3::getCameraInfo() required keys
    assert(find_metadata_entry(blob.data(), blob.size(), 0x00080005u, e));
    assert(e.count == 1 && e.type == TYPE_BYTE);
    assert(find_metadata_entry(blob.data(), blob.size(), 0x000e000eu, e));
    assert(e.count == 1 && e.type == TYPE_INT32 && read_i32(e) == 90);

    // Other previously broken tag IDs
    assert(find_metadata_entry(blob.data(), blob.size(), 0x00150000u, e));
    assert(e.count == 1 && e.type == TYPE_BYTE);
    assert(find_metadata_entry(blob.data(), blob.size(), 0x000c000cu, e));
    assert(e.count == 1 && e.type == TYPE_BYTE && read_u8(e) == 0);
    assert(find_metadata_entry(blob.data(), blob.size(), 0x000c000au, e));
    assert(e.count == 1 && e.type == TYPE_BYTE);
    assert(find_metadata_entry(blob.data(), blob.size(), 0x000c000bu, e));
    assert(e.count == 1 && e.type == TYPE_INT32 && read_i32(e) == 1);
    assert(find_metadata_entry(blob.data(), blob.size(), 0x00010026u, e));
    assert(e.count >= 1 && e.type == TYPE_BYTE);
    assert(find_metadata_entry(blob.data(), blob.size(), 0x000d0004u, e));
    assert(e.count == 1 && e.type == TYPE_FLOAT);

    // Ensure old bogus tag IDs are no longer emitted
    assert(!find_metadata_entry(blob.data(), blob.size(), 0x000e0012u, e));
    assert(!find_metadata_entry(blob.data(), blob.size(), 0x00180000u, e));
    assert(!find_metadata_entry(blob.data(), blob.size(), 0x000c0009u, e));

    std::printf("[PASS] test_aosp_tag_ids_and_camera_info_keys\n");
}

void test_shared_fd_lifetime_and_multi_fd_cache() {
    int pipe_a[2] = {-1, -1};
    int pipe_b[2] = {-1, -1};
    int pipe_c[2] = {-1, -1};
    assert(::pipe(pipe_a) == 0);
    assert(::pipe(pipe_b) == 0);
    assert(::pipe(pipe_c) == 0);

    const int raw_a = pipe_a[0];
    const int raw_b = pipe_b[0];
    const int raw_c = pipe_c[0];

    vine::camera::BufferCache cache;
    vine::camera::SharedFdList multi;
    multi.push_back(vine::camera::make_shared_fd(raw_a));
    multi.push_back(vine::camera::make_shared_fd(raw_b));
    cache.put(0, 42, multi);
    multi.clear();

    // Capture thread takes a shared snapshot of all fds in the cache entry.
    vine::camera::SharedFdList held = cache.get(0, 42);
    assert(held.size() == 2);
    assert(vine::camera::shared_fd_get(held[0]) == raw_a);
    assert(vine::camera::shared_fd_get(held[1]) == raw_b);

    // Replace entry, erase entry, and clear cache: held fds must stay open.
    cache.put(0, 42, {vine::camera::make_shared_fd(raw_c)});
    assert(::fcntl(raw_a, F_GETFD) != -1);
    assert(::fcntl(raw_b, F_GETFD) != -1);

    assert(cache.erase(0, 42));
    assert(::fcntl(raw_a, F_GETFD) != -1);
    assert(::fcntl(raw_b, F_GETFD) != -1);

    cache.clear();
    assert(::fcntl(raw_a, F_GETFD) != -1);
    assert(::fcntl(raw_b, F_GETFD) != -1);

    // Once the last shared owner releases them, the fds are closed.
    held.clear();
    assert(::fcntl(raw_a, F_GETFD) == -1);
    assert(::fcntl(raw_b, F_GETFD) == -1);
    assert(::fcntl(raw_c, F_GETFD) == -1);

    ::close(pipe_a[1]);
    ::close(pipe_b[1]);
    ::close(pipe_c[1]);

    // Verify full CachedBuffer keeps all fds, all ints, and shared opaque handle
    // alive until both cache and caller drop ownership.
    int pipe_d[2] = {-1, -1};
    assert(::pipe(pipe_d) == 0);
    const int raw_d = pipe_d[0];
    int released = 0;
    vine::camera::CachedBuffer full;
    full.fds = {vine::camera::make_shared_fd(raw_d)};
    full.ints = {0, 0x33, 0, 1280, 720, 0, 0, static_cast<int32_t>(0xABFABF05u), 1, 1, 0, 0, 0, 0, 1280, 0, 0};
    full.ahb = vine::camera::SharedOpaque(&released, [](void* p) {
        *static_cast<int*>(p) += 1;
    });
    cache.put_buffer(1, 99, full);
    full = {};  // drop caller's initial ref; cache owns it now
    assert(released == 0);

    vine::camera::CachedBuffer fetched = cache.get_buffer(1, 99);
    assert(fetched.fds.size() == 1);
    assert(fetched.ints.size() == 17);
    assert(fetched.ints[9] == 1);
    assert(cache.erase(1, 99));
    assert(released == 0);  // still held by fetched
    assert(::fcntl(raw_d, F_GETFD) != -1);

    fetched = {};
    assert(released == 1);
    assert(::fcntl(raw_d, F_GETFD) == -1);
    ::close(pipe_d[1]);

    std::printf("[PASS] test_shared_fd_lifetime_and_multi_fd_cache\n");
}

void test_yuv420_layout_and_rgba_conversion() {
    constexpr int32_t kW = 4;
    constexpr int32_t kH = 2;
    // Neutral gray Y=128, U=128, V=128 -> R=G=B=128, A=255
    std::vector<uint8_t> src(kW * kH + 2 * (kW / 2) * (kH / 2), 128);
    // Set first pixel Y=180, U=128, V=255 -> R=255 (clamped), G<R, B=180<R
    src[0] = 180;
    src[kW * kH + (kW / 2) * (kH / 2)] = 255;

    std::vector<vine::camera::PlaneInfo> planes(3);
    planes[0] = {0, kW * kH, kW, 1};
    planes[1] = {kW * kH, (kW / 2) * (kH / 2), kW / 2, 1};
    planes[2] = {kW * kH + (kW / 2) * (kH / 2), (kW / 2) * (kH / 2), kW / 2, 1};

    // Verify single-place format 0x23 layout helper.
    std::vector<uint8_t> dst_yuv(src.size(), 0);
    vine::camera::OutputPlaneDesc dst_planes[3]{};
    std::string err;
    assert(vine::camera::compute_yuv420_dst_planes(dst_yuv.data(), dst_yuv.size(), kW, kH, dst_planes, &err));
    assert(dst_planes[0].data == dst_yuv.data());
    assert(dst_planes[1].data == dst_yuv.data() + kW * kH);
    assert(dst_planes[2].data == dst_yuv.data() + kW * kH + (kW / 2) * (kH / 2));
    assert(!vine::camera::compute_yuv420_dst_planes(dst_yuv.data(), dst_yuv.size() - 1, kW, kH, dst_planes, &err));

    // Verify BT.601 full-range YUV -> RGBA_8888 with padded row stride.
    constexpr int32_t kStride = kW * 4 + 16;
    std::vector<uint8_t> rgba(static_cast<size_t>(kStride) * kH, 0xCC);
    assert(vine::camera::copy_yuv420_to_rgba8888(src.data(), src.size(), planes, kW, kH,
                                                 rgba.data(), rgba.size(), kStride, &err));
    // Pixel (0,0): R=255 (clamped), G<R, B<R, A=255
    assert(rgba[0] == 255);
    assert(rgba[1] < rgba[0]);
    assert(rgba[2] < rgba[0]);
    assert(rgba[3] == 255);
    // Padding bytes untouched
    assert(rgba[kW * 4] == 0xCC);
    // Pixel (2,0) on right half: neutral gray (Y=128, U=128, V=128)
    const uint8_t* p2 = rgba.data() + 2 * 4;
    assert(p2[0] == 128 && p2[1] == 128 && p2[2] == 128 && p2[3] == 255);

    std::printf("[PASS] test_yuv420_layout_and_rgba_conversion\n");
}

}  // namespace

int main() {
    test_metadata_sorting_alignment_offsets();
    test_characteristics_raw_gating();
    test_request_controls_and_result_metadata();
    test_yuv_raw_jpeg_copy();
    test_torch_atomic_write();
    test_extended_json_parsing();
    test_aosp_tag_ids_and_camera_info_keys();
    test_shared_fd_lifetime_and_multi_fd_cache();
    test_yuv420_layout_and_rgba_conversion();
    std::printf("ALL CAMERA HAL UNIT TESTS PASSED\n");
    return 0;
}
