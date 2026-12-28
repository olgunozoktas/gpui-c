#include "simd/simd_internal.h"

#include <immintrin.h>

static void avx2_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src, size_t count) {
    uint32_t sa = (src >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        __m256i vsrc = _mm256_set1_epi32((int)src);
        size_t i = 0U;
        for (; i + 8U <= count; i += 8U) {
            _mm256_storeu_si256((__m256i *)(void *)(dst + i), vsrc);
        }
        gpui_scalar_blend_solid_rgba8(dst + i, src, count - i);
        return;
    }

    __m256i vsrc = _mm256_set1_epi32((int)src);
    __m256i vzero = _mm256_setzero_si256();
    __m256i vinv = _mm256_set1_epi16((short)(255U - sa));
    __m256i v128 = _mm256_set1_epi16(128);

    size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)(dst + i));
        __m256i lo = _mm256_unpacklo_epi8(vd, vzero);
        __m256i hi = _mm256_unpackhi_epi8(vd, vzero);

        lo = _mm256_add_epi16(_mm256_mullo_epi16(lo, vinv), v128);
        lo = _mm256_srli_epi16(_mm256_add_epi16(lo, _mm256_srli_epi16(lo, 8)), 8);

        hi = _mm256_add_epi16(_mm256_mullo_epi16(hi, vinv), v128);
        hi = _mm256_srli_epi16(_mm256_add_epi16(hi, _mm256_srli_epi16(hi, 8)), 8);

        __m256i scaled = _mm256_packus_epi16(lo, hi);
        __m256i out = _mm256_adds_epu8(vsrc, scaled);
        _mm256_storeu_si256((__m256i *)(void *)(dst + i), out);
    }
    if (i < count) {
        gpui_scalar_blend_solid_rgba8(dst + i, src, count - i);
    }
}

static void avx2_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    __m256i vzero = _mm256_setzero_si256();
    __m256i v255 = _mm256_set1_epi16(255);
    __m256i v128 = _mm256_set1_epi16(128);
    __m256i shuf_alpha = _mm256_setr_epi8(
        6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15,
        6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15);

    size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        __m256i vs = _mm256_loadu_si256((const __m256i *)(const void *)(src + i));
        __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)(dst + i));

        __m256i s_lo = _mm256_unpacklo_epi8(vs, vzero);
        __m256i s_hi = _mm256_unpackhi_epi8(vs, vzero);
        __m256i inv_lo = _mm256_sub_epi16(v255, _mm256_shuffle_epi8(s_lo, shuf_alpha));
        __m256i inv_hi = _mm256_sub_epi16(v255, _mm256_shuffle_epi8(s_hi, shuf_alpha));

        __m256i d_lo = _mm256_unpacklo_epi8(vd, vzero);
        __m256i d_hi = _mm256_unpackhi_epi8(vd, vzero);

        d_lo = _mm256_add_epi16(_mm256_mullo_epi16(d_lo, inv_lo), v128);
        d_lo = _mm256_srli_epi16(_mm256_add_epi16(d_lo, _mm256_srli_epi16(d_lo, 8)), 8);

        d_hi = _mm256_add_epi16(_mm256_mullo_epi16(d_hi, inv_hi), v128);
        d_hi = _mm256_srli_epi16(_mm256_add_epi16(d_hi, _mm256_srli_epi16(d_hi, 8)), 8);

        __m256i out = _mm256_adds_epu8(vs, _mm256_packus_epi16(d_lo, d_hi));
        _mm256_storeu_si256((__m256i *)(void *)(dst + i), out);
    }
    if (i < count) {
        gpui_scalar_blend_span_rgba8(dst + i, src + i, count - i);
    }
}

static void avx2_hit_test_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    float px,
    float py,
    uint8_t *GPUI_RESTRICT out_mask) {
    __m256 vpx = _mm256_set1_ps(px);
    __m256 vpy = _mm256_set1_ps(py);
    __m256i vones = _mm256_set1_epi8(1);
    __m256i perm = _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7);
    size_t i = 0U;
    for (; i + 32U <= count; i += 32U) {
        __m256i mv[4];
        for (size_t k = 0U; k < 4U; ++k) {
            size_t off = i + k * 8U;
            __m256 x0 = _mm256_loadu_ps(rx + off);
            __m256 y0 = _mm256_loadu_ps(ry + off);
            __m256 x1 = _mm256_add_ps(x0, _mm256_loadu_ps(rw + off));
            __m256 y1 = _mm256_add_ps(y0, _mm256_loadu_ps(rh + off));
            __m256 m = _mm256_and_ps(
                _mm256_and_ps(_mm256_cmp_ps(vpx, x0, _CMP_GE_OQ), _mm256_cmp_ps(vpx, x1, _CMP_LT_OQ)),
                _mm256_and_ps(_mm256_cmp_ps(vpy, y0, _CMP_GE_OQ), _mm256_cmp_ps(vpy, y1, _CMP_LT_OQ)));
            mv[k] = _mm256_castps_si256(m);
        }
        /* In-lane packs followed by single 32-bit lane deinterleave */
        __m256i p01 = _mm256_packs_epi32(mv[0], mv[1]);
        __m256i p23 = _mm256_packs_epi32(mv[2], mv[3]);
        __m256i packed = _mm256_packs_epi16(p01, p23);
        __m256i ordered = _mm256_permutevar8x32_epi32(packed, perm);
        _mm256_storeu_si256((__m256i *)(void *)(out_mask + i), _mm256_and_si256(ordered, vones));
    }
    for (; i < count; ++i) {
        out_mask[i] = ((px >= rx[i]) & (px < rx[i] + rw[i]) & (py >= ry[i]) & (py < ry[i] + rh[i])) ? 1U : 0U;
    }
}

static void avx2_intersect_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    gpui_rect_f_t clip,
    uint8_t *GPUI_RESTRICT out_mask) {
    __m256 cx0 = _mm256_set1_ps(clip.x);
    __m256 cy0 = _mm256_set1_ps(clip.y);
    __m256 cx1 = _mm256_set1_ps(clip.x + clip.w);
    __m256 cy1 = _mm256_set1_ps(clip.y + clip.h);
    __m256 vzero = _mm256_setzero_ps();
    __m256i vones = _mm256_set1_epi8(1);
    __m256i perm = _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7);
    size_t i = 0U;
    for (; i + 32U <= count; i += 32U) {
        __m256i mv[4];
        for (size_t k = 0U; k < 4U; ++k) {
            size_t off = i + k * 8U;
            __m256 x0 = _mm256_loadu_ps(rx + off);
            __m256 y0 = _mm256_loadu_ps(ry + off);
            __m256 w = _mm256_loadu_ps(rw + off);
            __m256 h = _mm256_loadu_ps(rh + off);
            __m256 m = _mm256_and_ps(
                _mm256_and_ps(_mm256_cmp_ps(_mm256_add_ps(x0, w), cx0, _CMP_GT_OQ), _mm256_cmp_ps(x0, cx1, _CMP_LT_OQ)),
                _mm256_and_ps(_mm256_cmp_ps(_mm256_add_ps(y0, h), cy0, _CMP_GT_OQ), _mm256_cmp_ps(y0, cy1, _CMP_LT_OQ)));
            m = _mm256_and_ps(m, _mm256_and_ps(_mm256_cmp_ps(w, vzero, _CMP_GT_OQ), _mm256_cmp_ps(h, vzero, _CMP_GT_OQ)));
            mv[k] = _mm256_castps_si256(m);
        }
        __m256i p01 = _mm256_packs_epi32(mv[0], mv[1]);
        __m256i p23 = _mm256_packs_epi32(mv[2], mv[3]);
        __m256i packed = _mm256_packs_epi16(p01, p23);
        __m256i ordered = _mm256_permutevar8x32_epi32(packed, perm);
        _mm256_storeu_si256((__m256i *)(void *)(out_mask + i), _mm256_and_si256(ordered, vones));
    }
    float fx1 = clip.x + clip.w;
    float fy1 = clip.y + clip.h;
    for (; i < count; ++i) {
        out_mask[i] = ((rx[i] + rw[i] > clip.x) & (rx[i] < fx1) &
                       (ry[i] + rh[i] > clip.y) & (ry[i] < fy1) &
                       (rw[i] > 0.0f) & (rh[i] > 0.0f)) ? 1U : 0U;
    }
}

static void avx2_transform_points_2d(
    const gpui_mat4_t *mat,
    const float *GPUI_RESTRICT in_x,
    const float *GPUI_RESTRICT in_y,
    float *GPUI_RESTRICT out_x,
    float *GPUI_RESTRICT out_y,
    size_t count) {
    __m256 m00 = _mm256_set1_ps(mat->m[0]);
    __m256 m10 = _mm256_set1_ps(mat->m[1]);
    __m256 m01 = _mm256_set1_ps(mat->m[4]);
    __m256 m11 = _mm256_set1_ps(mat->m[5]);
    __m256 m03 = _mm256_set1_ps(mat->m[12]);
    __m256 m13 = _mm256_set1_ps(mat->m[13]);
    size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        __m256 x = _mm256_loadu_ps(in_x + i);
        __m256 y = _mm256_loadu_ps(in_y + i);
        __m256 ox = _mm256_fmadd_ps(m00, x, _mm256_fmadd_ps(m01, y, m03));
        __m256 oy = _mm256_fmadd_ps(m10, x, _mm256_fmadd_ps(m11, y, m13));
        _mm256_storeu_ps(out_x + i, ox);
        _mm256_storeu_ps(out_y + i, oy);
    }
    for (; i < count; ++i) {
        out_x[i] = mat->m[0] * in_x[i] + mat->m[4] * in_y[i] + mat->m[12];
        out_y[i] = mat->m[1] * in_x[i] + mat->m[5] * in_y[i] + mat->m[13];
    }
}

static bool avx2_validate_utf8(const uint8_t *data, size_t len) {
    if (data == nullptr && len > 0U) {
        return false;
    }
    size_t i = 0U;
    while (i + 32U <= len) {
        __m256i chunk = _mm256_loadu_si256((const __m256i *)(const void *)(data + i));
        int mask = _mm256_movemask_epi8(chunk);
        if (mask == 0) {
            i += 32U;
        } else {
            i += (size_t)__builtin_ctz((unsigned int)mask);
            if (!gpui_scalar_validate_utf8_non_ascii_run(data, len, &i)) {
                return false;
            }
        }
    }
    return gpui_scalar_validate_utf8_from(data, len, i);
}

const gpui_simd_ops_t gpui_simd_ops_avx2 = {
    .level = GPUI_SIMD_LEVEL_AVX2,
    .name = "x86_64 AVX2 + FMA (256-bit)",
    .blend_solid_rgba8 = avx2_blend_solid_rgba8,
    .blend_span_rgba8 = avx2_blend_span_rgba8,
    .hit_test_rects_soa = avx2_hit_test_rects_soa,
    .intersect_rects_soa = avx2_intersect_rects_soa,
    .transform_points_2d = avx2_transform_points_2d,
    .validate_utf8 = avx2_validate_utf8,
};
