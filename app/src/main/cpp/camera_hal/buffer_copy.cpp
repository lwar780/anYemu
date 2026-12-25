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

bool copy_yuv420_frame_scaled(const uint8_t* src_base, size_t src_size,
                              const std::vector<PlaneInfo>& src_planes,
                              int32_t src_width, int32_t src_height,
                              const OutputPlaneDesc dst_planes[3],
                              int32_t dst_width, int32_t dst_height,
                              std::string* err) {
    if (!src_base || src_planes.size() < 3) {
        if (err) *err = "YUV_420_888 source requires 3 planes";
        return false;
    }
    if (src_width <= 0 || src_height <= 0 || dst_width <= 0 || dst_height <= 0) {
        if (err) *err = "invalid YUV dimensions";
        return false;
    }
    const int32_t spw[3] = {src_width, (src_width + 1) / 2, (src_width + 1) / 2};
    const int32_t sph[3] = {src_height, (src_height + 1) / 2, (src_height + 1) / 2};
    const int32_t dpw[3] = {dst_width, (dst_width + 1) / 2, (dst_width + 1) / 2};
    const int32_t dph[3] = {dst_height, (dst_height + 1) / 2, (dst_height + 1) / 2};
    for (int i = 0; i < 3; ++i) {
        const PlaneInfo& sp = src_planes[static_cast<size_t>(i)];
        if (static_cast<size_t>(sp.offset) > src_size ||
            static_cast<size_t>(sp.length) > src_size - static_cast<size_t>(sp.offset)) {
            if (err) *err = "YUV source plane out of bounds";
            return false;
        }
        const int32_t s_ps = sp.pixel_stride > 0 ? sp.pixel_stride : 1;
        const int32_t s_rs = sp.row_stride > 0 ? sp.row_stride : spw[i] * s_ps;
        const int32_t d_ps = dst_planes[i].pixel_stride > 0 ? dst_planes[i].pixel_stride : 1;
        const int32_t d_rs = dst_planes[i].row_stride > 0 ? dst_planes[i].row_stride : dpw[i] * d_ps;
        const size_t s_need = static_cast<size_t>(sph[i] - 1) * static_cast<size_t>(s_rs) +
                              static_cast<size_t>(spw[i] - 1) * static_cast<size_t>(s_ps) + 1u;
        if (static_cast<size_t>(sp.length) < s_need) {
            if (err) *err = "source plane buffer too small";
            return false;
        }
        const size_t d_need = static_cast<size_t>(dph[i] - 1) * static_cast<size_t>(d_rs) +
                              static_cast<size_t>(dpw[i] - 1) * static_cast<size_t>(d_ps) + 1u;
        if (dst_planes[i].size < d_need || !dst_planes[i].data) {
            if (err) *err = "destination plane buffer too small";
            return false;
        }
        const uint8_t* s = src_base + sp.offset;
        uint8_t* d = dst_planes[i].data;
        for (int32_t y = 0; y < dph[i]; ++y) {
            const int32_t sy = static_cast<int32_t>(
                static_cast<int64_t>(y) * sph[i] / dph[i]);
            const uint8_t* srow = s + static_cast<size_t>(sy) * static_cast<size_t>(s_rs);
            uint8_t* drow = d + static_cast<size_t>(y) * static_cast<size_t>(d_rs);
            for (int32_t x = 0; x < dpw[i]; ++x) {
                const int32_t sx = static_cast<int32_t>(
                    static_cast<int64_t>(x) * spw[i] / dpw[i]);
                drow[static_cast<size_t>(x) * static_cast<size_t>(d_ps)] =
                    srow[static_cast<size_t>(sx) * static_cast<size_t>(s_ps)];
            }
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

namespace {

inline uint8_t clamp_u8(int v) noexcept {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return static_cast<uint8_t>(v);
}

}  // namespace

bool compute_yuv420_dst_planes(uint8_t* dst_base, size_t dst_size,
                               int32_t width, int32_t height,
                               OutputPlaneDesc out_planes[3],
                               std::string* err) {
    if (!dst_base || !out_planes || width <= 0 || height <= 0) {
        if (err) *err = "invalid YUV420 destination arguments";
        return false;
    }
    // Single place for format 0x23 plane offsets/strides (tightly packed I420 default).
    const int32_t y_stride = width;
    const int32_t cw = (width + 1) / 2;
    const int32_t ch = (height + 1) / 2;
    const int32_t uv_stride = cw;
    const size_t y_size = static_cast<size_t>(y_stride) * static_cast<size_t>(height);
    const size_t uv_size = static_cast<size_t>(uv_stride) * static_cast<size_t>(ch);
    if (dst_size < y_size + 2 * uv_size) {
        if (err) *err = "destination YUV420 buffer too small";
        return false;
    }
    out_planes[0] = {dst_base, y_size, y_stride, 1};
    out_planes[1] = {dst_base + y_size, uv_size, uv_stride, 1};
    out_planes[2] = {dst_base + y_size + uv_size, uv_size, uv_stride, 1};
    return true;
}

bool copy_yuv420_to_rgba8888(const uint8_t* src_base, size_t src_size,
                             const std::vector<PlaneInfo>& src_planes,
                             int32_t width, int32_t height,
                             uint8_t* dst_rgba, size_t dst_size,
                             int32_t dst_row_stride,
                             std::string* err) {
    if (!src_base || !dst_rgba) {
        if (err) *err = "null YUV/RGBA buffer pointer";
        return false;
    }
    if (width <= 0 || height <= 0) {
        if (err) *err = "invalid frame dimensions";
        return false;
    }
    if (src_planes.size() < 3) {
        if (err) *err = "YUV420 source frame has fewer than 3 planes";
        return false;
    }
    const size_t min_dst_row = static_cast<size_t>(width) * 4u;
    if (dst_row_stride < 0 || static_cast<size_t>(dst_row_stride) < min_dst_row) {
        if (err) *err = "RGBA destination row stride too small";
        return false;
    }
    const size_t dst_required =
        static_cast<size_t>(height - 1) * static_cast<size_t>(dst_row_stride) + min_dst_row;
    if (dst_size < dst_required) {
        if (err) *err = "RGBA destination buffer too small";
        return false;
    }

    const int32_t cw = (width + 1) / 2;
    const int32_t ch = (height + 1) / 2;
    const PlaneInfo& p_y = src_planes[0];
    const PlaneInfo& p_u = src_planes[1];
    const PlaneInfo& p_v = src_planes[2];

    const int32_t y_ps = p_y.pixel_stride > 0 ? p_y.pixel_stride : 1;
    const int32_t y_rs = p_y.row_stride > 0 ? p_y.row_stride : width * y_ps;
    const int32_t u_ps = p_u.pixel_stride > 0 ? p_u.pixel_stride : 1;
    const int32_t u_rs = p_u.row_stride > 0 ? p_u.row_stride : cw * u_ps;
    const int32_t v_ps = p_v.pixel_stride > 0 ? p_v.pixel_stride : 1;
    const int32_t v_rs = p_v.row_stride > 0 ? p_v.row_stride : cw * v_ps;

    auto plane_ok = [&](const PlaneInfo& p, int32_t rs, int32_t ps, int32_t w, int32_t h) -> bool {
        if (p.offset > src_size || w <= 0 || h <= 0) return false;
        const size_t avail = src_size - p.offset;
        const size_t row_bytes = static_cast<size_t>(w - 1) * static_cast<size_t>(ps) + 1u;
        const size_t need = static_cast<size_t>(h - 1) * static_cast<size_t>(rs) + row_bytes;
        return avail >= need;
    };
    if (!plane_ok(p_y, y_rs, y_ps, width, height) ||
        !plane_ok(p_u, u_rs, u_ps, cw, ch) ||
        !plane_ok(p_v, v_rs, v_ps, cw, ch)) {
        if (err) *err = "YUV420 source plane out of bounds";
        return false;
    }

    const uint8_t* y_ptr = src_base + p_y.offset;
    const uint8_t* u_ptr = src_base + p_u.offset;
    const uint8_t* v_ptr = src_base + p_v.offset;

    // BT.601 full-range YUV -> RGBA_8888
    for (int32_t row = 0; row < height; ++row) {
        const uint8_t* y_row = y_ptr + static_cast<size_t>(row) * static_cast<size_t>(y_rs);
        const size_t crow = static_cast<size_t>(row / 2);
        const uint8_t* u_row = u_ptr + crow * static_cast<size_t>(u_rs);
        const uint8_t* v_row = v_ptr + crow * static_cast<size_t>(v_rs);
        uint8_t* dst_row = dst_rgba + static_cast<size_t>(row) * static_cast<size_t>(dst_row_stride);
        for (int32_t col = 0; col < width; ++col) {
            const int32_t ccol = col / 2;
            const int y = static_cast<int>(y_row[static_cast<size_t>(col) * static_cast<size_t>(y_ps)]);
            const int u = static_cast<int>(u_row[static_cast<size_t>(ccol) * static_cast<size_t>(u_ps)]) - 128;
            const int v = static_cast<int>(v_row[static_cast<size_t>(ccol) * static_cast<size_t>(v_ps)]) - 128;
            // Fixed-point BT.601 full-range (scaled by 256):
            //   R = Y + 1.402 * V
            //   G = Y - 0.344136 * U - 0.714136 * V
            //   B = Y + 1.772 * U
            const int r = y + ((359 * v + 128) >> 8);
            const int g = y - ((88 * u + 183 * v + 128) >> 8);
            const int b = y + ((454 * u + 128) >> 8);
            uint8_t* px = dst_row + static_cast<size_t>(col) * 4u;
            px[0] = clamp_u8(r);
            px[1] = clamp_u8(g);
            px[2] = clamp_u8(b);
            px[3] = 255;
        }
    }
    return true;
}

bool copy_yuv420_to_rgba8888_scaled(const uint8_t* src_base, size_t src_size,
                                    const std::vector<PlaneInfo>& src_planes,
                                    int32_t src_width, int32_t src_height,
                                    uint8_t* dst_rgba, size_t dst_size,
                                    int32_t dst_width, int32_t dst_height,
                                    int32_t dst_row_stride,
                                    std::string* err) {
    if (!src_base || !dst_rgba) {
        if (err) *err = "null YUV/RGBA buffer pointer";
        return false;
    }
    if (src_width <= 0 || src_height <= 0 || dst_width <= 0 || dst_height <= 0) {
        if (err) *err = "invalid frame dimensions";
        return false;
    }
    if (src_planes.size() < 3) {
        if (err) *err = "YUV420 source frame has fewer than 3 planes";
        return false;
    }
    const size_t min_dst_row = static_cast<size_t>(dst_width) * 4u;
    if (dst_row_stride < 0 || static_cast<size_t>(dst_row_stride) < min_dst_row) {
        if (err) *err = "RGBA destination row stride too small";
        return false;
    }
    const size_t dst_required =
        static_cast<size_t>(dst_height - 1) * static_cast<size_t>(dst_row_stride) + min_dst_row;
    if (dst_size < dst_required) {
        if (err) *err = "RGBA destination buffer too small";
        return false;
    }

    const int32_t cw = (src_width + 1) / 2;
    const int32_t ch = (src_height + 1) / 2;
    const PlaneInfo& p_y = src_planes[0];
    const PlaneInfo& p_u = src_planes[1];
    const PlaneInfo& p_v = src_planes[2];
    const int32_t y_ps = p_y.pixel_stride > 0 ? p_y.pixel_stride : 1;
    const int32_t y_rs = p_y.row_stride > 0 ? p_y.row_stride : src_width * y_ps;
    const int32_t u_ps = p_u.pixel_stride > 0 ? p_u.pixel_stride : 1;
    const int32_t u_rs = p_u.row_stride > 0 ? p_u.row_stride : cw * u_ps;
    const int32_t v_ps = p_v.pixel_stride > 0 ? p_v.pixel_stride : 1;
    const int32_t v_rs = p_v.row_stride > 0 ? p_v.row_stride : cw * v_ps;
    auto plane_ok = [&](const PlaneInfo& p, int32_t rs, int32_t ps, int32_t w, int32_t h) -> bool {
        if (p.offset > src_size || w <= 0 || h <= 0) return false;
        const size_t avail = src_size - p.offset;
        const size_t row_bytes = static_cast<size_t>(w - 1) * static_cast<size_t>(ps) + 1u;
        const size_t need = static_cast<size_t>(h - 1) * static_cast<size_t>(rs) + row_bytes;
        return avail >= need;
    };
    if (!plane_ok(p_y, y_rs, y_ps, src_width, src_height) ||
        !plane_ok(p_u, u_rs, u_ps, cw, ch) ||
        !plane_ok(p_v, v_rs, v_ps, cw, ch)) {
        if (err) *err = "YUV420 source plane out of bounds";
        return false;
    }
    const uint8_t* y_ptr = src_base + p_y.offset;
    const uint8_t* u_ptr = src_base + p_u.offset;
    const uint8_t* v_ptr = src_base + p_v.offset;

    for (int32_t row = 0; row < dst_height; ++row) {
        const int32_t sy = static_cast<int32_t>(
            static_cast<int64_t>(row) * src_height / dst_height);
        const int32_t cy = sy / 2;
        const uint8_t* y_row = y_ptr + static_cast<size_t>(sy) * static_cast<size_t>(y_rs);
        const uint8_t* u_row = u_ptr + static_cast<size_t>(cy) * static_cast<size_t>(u_rs);
        const uint8_t* v_row = v_ptr + static_cast<size_t>(cy) * static_cast<size_t>(v_rs);
        uint8_t* dst_row = dst_rgba + static_cast<size_t>(row) * static_cast<size_t>(dst_row_stride);
        for (int32_t col = 0; col < dst_width; ++col) {
            const int32_t sx = static_cast<int32_t>(
                static_cast<int64_t>(col) * src_width / dst_width);
            const int32_t cx = sx / 2;
            const int y = static_cast<int>(y_row[static_cast<size_t>(sx) * static_cast<size_t>(y_ps)]);
            const int u = static_cast<int>(u_row[static_cast<size_t>(cx) * static_cast<size_t>(u_ps)]) - 128;
            const int v = static_cast<int>(v_row[static_cast<size_t>(cx) * static_cast<size_t>(v_ps)]) - 128;
            const int r = y + ((359 * v + 128) >> 8);
            const int g = y - ((88 * u + 183 * v + 128) >> 8);
            const int b = y + ((454 * u + 128) >> 8);
            uint8_t* px = dst_row + static_cast<size_t>(col) * 4u;
            px[0] = clamp_u8(r);
            px[1] = clamp_u8(g);
            px[2] = clamp_u8(b);
            px[3] = 255;
        }
    }
    return true;
}

}  // namespace vine::camera
