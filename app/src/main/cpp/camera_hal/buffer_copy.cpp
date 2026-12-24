/*
 * buffer_copy.cpp — Stride-aware pixel buffer copy helpers for camera HAL outputs.
 */
#include "buffer_copy.h"

#include <cstring>

namespace vine::camera {

bool copy_plane_strided(const uint8_t* src, size_t src_len,
                        int32_t src_row_stride, int32_t src_pixel_stride,
                        uint8_t* dst, size_t dst_len,
                        int32_t dst_row_stride, int32_t dst_pixel_stride,
                        int32_t width, int32_t height,
                        int32_t element_bytes,
                        std::string* err) {
    if (!src || !dst) {
        if (err) *err = "null plane buffer pointer";
        return false;
    }
    if (width <= 0 || height <= 0 || element_bytes <= 0) {
        if (err) *err = "invalid plane dimensions";
        return false;
    }
    if (src_pixel_stride < element_bytes || dst_pixel_stride < element_bytes) {
        if (err) *err = "pixel stride smaller than element size";
        return false;
    }
    const size_t min_row_bytes =
        static_cast<size_t>(width - 1) * static_cast<size_t>(src_pixel_stride) +
        static_cast<size_t>(element_bytes);
    const size_t min_dst_row_bytes =
        static_cast<size_t>(width - 1) * static_cast<size_t>(dst_pixel_stride) +
        static_cast<size_t>(element_bytes);
    if (src_row_stride < 0 || static_cast<size_t>(src_row_stride) < min_row_bytes) {
        if (err) *err = "source row stride too small for width";
        return false;
    }
    if (dst_row_stride < 0 || static_cast<size_t>(dst_row_stride) < min_dst_row_bytes) {
        if (err) *err = "destination row stride too small for width";
        return false;
    }

    const size_t src_required =
        static_cast<size_t>(height - 1) * static_cast<size_t>(src_row_stride) + min_row_bytes;
    const size_t dst_required =
        static_cast<size_t>(height - 1) * static_cast<size_t>(dst_row_stride) + min_dst_row_bytes;
    if (src_len < src_required) {
        if (err) *err = "source plane buffer too small";
        return false;
    }
    if (dst_len < dst_required) {
        if (err) *err = "destination plane buffer too small";
        return false;
    }

    // Fast path: tightly packed rows in both src and dst.
    if (src_pixel_stride == element_bytes && dst_pixel_stride == element_bytes) {
        const size_t copy_bytes = static_cast<size_t>(width) * static_cast<size_t>(element_bytes);
        if (src_row_stride == dst_row_stride &&
            static_cast<size_t>(src_row_stride) == copy_bytes) {
            std::memcpy(dst, src, copy_bytes * static_cast<size_t>(height));
            return true;
        }
        for (int32_t y = 0; y < height; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * static_cast<size_t>(dst_row_stride),
                        src + static_cast<size_t>(y) * static_cast<size_t>(src_row_stride),
                        copy_bytes);
        }
        return true;
    }

    // General path: per-pixel stride copy (handles NV12/NV21 <-> I420/YV12 and padded rows).
    for (int32_t y = 0; y < height; ++y) {
        const uint8_t* src_row = src + static_cast<size_t>(y) * static_cast<size_t>(src_row_stride);
        uint8_t* dst_row = dst + static_cast<size_t>(y) * static_cast<size_t>(dst_row_stride);
        if (element_bytes == 1) {
            for (int32_t x = 0; x < width; ++x) {
                dst_row[static_cast<size_t>(x) * static_cast<size_t>(dst_pixel_stride)] =
                    src_row[static_cast<size_t>(x) * static_cast<size_t>(src_pixel_stride)];
            }
        } else {
            for (int32_t x = 0; x < width; ++x) {
                std::memcpy(dst_row + static_cast<size_t>(x) * static_cast<size_t>(dst_pixel_stride),
                            src_row + static_cast<size_t>(x) * static_cast<size_t>(src_pixel_stride),
                            static_cast<size_t>(element_bytes));
            }
        }
    }
    return true;
}

bool copy_yuv420_frame(const uint8_t* src_base, size_t src_size,
                       const std::vector<PlaneInfo>& src_planes,
                       int32_t width, int32_t height,
                       const OutputPlaneDesc dst_planes[3],
                       std::string* err) {
    if (!src_base || src_planes.size() < 3) {
        if (err) *err = "YUV_420_888 source requires 3 planes";
        return false;
    }
    if (width <= 0 || height <= 0) {
        if (err) *err = "invalid YUV dimensions";
        return false;
    }
    const int32_t pw[3] = {width, (width + 1) / 2, (width + 1) / 2};
    const int32_t ph[3] = {height, (height + 1) / 2, (height + 1) / 2};

    for (int i = 0; i < 3; ++i) {
        const PlaneInfo& sp = src_planes[static_cast<size_t>(i)];
        if (static_cast<size_t>(sp.offset) > src_size ||
            static_cast<size_t>(sp.length) > src_size - static_cast<size_t>(sp.offset)) {
            if (err) *err = "YUV source plane out of bounds";
            return false;
        }
        const int32_t s_ps = sp.pixel_stride > 0 ? sp.pixel_stride : 1;
        const int32_t s_rs = sp.row_stride > 0 ? sp.row_stride : pw[i] * s_ps;
        const int32_t d_ps = dst_planes[i].pixel_stride > 0 ? dst_planes[i].pixel_stride : 1;
        const int32_t d_rs = dst_planes[i].row_stride > 0 ? dst_planes[i].row_stride : pw[i] * d_ps;
        if (!copy_plane_strided(src_base + sp.offset, sp.length,
                                s_rs, s_ps,
                                dst_planes[i].data, dst_planes[i].size,
                                d_rs, d_ps,
                                pw[i], ph[i], 1, err)) {
            return false;
        }
    }
    return true;
}

bool copy_raw16_frame(const uint8_t* src_base, size_t src_size,
                      const PlaneInfo& src_plane,
                      int32_t width, int32_t height,
                      const OutputPlaneDesc& dst_plane,
                      std::string* err) {
    if (!src_base) {
        if (err) *err = "null RAW16 source";
        return false;
    }
    if (static_cast<size_t>(src_plane.offset) > src_size ||
        static_cast<size_t>(src_plane.length) > src_size - static_cast<size_t>(src_plane.offset)) {
        if (err) *err = "RAW16 source plane out of bounds";
        return false;
    }
    const int32_t s_ps = src_plane.pixel_stride > 0 ? src_plane.pixel_stride : 2;
    const int32_t s_rs = src_plane.row_stride > 0 ? src_plane.row_stride : width * s_ps;
    const int32_t d_ps = dst_plane.pixel_stride > 0 ? dst_plane.pixel_stride : 2;
    const int32_t d_rs = dst_plane.row_stride > 0 ? dst_plane.row_stride : width * d_ps;
    return copy_plane_strided(src_base + src_plane.offset, src_plane.length,
                              s_rs, s_ps,
                              dst_plane.data, dst_plane.size,
                              d_rs, d_ps,
                              width, height, 2, err);
}

bool copy_jpeg_blob(const uint8_t* src, size_t jpeg_size,
                    uint8_t* dst, size_t dst_capacity,
                    std::string* err) {
    if (!src || !dst) {
        if (err) *err = "null JPEG buffer pointer";
        return false;
    }
    if (dst_capacity < sizeof(Camera3JpegBlob)) {
        if (err) *err = "destination JPEG buffer smaller than camera3_jpeg_blob_t trailer";
        return false;
    }
    if (jpeg_size > dst_capacity - sizeof(Camera3JpegBlob)) {
        if (err) *err = "JPEG payload exceeds destination buffer capacity minus trailer";
        return false;
    }
    if (jpeg_size > UINT32_MAX) {
        if (err) *err = "JPEG payload exceeds uint32_t size";
        return false;
    }
    std::memcpy(dst, src, jpeg_size);
    Camera3JpegBlob trailer{};
    trailer.jpeg_blob_id = kCameraBlobIdJpeg;
    trailer.reserved = 0;
    trailer.jpeg_size = static_cast<uint32_t>(jpeg_size);
    std::memcpy(dst + (dst_capacity - sizeof(Camera3JpegBlob)), &trailer, sizeof(trailer));
    return true;
}

}  // namespace vine::camera
