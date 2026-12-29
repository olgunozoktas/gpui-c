#include "simd/simd_internal.h"

#include <immintrin.h>

static void avx512_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src, size_t count) {
    uint32_t sa = (src >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        __m512i vsrc = _mm512_set1_epi32((int)src);
        size_t i = 0U;
        for (; i + 16U <= count; i += 16U) {
            _mm512_storeu_si512((void *)(dst + i), vsrc);
        }
        size_t rem = count - i;
        if (rem > 0U) {
            __mmask16 k = (__mmask16)((1U << rem) - 1U);
            _mm512_mask_storeu_epi32((void *)(dst + i), k, vsrc);
        }
        return;
    }

    __m512i vsrc = _mm512_set1_epi32((int)src);
    __m512i vzero = _mm512_setzero_si512();
    __m512i vinv = _mm512_set1_epi16((short)(255U - sa));
    __m512i v128 = _mm512_set1_epi16(128);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m512i vd = _mm512_loadu_si512((const void *)(dst + i));
        __m512i lo = _mm512_unpacklo_epi8(vd, vzero);
        __m512i hi = _mm512_unpackhi_epi8(vd, vzero);

        lo = _mm512_add_epi16(_mm512_mullo_epi16(lo, vinv), v128);
        lo = _mm512_srli_epi16(_mm512_add_epi16(lo, _mm512_srli_epi16(lo, 8)), 8);

        hi = _mm512_add_epi16(_mm512_mullo_epi16(hi, vinv), v128);
        hi = _mm512_srli_epi16(_mm512_add_epi16(hi, _mm512_srli_epi16(hi, 8)), 8);

        __m512i scaled = _mm512_packus_epi16(lo, hi);
        __m512i out = _mm512_adds_epu8(vsrc, scaled);
        _mm512_storeu_si512((void *)(dst + i), out);
    }
    size_t rem = count - i;
    if (rem > 0U) {
        __mmask16 k = (__mmask16)((1U << rem) - 1U);
        __m512i vd = _mm512_maskz_loadu_epi32(k, (const void *)(dst + i));
        __m512i lo = _mm512_unpacklo_epi8(vd, vzero);
        __m512i hi = _mm512_unpackhi_epi8(vd, vzero);
        lo = _mm512_add_epi16(_mm512_mullo_epi16(lo, vinv), v128);
        lo = _mm512_srli_epi16(_mm512_add_epi16(lo, _mm512_srli_epi16(lo, 8)), 8);
        hi = _mm512_add_epi16(_mm512_mullo_epi16(hi, vinv), v128);
        hi = _mm512_srli_epi16(_mm512_add_epi16(hi, _mm512_srli_epi16(hi, 8)), 8);
        __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi));
        _mm512_mask_storeu_epi32((void *)(dst + i), k, out);
    }
}

static void avx512_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    __m512i vzero = _mm512_setzero_si512();
    __m512i v255 = _mm512_set1_epi16(255);
    __m512i v128 = _mm512_set1_epi16(128);
    __m512i shuf_alpha = _mm512_set_epi8(
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m512i vs = _mm512_loadu_si512((const void *)(src + i));
        __m512i vd = _mm512_loadu_si512((const void *)(dst + i));

        __m512i s_lo = _mm512_unpacklo_epi8(vs, vzero);
        __m512i s_hi = _mm512_unpackhi_epi8(vs, vzero);
        __m512i inv_lo = _mm512_sub_epi16(v255, _mm512_shuffle_epi8(s_lo, shuf_alpha));
        __m512i inv_hi = _mm512_sub_epi16(v255, _mm512_shuffle_epi8(s_hi, shuf_alpha));

        __m512i d_lo = _mm512_unpacklo_epi8(vd, vzero);
        __m512i d_hi = _mm512_unpackhi_epi8(vd, vzero);

        d_lo = _mm512_add_epi16(_mm512_mullo_epi16(d_lo, inv_lo), v128);
        d_lo = _mm512_srli_epi16(_mm512_add_epi16(d_lo, _mm512_srli_epi16(d_lo, 8)), 8);

        d_hi = _mm512_add_epi16(_mm512_mullo_epi16(d_hi, inv_hi), v128);
        d_hi = _mm512_srli_epi16(_mm512_add_epi16(d_hi, _mm512_srli_epi16(d_hi, 8)), 8);

        __m512i out = _mm512_adds_epu8(vs, _mm512_packus_epi16(d_lo, d_hi));
        _mm512_storeu_si512((void *)(dst + i), out);
    }
    if (i < count) {
        gpui_scalar_blend_span_rgba8(dst + i, src + i, count - i);
    }
}

static void avx512_hit_test_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    float px,
    float py,
    uint8_t *GPUI_RESTRICT out_mask) {
    const __m512 vpx = _mm512_set1_ps(px);
    const __m512 vpy = _mm512_set1_ps(py);
    const __m256i ones256 = _mm256_set1_epi8(1);
    const __m128i ones128 = _mm_set1_epi8(1);
    size_t i = 0U;
    for (; i + 32U <= count; i += 32U) {
        __m512 x0a = _mm512_loadu_ps(rx + i);
        __m512 y0a = _mm512_loadu_ps(ry + i);
        __m512 x1a = _mm512_add_ps(x0a, _mm512_loadu_ps(rw + i));
        __m512 y1a = _mm512_add_ps(y0a, _mm512_loadu_ps(rh + i));
        __mmask16 ma = _mm512_cmp_ps_mask(vpx, x0a, _CMP_GE_OQ);
        ma = _mm512_mask_cmp_ps_mask(ma, vpx, x1a, _CMP_LT_OQ);
        ma = _mm512_mask_cmp_ps_mask(ma, vpy, y0a, _CMP_GE_OQ);
        ma = _mm512_mask_cmp_ps_mask(ma, vpy, y1a, _CMP_LT_OQ);

        __m512 x0b = _mm512_loadu_ps(rx + i + 16U);
        __m512 y0b = _mm512_loadu_ps(ry + i + 16U);
        __m512 x1b = _mm512_add_ps(x0b, _mm512_loadu_ps(rw + i + 16U));
        __m512 y1b = _mm512_add_ps(y0b, _mm512_loadu_ps(rh + i + 16U));
        __mmask16 mb = _mm512_cmp_ps_mask(vpx, x0b, _CMP_GE_OQ);
        mb = _mm512_mask_cmp_ps_mask(mb, vpx, x1b, _CMP_LT_OQ);
        mb = _mm512_mask_cmp_ps_mask(mb, vpy, y0b, _CMP_GE_OQ);
        mb = _mm512_mask_cmp_ps_mask(mb, vpy, y1b, _CMP_LT_OQ);

        __mmask32 m32 = (__mmask32)ma | ((__mmask32)mb << 16U);
        __m256i res = _mm256_maskz_mov_epi8(m32, ones256);
        _mm256_storeu_si256((__m256i *)(void *)(out_mask + i), res);
    }
    for (; i + 16U <= count; i += 16U) {
        __m512 x0 = _mm512_loadu_ps(rx + i);
        __m512 y0 = _mm512_loadu_ps(ry + i);
        __m512 x1 = _mm512_add_ps(x0, _mm512_loadu_ps(rw + i));
        __m512 y1 = _mm512_add_ps(y0, _mm512_loadu_ps(rh + i));
        __mmask16 m = _mm512_cmp_ps_mask(vpx, x0, _CMP_GE_OQ);
        m = _mm512_mask_cmp_ps_mask(m, vpx, x1, _CMP_LT_OQ);
        m = _mm512_mask_cmp_ps_mask(m, vpy, y0, _CMP_GE_OQ);
        m = _mm512_mask_cmp_ps_mask(m, vpy, y1, _CMP_LT_OQ);
        _mm_storeu_si128((__m128i *)(void *)(out_mask + i), _mm_maskz_mov_epi8(m, ones128));
    }
    for (; i < count; ++i) {
        out_mask[i] = ((px >= rx[i]) & (px < rx[i] + rw[i]) & (py >= ry[i]) & (py < ry[i] + rh[i])) ? 1U : 0U;
    }
}

static void avx512_intersect_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    gpui_rect_f_t clip,
    uint8_t *GPUI_RESTRICT out_mask) {
    __m512 cx0 = _mm512_set1_ps(clip.x);
    __m512 cy0 = _mm512_set1_ps(clip.y);
    __m512 cx1 = _mm512_set1_ps(clip.x + clip.w);
    __m512 cy1 = _mm512_set1_ps(clip.y + clip.h);
    __m512 vzero = _mm512_setzero_ps();
    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m512 x0 = _mm512_loadu_ps(rx + i);
        __m512 y0 = _mm512_loadu_ps(ry + i);
        __m512 w = _mm512_loadu_ps(rw + i);
        __m512 h = _mm512_loadu_ps(rh + i);
        __m512 x1 = _mm512_add_ps(x0, w);
        __m512 y1 = _mm512_add_ps(y0, h);
        __mmask16 m = (__mmask16)(
            _mm512_cmp_ps_mask(x1, cx0, _CMP_GT_OQ) &
            _mm512_cmp_ps_mask(x0, cx1, _CMP_LT_OQ) &
            _mm512_cmp_ps_mask(y1, cy0, _CMP_GT_OQ) &
            _mm512_cmp_ps_mask(y0, cy1, _CMP_LT_OQ) &
            _mm512_cmp_ps_mask(w, vzero, _CMP_GT_OQ) &
            _mm512_cmp_ps_mask(h, vzero, _CMP_GT_OQ));
        __m128i res = _mm_maskz_mov_epi8(m, _mm_set1_epi8(1));
        _mm_storeu_si128((__m128i *)(void *)(out_mask + i), res);
    }
    float fx1 = clip.x + clip.w;
    float fy1 = clip.y + clip.h;
    for (; i < count; ++i) {
        out_mask[i] = ((rx[i] + rw[i] > clip.x) & (rx[i] < fx1) &
                       (ry[i] + rh[i] > clip.y) & (ry[i] < fy1) &
                       (rw[i] > 0.0f) & (rh[i] > 0.0f)) ? 1U : 0U;
    }
}

static void avx512_transform_points_2d(
    const gpui_mat4_t *mat,
    const float *GPUI_RESTRICT in_x,
    const float *GPUI_RESTRICT in_y,
    float *GPUI_RESTRICT out_x,
    float *GPUI_RESTRICT out_y,
    size_t count) {
    __m512 m00 = _mm512_set1_ps(mat->m[0]);
    __m512 m10 = _mm512_set1_ps(mat->m[1]);
    __m512 m01 = _mm512_set1_ps(mat->m[4]);
    __m512 m11 = _mm512_set1_ps(mat->m[5]);
    __m512 m03 = _mm512_set1_ps(mat->m[12]);
    __m512 m13 = _mm512_set1_ps(mat->m[13]);
    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m512 x = _mm512_loadu_ps(in_x + i);
        __m512 y = _mm512_loadu_ps(in_y + i);
        __m512 ox = _mm512_fmadd_ps(m00, x, _mm512_fmadd_ps(m01, y, m03));
        __m512 oy = _mm512_fmadd_ps(m10, x, _mm512_fmadd_ps(m11, y, m13));
        _mm512_storeu_ps(out_x + i, ox);
        _mm512_storeu_ps(out_y + i, oy);
    }
    for (; i < count; ++i) {
        out_x[i] = mat->m[0] * in_x[i] + mat->m[4] * in_y[i] + mat->m[12];
        out_y[i] = mat->m[1] * in_x[i] + mat->m[5] * in_y[i] + mat->m[13];
    }
}

static bool avx512_validate_utf8(const uint8_t *data, size_t len) {
    if (data == nullptr && len > 0U) {
        return false;
    }
    size_t i = 0U;
    __m512i vzero = _mm512_setzero_si512();
    while (i + 64U <= len) {
        __m512i chunk = _mm512_loadu_si512((const void *)(data + i));
        __mmask64 non_ascii = _mm512_cmpgt_epi8_mask(vzero, chunk);
        if (non_ascii == 0ULL) {
            i += 64U;
        } else {
            i += (size_t)__builtin_ctzll((unsigned long long)non_ascii);
            if (!gpui_scalar_validate_utf8_non_ascii_run(data, len, &i)) {
                return false;
            }
        }
    }
    return gpui_scalar_validate_utf8_from(data, len, i);
}

const gpui_simd_ops_t gpui_simd_ops_avx512 = {
    .level = GPUI_SIMD_LEVEL_AVX512,
    .name = "x86_64 AVX-512F/BW/VL (512-bit)",
    .blend_solid_rgba8 = avx512_blend_solid_rgba8,
    .blend_span_rgba8 = avx512_blend_span_rgba8,
    .hit_test_rects_soa = avx512_hit_test_rects_soa,
    .intersect_rects_soa = avx512_intersect_rects_soa,
    .transform_points_2d = avx512_transform_points_2d,
    .validate_utf8 = avx512_validate_utf8,
};
