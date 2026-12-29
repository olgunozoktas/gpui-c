#include "simd/simd_internal.h"

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>

static void neon_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src_premul_rgba, size_t count) {
    uint32_t sa = (src_premul_rgba >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        uint32x4_t vsrc = vdupq_n_u32(src_premul_rgba);
        size_t i = 0U;
        for (; i + 4U <= count; i += 4U) {
            vst1q_u32(dst + i, vsrc);
        }
        gpui_scalar_blend_solid_rgba8(dst + i, src_premul_rgba, count - i);
        return;
    }

    uint16_t inv_a = (uint16_t)(255U - sa);
    uint8x16_t vsrc = vreinterpretq_u8_u32(vdupq_n_u32(src_premul_rgba));
    uint16x8_t vinv = vdupq_n_u16(inv_a);
    uint16x8_t vround = vdupq_n_u16(128U);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        uint8x16_t vd = vreinterpretq_u8_u32(vld1q_u32(dst + i));
        uint16x8_t lo = vmovl_u8(vget_low_u8(vd));
        uint16x8_t hi = vmovl_u8(vget_high_u8(vd));

        uint16x8_t plo = vmlaq_u16(vround, lo, vinv);
        plo = vshrq_n_u16(vaddq_u16(plo, vshrq_n_u16(plo, 8)), 8);

        uint16x8_t phi = vmlaq_u16(vround, hi, vinv);
        phi = vshrq_n_u16(vaddq_u16(phi, vshrq_n_u16(phi, 8)), 8);

        uint8x16_t scaled = vcombine_u8(vqmovn_u16(plo), vqmovn_u16(phi));
        uint8x16_t out = vqaddq_u8(vsrc, scaled);
        vst1q_u32(dst + i, vreinterpretq_u32_u8(out));
    }
    gpui_scalar_blend_solid_rgba8(dst + i, src_premul_rgba, count - i);
}

static void neon_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    static const uint8_t kAlphaIdx[16] = {3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15};
    uint8x16_t vidx = vld1q_u8(kAlphaIdx);
    uint16x8_t v255 = vdupq_n_u16(255U);
    uint16x8_t vround = vdupq_n_u16(128U);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        uint8x16_t vs = vreinterpretq_u8_u32(vld1q_u32(src + i));
        uint8x16_t vd = vreinterpretq_u8_u32(vld1q_u32(dst + i));

        uint8x16_t sa_bytes = vqtbl1q_u8(vs, vidx);
        uint16x8_t inv_lo = vsubq_u16(v255, vmovl_u8(vget_low_u8(sa_bytes)));
        uint16x8_t inv_hi = vsubq_u16(v255, vmovl_u8(vget_high_u8(sa_bytes)));

        uint16x8_t dlo = vmovl_u8(vget_low_u8(vd));
        uint16x8_t dhi = vmovl_u8(vget_high_u8(vd));

        uint16x8_t plo = vmlaq_u16(vround, dlo, inv_lo);
        plo = vshrq_n_u16(vaddq_u16(plo, vshrq_n_u16(plo, 8)), 8);

        uint16x8_t phi = vmlaq_u16(vround, dhi, inv_hi);
        phi = vshrq_n_u16(vaddq_u16(phi, vshrq_n_u16(phi, 8)), 8);

        uint8x16_t scaled = vcombine_u8(vqmovn_u16(plo), vqmovn_u16(phi));
        vst1q_u32(dst + i, vreinterpretq_u32_u8(vqaddq_u8(vs, scaled)));
    }
    gpui_scalar_blend_span_rgba8(dst + i, src + i, count - i);
}

static inline uint32x4_t neon_hit_4(
    const float *rx, const float *ry, const float *rw, const float *rh,
    float32x4_t vpx, float32x4_t vpy) {
    float32x4_t x = vld1q_f32(rx);
    float32x4_t y = vld1q_f32(ry);
    float32x4_t x2 = vaddq_f32(x, vld1q_f32(rw));
    float32x4_t y2 = vaddq_f32(y, vld1q_f32(rh));
    uint32x4_t c1 = vcgeq_f32(vpx, x);
    uint32x4_t c2 = vcleq_f32(vpx, x2);
    uint32x4_t c3 = vcgeq_f32(vpy, y);
    uint32x4_t c4 = vcleq_f32(vpy, y2);
    return vandq_u32(vandq_u32(c1, c2), vandq_u32(c3, c4));
}

static void neon_hit_test_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    float px,
    float py,
    uint8_t *GPUI_RESTRICT out_mask) {
    float32x4_t vpx = vdupq_n_f32(px);
    float32x4_t vpy = vdupq_n_f32(py);
    uint8x16_t vones = vdupq_n_u8(1U);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        uint32x4_t m0 = neon_hit_4(rx + i, ry + i, rw + i, rh + i, vpx, vpy);
        uint32x4_t m1 = neon_hit_4(rx + i + 4U, ry + i + 4U, rw + i + 4U, rh + i + 4U, vpx, vpy);
        uint32x4_t m2 = neon_hit_4(rx + i + 8U, ry + i + 8U, rw + i + 8U, rh + i + 8U, vpx, vpy);
        uint32x4_t m3 = neon_hit_4(rx + i + 12U, ry + i + 12U, rw + i + 12U, rh + i + 12U, vpx, vpy);
        uint16x8_t p01 = vcombine_u16(vmovn_u32(m0), vmovn_u32(m1));
        uint16x8_t p23 = vcombine_u16(vmovn_u32(m2), vmovn_u32(m3));
        uint8x16_t bytes = vandq_u8(vcombine_u8(vmovn_u16(p01), vmovn_u16(p23)), vones);
        vst1q_u8(out_mask + i, bytes);
    }
    gpui_simd_ops_scalar.hit_test_rects_soa(
        rx + i, ry + i, rw + i, rh + i, count - i, px, py, out_mask + i);
}

static inline uint32x4_t neon_isect_4(
    const float *rx, const float *ry, const float *rw, const float *rh,
    float32x4_t cx0, float32x4_t cy0, float32x4_t cx1, float32x4_t cy1) {
    float32x4_t x0 = vld1q_f32(rx);
    float32x4_t y0 = vld1q_f32(ry);
    float32x4_t x1 = vaddq_f32(x0, vld1q_f32(rw));
    float32x4_t y1 = vaddq_f32(y0, vld1q_f32(rh));
    uint32x4_t c1 = vcltq_f32(x0, cx1);
    uint32x4_t c2 = vcgtq_f32(x1, cx0);
    uint32x4_t c3 = vcltq_f32(y0, cy1);
    uint32x4_t c4 = vcgtq_f32(y1, cy0);
    return vandq_u32(vandq_u32(c1, c2), vandq_u32(c3, c4));
}

static void neon_intersect_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    gpui_rect_f_t clip,
    uint8_t *GPUI_RESTRICT out_mask) {
    float32x4_t cx0 = vdupq_n_f32(clip.x);
    float32x4_t cy0 = vdupq_n_f32(clip.y);
    float32x4_t cx1 = vdupq_n_f32(clip.x + clip.w);
    float32x4_t cy1 = vdupq_n_f32(clip.y + clip.h);
    uint8x16_t vones = vdupq_n_u8(1U);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        uint32x4_t m0 = neon_isect_4(rx + i, ry + i, rw + i, rh + i, cx0, cy0, cx1, cy1);
        uint32x4_t m1 = neon_isect_4(rx + i + 4U, ry + i + 4U, rw + i + 4U, rh + i + 4U, cx0, cy0, cx1, cy1);
        uint32x4_t m2 = neon_isect_4(rx + i + 8U, ry + i + 8U, rw + i + 8U, rh + i + 8U, cx0, cy0, cx1, cy1);
        uint32x4_t m3 = neon_isect_4(rx + i + 12U, ry + i + 12U, rw + i + 12U, rh + i + 12U, cx0, cy0, cx1, cy1);
        uint16x8_t p01 = vcombine_u16(vmovn_u32(m0), vmovn_u32(m1));
        uint16x8_t p23 = vcombine_u16(vmovn_u32(m2), vmovn_u32(m3));
        uint8x16_t bytes = vandq_u8(vcombine_u8(vmovn_u16(p01), vmovn_u16(p23)), vones);
        vst1q_u8(out_mask + i, bytes);
    }
    gpui_simd_ops_scalar.intersect_rects_soa(
        rx + i, ry + i, rw + i, rh + i, count - i, clip, out_mask + i);
}

static void neon_transform_points_2d(
    const gpui_mat4_t *mat,
    const float *GPUI_RESTRICT in_x,
    const float *GPUI_RESTRICT in_y,
    float *GPUI_RESTRICT out_x,
    float *GPUI_RESTRICT out_y,
    size_t count) {
    float32x4_t m0 = vdupq_n_f32(mat->m[0]);
    float32x4_t m4 = vdupq_n_f32(mat->m[4]);
    float32x4_t m12 = vdupq_n_f32(mat->m[12]);
    float32x4_t m1 = vdupq_n_f32(mat->m[1]);
    float32x4_t m5 = vdupq_n_f32(mat->m[5]);
    float32x4_t m13 = vdupq_n_f32(mat->m[13]);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        float32x4_t x = vld1q_f32(in_x + i);
        float32x4_t y = vld1q_f32(in_y + i);
        float32x4_t ox = vfmaq_f32(vfmaq_f32(m12, m0, x), m4, y);
        float32x4_t oy = vfmaq_f32(vfmaq_f32(m13, m1, x), m5, y);
        vst1q_f32(out_x + i, ox);
        vst1q_f32(out_y + i, oy);
    }
    gpui_simd_ops_scalar.transform_points_2d(mat, in_x + i, in_y + i, out_x + i, out_y + i, count - i);
}

static bool neon_validate_utf8(const uint8_t *data, size_t len) {
    if (len == 0U) {
        return true;
    }
    if (data == nullptr) {
        return false;
    }
    size_t i = 0U;
    while (i + 16U <= len) {
        uint8x16_t v = vld1q_u8(data + i);
        if (vmaxvq_u8(v) < 0x80U) {
            i += 16U;
            continue;
        }
        while (i < len && data[i] < 0x80U) {
            i += 1U;
        }
        if (!gpui_scalar_validate_utf8_non_ascii_run(data, len, &i)) {
            return false;
        }
    }
    return gpui_scalar_validate_utf8_from(data, len, i);
}

const gpui_simd_ops_t gpui_simd_ops_neon = {
    .level = GPUI_SIMD_LEVEL_NEON,
    .name = "ARM64 NEON (128-bit)",
    .blend_solid_rgba8 = neon_blend_solid_rgba8,
    .blend_span_rgba8 = neon_blend_span_rgba8,
    .hit_test_rects_soa = neon_hit_test_rects_soa,
    .intersect_rects_soa = neon_intersect_rects_soa,
    .transform_points_2d = neon_transform_points_2d,
    .validate_utf8 = neon_validate_utf8,
};
#endif /* __aarch64__ || _M_ARM64 */
