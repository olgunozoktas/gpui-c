#include "simd/simd_internal.h"
#include <string.h>

GPUI_INLINE uint32_t swar_sat_add_pairs(uint32_t a, uint32_t b) {
    /* Each 16-bit lane holds [0..255]; sum is in [0..510] (no inter-lane carry).
     * Bit 8 (0x0100) marks overflow; subtracting (ov >> 8) yields 0x00FF mask. */
    uint32_t s = a + b;
    uint32_t ov = s & 0x01000100U;
    return (s | (ov - (ov >> 8U))) & 0x00FF00FFU;
}

GPUI_INLINE uint32_t swar_blend_premul_pixel(uint32_t d, uint32_t src_rb, uint32_t src_ga, uint32_t inv_a) {
    uint32_t d_rb = (d & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_rb = ((d_rb + ((d_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t d_ga = ((d >> 8U) & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_ga = ((d_ga + ((d_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    return swar_sat_add_pairs(src_rb, d_rb) | (swar_sat_add_pairs(src_ga, d_ga) << 8U);
}

void gpui_scalar_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src, size_t count) {
    uint32_t sa = (src >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        for (size_t i = 0U; i < count; ++i) {
            dst[i] = src;
        }
        return;
    }
    const uint32_t inv_a = 255U - sa;
    const uint32_t src_rb = src & 0x00FF00FFU;
    const uint32_t src_ga = (src >> 8U) & 0x00FF00FFU;

    for (size_t i = 0U; i < count; ++i) {
        dst[i] = swar_blend_premul_pixel(dst[i], src_rb, src_ga, inv_a);
    }
}

void gpui_scalar_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    for (size_t i = 0U; i < count; ++i) {
        uint32_t s = src[i];
        uint32_t sa = (s >> 24U) & 0xFFU;
        if (sa == 0U) {
            continue;
        }
        if (sa == 255U) {
            dst[i] = s;
            continue;
        }
        dst[i] = swar_blend_premul_pixel(dst[i], s & 0x00FF00FFU, (s >> 8U) & 0x00FF00FFU, 255U - sa);
    }
}

static void scalar_hit_test_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    float px,
    float py,
    uint8_t *GPUI_RESTRICT out_mask) {
    for (size_t i = 0U; i < count; ++i) {
        float x0 = rx[i];
        float y0 = ry[i];
        float x1 = x0 + rw[i];
        float y1 = y0 + rh[i];
        bool hit = (px >= x0) & (px < x1) & (py >= y0) & (py < y1);
        out_mask[i] = hit ? 1U : 0U;
    }
}

static void scalar_intersect_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    gpui_rect_f_t clip,
    uint8_t *GPUI_RESTRICT out_mask) {
    float cx0 = clip.x;
    float cy0 = clip.y;
    float cx1 = clip.x + clip.w;
    float cy1 = clip.y + clip.h;
    for (size_t i = 0U; i < count; ++i) {
        float x0 = rx[i];
        float y0 = ry[i];
        float x1 = x0 + rw[i];
        float y1 = y0 + rh[i];
        bool vis = (x1 > cx0) & (x0 < cx1) & (y1 > cy0) & (y0 < cy1) & (rw[i] > 0.0f) & (rh[i] > 0.0f);
        out_mask[i] = vis ? 1U : 0U;
    }
}

static void scalar_transform_points_2d(
    const gpui_mat4_t *mat,
    const float *GPUI_RESTRICT in_x,
    const float *GPUI_RESTRICT in_y,
    float *GPUI_RESTRICT out_x,
    float *GPUI_RESTRICT out_y,
    size_t count) {
    float m00 = mat->m[0];
    float m10 = mat->m[1];
    float m01 = mat->m[4];
    float m11 = mat->m[5];
    float m03 = mat->m[12];
    float m13 = mat->m[13];
    for (size_t i = 0U; i < count; ++i) {
        float x = in_x[i];
        float y = in_y[i];
        out_x[i] = m00 * x + m01 * y + m03;
        out_y[i] = m10 * x + m11 * y + m13;
    }
}

bool gpui_scalar_validate_utf8_non_ascii_run(const uint8_t *data, size_t len, size_t *io_idx) {
    size_t i = *io_idx;
    while (i < len) {
        uint8_t b0 = data[i];
        if (b0 < 0x80U) {
            break; /* Back to ASCII -> resume SIMD scanning! */
        }
        if (b0 >= 0xC2U && b0 <= 0xDFU) {
            if (i + 1U >= len || (data[i + 1U] & 0xC0U) != 0x80U) { return false; }
            i += 2U;
        } else if (b0 >= 0xE0U && b0 <= 0xEFU) {
            if (i + 2U >= len) { return false; }
            uint8_t b1 = data[i + 1U];
            uint8_t b2 = data[i + 2U];
            if ((b1 & 0xC0U) != 0x80U || (b2 & 0xC0U) != 0x80U) { return false; }
            if (b0 == 0xE0U && b1 < 0xA0U) { return false; }
            if (b0 == 0xEDU && b1 >= 0xA0U) { return false; }
            i += 3U;
        } else if (b0 >= 0xF0U && b0 <= 0xF4U) {
            if (i + 3U >= len) { return false; }
            uint8_t b1 = data[i + 1U];
            uint8_t b2 = data[i + 2U];
            uint8_t b3 = data[i + 3U];
            if ((b1 & 0xC0U) != 0x80U || (b2 & 0xC0U) != 0x80U || (b3 & 0xC0U) != 0x80U) { return false; }
            if (b0 == 0xF0U && b1 < 0x90U) { return false; }
            if (b0 == 0xF4U && b1 > 0x8FU) { return false; }
            i += 4U;
        } else {
            return false;
        }
    }
    *io_idx = i;
    return true;
}

bool gpui_scalar_validate_utf8_from(const uint8_t *data, size_t len, size_t i) {
    while (i < len) {
        while (i + 8U <= len) {
            uint64_t w;
            memcpy(&w, data + i, 8U);
            if ((w & 0x8080808080808080ULL) != 0ULL) {
                break;
            }
            i += 8U;
        }
        while (i < len && data[i] < 0x80U) {
            i += 1U;
        }
        if (i < len && !gpui_scalar_validate_utf8_non_ascii_run(data, len, &i)) {
            return false;
        }
    }
    return true;
}

static bool scalar_validate_utf8(const uint8_t *data, size_t len) {
    if (data == nullptr && len > 0U) {
        return false;
    }
    return gpui_scalar_validate_utf8_from(data, len, 0U);
}

const gpui_simd_ops_t gpui_simd_ops_scalar = {
    .level = GPUI_SIMD_LEVEL_SCALAR,
    .name = "Scalar (ISO C23 Reference)",
    .blend_solid_rgba8 = gpui_scalar_blend_solid_rgba8,
    .blend_span_rgba8 = gpui_scalar_blend_span_rgba8,
    .hit_test_rects_soa = scalar_hit_test_rects_soa,
    .intersect_rects_soa = scalar_intersect_rects_soa,
    .transform_points_2d = scalar_transform_points_2d,
    .validate_utf8 = scalar_validate_utf8,
};
