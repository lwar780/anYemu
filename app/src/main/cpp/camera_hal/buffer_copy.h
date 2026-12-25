/*
 * buffer_copy.h — Stride-aware pixel buffer copy helpers for camera HAL outputs.
 *
 * Handles:
 *   - YUV_420_888 / IMPLEMENTATION_DEFINED (3-plane, planar or semi-planar,
 *     independent src/dst row and pixel strides)
 *   - RAW16 (single 16-bit Bayer plane, independent src/dst row strides)
 *   - BLOB (JPEG payload + AOSP camera_blob_t trailer at end of buffer)
 */
#pragma once

#include "vine_camera_client.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace vine::camera {

// Matches AOSP hardware/camera3.h camera3_jpeg_blob_t / camera_blob_t
constexpr uint16_t kCameraBlobIdJpeg = 0x00FFu;

struct __attribute__((packed)) CameraBlobTrailer {
    uint16_t blob_id;
    uint32_t blob_size;
};

static_assert(sizeof(CameraBlobTrailer) == 6, "camera_blob_t trailer size");

// Note: AOSP hardware/camera3.h defines camera3_jpeg_blob_t as:
//   uint16_t jpeg_blob_id;  (offset 0)
//   uint32_t jpeg_size;     (offset 4, padded to 8 bytes on arm64/x86_64)
struct Camera3JpegBlob {
    uint16_t jpeg_blob_id;
    uint16_t reserved;
    uint32_t jpeg_size;
};

static_assert(sizeof(Camera3JpegBlob) == 8, "camera3_jpeg_blob_t size must be 8 bytes");

struct OutputPlaneDesc {
    uint8_t* data = nullptr;
    size_t   size = 0;         // accessible bytes starting at data
    int32_t  row_stride = 0;   // bytes per row
    int32_t  pixel_stride = 0; // bytes between adjacent samples
};

// Copies a single 2D plane respecting source and destination row/pixel strides.
// element_bytes is 1 for 8-bit Y/U/V samples, 2 for 16-bit RAW16 pixels.
bool copy_plane_strided(const uint8_t* src, size_t src_len,
                        int32_t src_row_stride, int32_t src_pixel_stride,
                        uint8_t* dst, size_t dst_len,
                        int32_t dst_row_stride, int32_t dst_pixel_stride,
                        int32_t width, int32_t height,
                        int32_t element_bytes,
                        std::string* err = nullptr);

// Copies YUV_420_888 (3 planes: Y, U, V) from src buffer + PlaneInfo[3] to dst planes[3].
bool copy_yuv420_frame(const uint8_t* src_base, size_t src_size,
                       const std::vector<PlaneInfo>& src_planes,
                       int32_t width, int32_t height,
                       const OutputPlaneDesc dst_planes[3],
                       std::string* err = nullptr);

// Copies RAW16 (1 plane, 2 bytes/pixel) respecting src/dst row strides.
bool copy_raw16_frame(const uint8_t* src_base, size_t src_size,
                      const PlaneInfo& src_plane,
                      int32_t width, int32_t height,
                      const OutputPlaneDesc& dst_plane,
                      std::string* err = nullptr);

// Copies JPEG bytes into dst[0..jpeg_size) and writes camera3_jpeg_blob_t trailer
// at dst[dst_capacity - sizeof(Camera3JpegBlob)].
bool copy_jpeg_blob(const uint8_t* src, size_t jpeg_size,
                    uint8_t* dst, size_t dst_capacity,
                    std::string* err = nullptr);

// Single place for format 0x23 (YUV_420_888) destination plane layout.
// Returns false if dst_size is too small for the computed layout.
bool compute_yuv420_dst_planes(uint8_t* dst_base, size_t dst_size,
                               int32_t width, int32_t height,
                               OutputPlaneDesc out_planes[3],
                               std::string* err = nullptr);

// Converts YUV_420_888 (3 planes: Y, U, V) to tightly-packed RGBA_8888
// (BT.601 full range), respecting dst_row_stride in bytes.
bool copy_yuv420_to_rgba8888(const uint8_t* src_base, size_t src_size,
                             const std::vector<PlaneInfo>& src_planes,
                             int32_t width, int32_t height,
                             uint8_t* dst_rgba, size_t dst_size,
                             int32_t dst_row_stride,
                             std::string* err = nullptr);

// Same as copy_yuv420_frame, but nearest-neighbour scales a source frame of
// src_width x src_height into destination planes of dst_width x dst_height.
bool copy_yuv420_frame_scaled(const uint8_t* src_base, size_t src_size,
                              const std::vector<PlaneInfo>& src_planes,
                              int32_t src_width, int32_t src_height,
                              const OutputPlaneDesc dst_planes[3],
                              int32_t dst_width, int32_t dst_height,
                              std::string* err = nullptr);

// Same as copy_yuv420_to_rgba8888, but nearest-neighbour scales a source frame
// of src_width x src_height into a dst_width x dst_height RGBA destination.
bool copy_yuv420_to_rgba8888_scaled(const uint8_t* src_base, size_t src_size,
                                    const std::vector<PlaneInfo>& src_planes,
                                    int32_t src_width, int32_t src_height,
                                    uint8_t* dst_rgba, size_t dst_size,
                                    int32_t dst_width, int32_t dst_height,
                                    int32_t dst_row_stride,
                                    std::string* err = nullptr);

}  // namespace vine::camera
