#include "simd/simd_internal.h"

#include <smmintrin.h>

static void sse42_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src, size_t count) {
    uint32_t sa = (src >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        __m128i vsrc = _mm_set1_epi32((int)src);
        size_t i = 0U;
        for (; i + 4U <= count; i += 4U) {
            _mm_storeu_si128((__m128i *)(void *)(dst + i), vsrc);
        }
        gpui_scalar_blend_solid_rgba8(dst + i, src, count - i);
        return;
    }

    __m128i vsrc = _mm_set1_epi32((int)src);
    __m128i vzero = _mm_setzero_si128();
    __m128i vinv = _mm_set1_epi16((short)(255U - sa));
    __m128i v128 = _mm_set1_epi16(128);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        __m128i vd = _mm_loadu_si128((const __m128i *)(const void *)(dst + i));
        __m128i lo = _mm_unpacklo_epi8(vd, vzero);
        __m128i hi = _mm_unpackhi_epi8(vd, vzero);

        lo = _mm_add_epi16(_mm_mullo_epi16(lo, vinv), v128);
        lo = _mm_srli_epi16(_mm_add_epi16(lo, _mm_srli_epi16(lo, 8)), 8);

        hi = _mm_add_epi16(_mm_mullo_epi16(hi, vinv), v128);
        hi = _mm_srli_epi16(_mm_add_epi16(hi, _mm_srli_epi16(hi, 8)), 8);

        __m128i scaled = _mm_packus_epi16(lo, hi);
        __m128i out = _mm_adds_epu8(vsrc, scaled);
        _mm_storeu_si128((__m128i *)(void *)(dst + i), out);
    }
    if (i < count) {
        gpui_scalar_blend_solid_rgba8(dst + i, src, count - i);
    }
}

static void sse42_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    __m128i vzero = _mm_setzero_si128();
    __m128i v255 = _mm_set1_epi16(255);
    __m128i v128 = _mm_set1_epi16(128);
    __m128i shuf_alpha_lo = _mm_setr_epi8(6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        __m128i vs = _mm_loadu_si128((const __m128i *)(const void *)(src + i));
        __m128i vd = _mm_loadu_si128((const __m128i *)(const void *)(dst + i));

        __m128i s_lo = _mm_unpacklo_epi8(vs, vzero);
        __m128i s_hi = _mm_unpackhi_epi8(vs, vzero);
        __m128i a_lo = _mm_shuffle_epi8(s_lo, shuf_alpha_lo);
        __m128i a_hi = _mm_shuffle_epi8(s_hi, shuf_alpha_lo);
        __m128i inv_lo = _mm_sub_epi16(v255, a_lo);
        __m128i inv_hi = _mm_sub_epi16(v255, a_hi);

        __m128i d_lo = _mm_unpacklo_epi8(vd, vzero);
        __m128i d_hi = _mm_unpackhi_epi8(vd, vzero);

        d_lo = _mm_add_epi16(_mm_mullo_epi16(d_lo, inv_lo), v128);
        d_lo = _mm_srli_epi16(_mm_add_epi16(d_lo, _mm_srli_epi16(d_lo, 8)), 8);

        d_hi = _mm_add_epi16(_mm_mullo_epi16(d_hi, inv_hi), v128);
        d_hi = _mm_srli_epi16(_mm_add_epi16(d_hi, _mm_srli_epi16(d_hi, 8)), 8);

        __m128i out = _mm_adds_epu8(vs, _mm_packus_epi16(d_lo, d_hi));
        _mm_storeu_si128((__m128i *)(void *)(dst + i), out);
    }
    if (i < count) {
        gpui_scalar_blend_span_rgba8(dst + i, src + i, count - i);
    }
}

static void sse42_hit_test_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    float px,
    float py,
    uint8_t *GPUI_RESTRICT out_mask) {
    __m128 vpx = _mm_set1_ps(px);
    __m128 vpy = _mm_set1_ps(py);
    __m128i vones = _mm_set1_epi8(1);
    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m128i m0 = _mm_castps_si128(_mm_and_ps(
            _mm_and_ps(_mm_cmpge_ps(vpx, _mm_loadu_ps(rx + i + 0U)), _mm_cmplt_ps(vpx, _mm_add_ps(_mm_loadu_ps(rx + i + 0U), _mm_loadu_ps(rw + i + 0U)))),
            _mm_and_ps(_mm_cmpge_ps(vpy, _mm_loadu_ps(ry + i + 0U)), _mm_cmplt_ps(vpy, _mm_add_ps(_mm_loadu_ps(ry + i + 0U), _mm_loadu_ps(rh + i + 0U))))));
        __m128i m1 = _mm_castps_si128(_mm_and_ps(
            _mm_and_ps(_mm_cmpge_ps(vpx, _mm_loadu_ps(rx + i + 4U)), _mm_cmplt_ps(vpx, _mm_add_ps(_mm_loadu_ps(rx + i + 4U), _mm_loadu_ps(rw + i + 4U)))),
            _mm_and_ps(_mm_cmpge_ps(vpy, _mm_loadu_ps(ry + i + 4U)), _mm_cmplt_ps(vpy, _mm_add_ps(_mm_loadu_ps(ry + i + 4U), _mm_loadu_ps(rh + i + 4U))))));
        __m128i m2 = _mm_castps_si128(_mm_and_ps(
            _mm_and_ps(_mm_cmpge_ps(vpx, _mm_loadu_ps(rx + i + 8U)), _mm_cmplt_ps(vpx, _mm_add_ps(_mm_loadu_ps(rx + i + 8U), _mm_loadu_ps(rw + i + 8U)))),
            _mm_and_ps(_mm_cmpge_ps(vpy, _mm_loadu_ps(ry + i + 8U)), _mm_cmplt_ps(vpy, _mm_add_ps(_mm_loadu_ps(ry + i + 8U), _mm_loadu_ps(rh + i + 8U))))));
        __m128i m3 = _mm_castps_si128(_mm_and_ps(
            _mm_and_ps(_mm_cmpge_ps(vpx, _mm_loadu_ps(rx + i + 12U)), _mm_cmplt_ps(vpx, _mm_add_ps(_mm_loadu_ps(rx + i + 12U), _mm_loadu_ps(rw + i + 12U)))),
            _mm_and_ps(_mm_cmpge_ps(vpy, _mm_loadu_ps(ry + i + 12U)), _mm_cmplt_ps(vpy, _mm_add_ps(_mm_loadu_ps(ry + i + 12U), _mm_loadu_ps(rh + i + 12U))))));
        __m128i p01 = _mm_packs_epi32(m0, m1);
        __m128i p23 = _mm_packs_epi32(m2, m3);
        __m128i bytes = _mm_and_si128(_mm_packs_epi16(p01, p23), vones);
        _mm_storeu_si128((__m128i *)(void *)(out_mask + i), bytes);
    }
    for (; i < count; ++i) {
        out_mask[i] = ((px >= rx[i]) & (px < rx[i] + rw[i]) & (py >= ry[i]) & (py < ry[i] + rh[i])) ? 1U : 0U;
    }
}

static void sse42_intersect_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    gpui_rect_f_t clip,
    uint8_t *GPUI_RESTRICT out_mask) {
    __m128 cx0 = _mm_set1_ps(clip.x);
    __m128 cy0 = _mm_set1_ps(clip.y);
    __m128 cx1 = _mm_set1_ps(clip.x + clip.w);
    __m128 cy1 = _mm_set1_ps(clip.y + clip.h);
    __m128 vzero = _mm_setzero_ps();
    __m128i vones = _mm_set1_epi8(1);
    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m128i mv[4];
        for (size_t k = 0U; k < 4U; ++k) {
            size_t off = i + k * 4U;
            __m128 x0 = _mm_loadu_ps(rx + off);
            __m128 y0 = _mm_loadu_ps(ry + off);
            __m128 w = _mm_loadu_ps(rw + off);
            __m128 h = _mm_loadu_ps(rh + off);
            __m128 m = _mm_and_ps(
                _mm_and_ps(_mm_cmpgt_ps(_mm_add_ps(x0, w), cx0), _mm_cmplt_ps(x0, cx1)),
                _mm_and_ps(_mm_cmpgt_ps(_mm_add_ps(y0, h), cy0), _mm_cmplt_ps(y0, cy1)));
            m = _mm_and_ps(m, _mm_and_ps(_mm_cmpgt_ps(w, vzero), _mm_cmpgt_ps(h, vzero)));
            mv[k] = _mm_castps_si128(m);
        }
        __m128i bytes = _mm_and_si128(_mm_packs_epi16(_mm_packs_epi32(mv[0], mv[1]), _mm_packs_epi32(mv[2], mv[3])), vones);
        _mm_storeu_si128((__m128i *)(void *)(out_mask + i), bytes);
    }
    float fx1 = clip.x + clip.w;
    float fy1 = clip.y + clip.h;
    for (; i < count; ++i) {
        out_mask[i] = ((rx[i] + rw[i] > clip.x) & (rx[i] < fx1) &
                       (ry[i] + rh[i] > clip.y) & (ry[i] < fy1) &
                       (rw[i] > 0.0f) & (rh[i] > 0.0f)) ? 1U : 0U;
    }
}

static void sse42_transform_points_2d(
    const gpui_mat4_t *mat,
    const float *GPUI_RESTRICT in_x,
    const float *GPUI_RESTRICT in_y,
    float *GPUI_RESTRICT out_x,
    float *GPUI_RESTRICT out_y,
    size_t count) {
    __m128 m00 = _mm_set1_ps(mat->m[0]);
    __m128 m10 = _mm_set1_ps(mat->m[1]);
    __m128 m01 = _mm_set1_ps(mat->m[4]);
    __m128 m11 = _mm_set1_ps(mat->m[5]);
    __m128 m03 = _mm_set1_ps(mat->m[12]);
    __m128 m13 = _mm_set1_ps(mat->m[13]);
    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        __m128 x = _mm_loadu_ps(in_x + i);
        __m128 y = _mm_loadu_ps(in_y + i);
        __m128 ox = _mm_add_ps(_mm_add_ps(_mm_mul_ps(m00, x), _mm_mul_ps(m01, y)), m03);
        __m128 oy = _mm_add_ps(_mm_add_ps(_mm_mul_ps(m10, x), _mm_mul_ps(m11, y)), m13);
        _mm_storeu_ps(out_x + i, ox);
        _mm_storeu_ps(out_y + i, oy);
    }
    for (; i < count; ++i) {
        out_x[i] = mat->m[0] * in_x[i] + mat->m[4] * in_y[i] + mat->m[12];
        out_y[i] = mat->m[1] * in_x[i] + mat->m[5] * in_y[i] + mat->m[13];
    }
}

static bool sse42_validate_utf8(const uint8_t *data, size_t len) {
    if (data == nullptr && len > 0U) {
        return false;
    }
    size_t i = 0U;
    while (i + 16U <= len) {
        __m128i chunk = _mm_loadu_si128((const __m128i *)(const void *)(data + i));
        int mask = _mm_movemask_epi8(chunk);
        if (mask == 0) {
            i += 16U;
        } else {
            i += (size_t)__builtin_ctz((unsigned int)mask);
            if (!gpui_scalar_validate_utf8_non_ascii_run(data, len, &i)) {
                return false;
            }
        }
    }
    return gpui_scalar_validate_utf8_from(data, len, i);
}

const gpui_simd_ops_t gpui_simd_ops_sse42 = {
    .level = GPUI_SIMD_LEVEL_SSE42,
    .name = "x86_64 SSE4.2 (128-bit)",
    .blend_solid_rgba8 = sse42_blend_solid_rgba8,
    .blend_span_rgba8 = sse42_blend_span_rgba8,
    .hit_test_rects_soa = sse42_hit_test_rects_soa,
    .intersect_rects_soa = sse42_intersect_rects_soa,
    .transform_points_2d = sse42_transform_points_2d,
    .validate_utf8 = sse42_validate_utf8,
};
