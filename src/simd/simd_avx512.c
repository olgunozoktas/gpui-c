#include "simd/simd_internal.h"

#include <immintrin.h>

/* OPT-17: Exact 256-entry signed 16-bit PMULHRSW scale table.
 * For every inv in [0..255] and every channel x in [0..255] (all 65,536 pairs):
 *   ((x * AVX512_PMULHRSW_SCALE[inv]) + 16384) >> 15 == div255_exact(x * inv)
 * Reduces 5-instruction (mullo + add128 + srli8 + add + srli8) to 1 vpmulhrsw. */
const int16_t gpui_pmulhrsw_scale[256] = {
        0,   129,   257,   386,   514,   643,   771,   900,  1028,  1157,  1285,  1413,  1542,  1671,  1799,  1928,
     2056,  2185,  2313,  2441,  2570,  2699,  2827,  2955,  3084,  3213,  3341,  3470,  3598,  3726,  3855,  3984,
     4112,  4241,  4369,  4498,  4626,  4755,  4883,  5012,  5140,  5268,  5397,  5525,  5654,  5783,  5911,  6039,
     6168,  6297,  6425,  6554,  6682,  6811,  6939,  7068,  7196,  7325,  7453,  7581,  7710,  7838,  7967,  8096,
     8224,  8353,  8481,  8609,  8738,  8867,  8995,  9124,  9252,  9381,  9509,  9638,  9766,  9895, 10023, 10152,
    10280, 10409, 10537, 10666, 10794, 10923, 11051, 11180, 11308, 11437, 11565, 11694, 11822, 11951, 12079, 12208,
    12336, 12465, 12593, 12722, 12850, 12979, 13107, 13235, 13364, 13493, 13621, 13750, 13878, 14007, 14135, 14264,
    14392, 14521, 14649, 14778, 14906, 15035, 15163, 15292, 15420, 15549, 15677, 15806, 15934, 16063, 16191, 16320,
    16448, 16577, 16705, 16834, 16962, 17091, 17219, 17348, 17476, 17605, 17733, 17862, 17990, 18119, 18247, 18376,
    18504, 18633, 18761, 18890, 19018, 19147, 19275, 19404, 19533, 19661, 19789, 19918, 20046, 20175, 20303, 20432,
    20560, 20689, 20817, 20946, 21074, 21203, 21331, 21460, 21588, 21717, 21845, 21974, 22102, 22231, 22359, 22488,
    22616, 22745, 22873, 23002, 23130, 23259, 23387, 23516, 23644, 23773, 23901, 24030, 24159, 24287, 24415, 24544,
    24672, 24801, 24930, 25058, 25187, 25315, 25443, 25572, 25700, 25829, 25957, 26086, 26214, 26343, 26471, 26600,
    26729, 26857, 26985, 27114, 27243, 27371, 27500, 27628, 27756, 27885, 28013, 28142, 28270, 28399, 28527, 28656,
    28784, 28913, 29042, 29170, 29298, 29427, 29555, 29684, 29813, 29941, 30069, 30198, 30327, 30455, 30583, 30712,
    30840, 30969, 31097, 31226, 31355, 31483, 31611, 31740, 31868, 31997, 32125, 32254, 32382, 32511, 32639, 32767,
};
#define AVX512_PMULHRSW_SCALE gpui_pmulhrsw_scale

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
    __m512i vscale = _mm512_set1_epi16(AVX512_PMULHRSW_SCALE[255U - sa]);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        __m512i vd = _mm512_loadu_si512((const void *)(dst + i));
        __m512i lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale);
        __m512i hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale);
        __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi));
        _mm512_storeu_si512((void *)(dst + i), out);
    }
    size_t rem = count - i;
    if (rem > 0U) {
        __mmask16 k = (__mmask16)((1U << rem) - 1U);
        __m512i vd = _mm512_maskz_loadu_epi32(k, (const void *)(dst + i));
        __m512i lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale);
        __m512i hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale);
        __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi));
        _mm512_mask_storeu_epi32((void *)(dst + i), k, out);
    }
}

static void avx512_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    if (count == 0U) {
        return;
    }
    __m512i vzero = _mm512_setzero_si512();
    __m512i v255 = _mm512_set1_epi16(255);
    __m512i v128 = _mm512_set1_epi16(128);
    __m512i v257 = _mm512_set1_epi16(257);
    __m512i shuf_alpha = _mm512_set_epi8(
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6);

    for (size_t i = 0U; i < count; i += 16U) {
        size_t rem = count - i;
        __mmask16 k = (__mmask16)(rem >= 16U ? 0xFFFFU : ((1U << rem) - 1U));
        __m512i vs = (rem >= 16U)
            ? _mm512_loadu_si512((const void *)(src + i))
            : _mm512_maskz_loadu_epi32(k, (const void *)(src + i));
        __mmask16 k_nz = _mm512_mask_cmpneq_epi32_mask(k, _mm512_srli_epi32(vs, 24), vzero);
        if (k_nz == 0U) {
            continue;
        }
        __m512i vd = (k_nz == 0xFFFFU)
            ? _mm512_loadu_si512((const void *)(dst + i))
            : _mm512_maskz_loadu_epi32(k_nz, (const void *)(dst + i));
        __m512i s_lo = _mm512_unpacklo_epi8(vs, vzero);
        __m512i s_hi = _mm512_unpackhi_epi8(vs, vzero);
        __m512i inv_lo = _mm512_sub_epi16(v255, _mm512_shuffle_epi8(s_lo, shuf_alpha));
        __m512i inv_hi = _mm512_sub_epi16(v255, _mm512_shuffle_epi8(s_hi, shuf_alpha));
        __m512i d_lo = _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpacklo_epi8(vd, vzero), inv_lo), v128);
        __m512i d_hi = _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpackhi_epi8(vd, vzero), inv_hi), v128);
        d_lo = _mm512_mulhi_epu16(d_lo, v257);
        d_hi = _mm512_mulhi_epu16(d_hi, v257);
        __m512i out = _mm512_adds_epu8(vs, _mm512_packus_epi16(d_lo, d_hi));
        if (k_nz == 0xFFFFU) {
            _mm512_storeu_si512((void *)(dst + i), out);
        } else {
            _mm512_mask_storeu_epi32((void *)(dst + i), k_nz, out);
        }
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

static inline __m512i avx512_div255_epu32(__m512i prod) {
    __m512i v128 = _mm512_set1_epi32(128);
    __m512i t = _mm512_add_epi32(prod, v128);
    return _mm512_srli_epi32(_mm512_add_epi32(t, _mm512_srli_epi32(t, 8)), 8);
}

static inline void avx512_blend_over_masked(uint32_t *GPUI_RESTRICT dst, __mmask16 mask, __m512i vsrc) {
    __m512i vzero = _mm512_setzero_si512();
    __m512i v255 = _mm512_set1_epi16(255);
    __m512i v128 = _mm512_set1_epi16(128);
    __m512i shuf_alpha = _mm512_set_epi8(
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6);

    __m512i vd = _mm512_maskz_loadu_epi32(mask, (const void *)dst);
    __m512i s_lo = _mm512_unpacklo_epi8(vsrc, vzero);
    __m512i s_hi = _mm512_unpackhi_epi8(vsrc, vzero);
    __m512i inv_lo = _mm512_sub_epi16(v255, _mm512_shuffle_epi8(s_lo, shuf_alpha));
    __m512i inv_hi = _mm512_sub_epi16(v255, _mm512_shuffle_epi8(s_hi, shuf_alpha));

    __m512i d_lo = _mm512_unpacklo_epi8(vd, vzero);
    __m512i d_hi = _mm512_unpackhi_epi8(vd, vzero);

    d_lo = _mm512_add_epi16(_mm512_mullo_epi16(d_lo, inv_lo), v128);
    d_lo = _mm512_srli_epi16(_mm512_add_epi16(d_lo, _mm512_srli_epi16(d_lo, 8)), 8);

    d_hi = _mm512_add_epi16(_mm512_mullo_epi16(d_hi, inv_hi), v128);
    d_hi = _mm512_srli_epi16(_mm512_add_epi16(d_hi, _mm512_srli_epi16(d_hi, 8)), 8);

    __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(d_lo, d_hi));
    _mm512_mask_storeu_epi32((void *)dst, mask, out);
}

/* Compiled with -ffp-contract=off so mul+add/sub match non-FMA scalar sw_renderer bit-for-bit */
void gpui_avx512_shadow_span_rgba8(
    uint32_t *GPUI_RESTRICT row,
    int32_t x0,
    int32_t x1,
    uint32_t color_rgba,
    float cx,
    float hx_r,
    float qy,
    float my,
    float my2,
    float rad,
    float blur,
    float inv_blur) {
    if (x1 <= x0) {
        return;
    }
    const uint32_t base_a = color_rgba >> 24U;
    if (base_a == 0U) {
        return;
    }
    const bool is_black = ((color_rgba & 0x00FFFFFFU) == 0U);
    const __m512 voffs = _mm512_set_ps(
        15.5f, 14.5f, 13.5f, 12.5f, 11.5f, 10.5f, 9.5f, 8.5f,
        7.5f, 6.5f, 5.5f, 4.5f, 3.5f, 2.5f, 1.5f, 0.5f);
    const __m512 vcx = _mm512_set1_ps(cx);
    const __m512 vhx_r = _mm512_set1_ps(hx_r);
    const __m512 vmy2 = _mm512_set1_ps(my2);
    const __m512 vrad = _mm512_set1_ps(rad);
    const __m512 vmy_minus_rad = _mm512_set1_ps(my - rad);
    const __m512 vblur = _mm512_set1_ps(blur);
    const __m512 vinv_blur = _mm512_set1_ps(inv_blur);
    const __m512 vzero = _mm512_setzero_ps();
    const __m512 vone = _mm512_set1_ps(1.0f);
    const __m512 v255f = _mm512_set1_ps(255.0f);
    const __m512i vabs_mask = _mm512_set1_epi32(0x7FFFFFFF);
    const __m512i vbase_a = _mm512_set1_epi32((int)base_a);
    const __m512i vzero_i = _mm512_setzero_si512();
    const __m512i vr_c = _mm512_set1_epi32((int)(color_rgba & 0xFFU));
    const __m512i vg_c = _mm512_set1_epi32((int)((color_rgba >> 8U) & 0xFFU));
    const __m512i vb_c = _mm512_set1_epi32((int)((color_rgba >> 16U) & 0xFFU));

    for (int32_t x = x0; x < x1; x += 16) {
        int32_t rem = x1 - x;
        __mmask16 lane_k = (__mmask16)((rem >= 16) ? 0xFFFFU : ((1U << (unsigned)rem) - 1U));
        __m512 vpx = _mm512_add_ps(_mm512_set1_ps((float)x), voffs);
        __m512 vdiff = _mm512_sub_ps(vpx, vcx);
        __m512 vabs = _mm512_castsi512_ps(_mm512_and_si512(_mm512_castps_si512(vdiff), vabs_mask));
        __m512 vqx = _mm512_sub_ps(vabs, vhx_r);

        __m512 vd;
        if (qy <= 0.0f) {
            vd = _mm512_sub_ps(vqx, vrad);
        } else {
            __mmask16 pos_qx = _mm512_mask_cmp_ps_mask(lane_k, vqx, vzero, _CMP_GT_OQ);
            if (pos_qx == 0U) {
                vd = vmy_minus_rad;
            } else {
                __m512 vd2 = _mm512_add_ps(_mm512_mul_ps(vqx, vqx), vmy2);
                __m512 vd_pos = _mm512_sub_ps(_mm512_sqrt_ps(vd2), vrad);
                vd = _mm512_mask_blend_ps(pos_qx, vmy_minus_rad, vd_pos);
            }
        }

        __mmask16 active = _mm512_mask_cmp_ps_mask(lane_k, vd, vblur, _CMP_LT_OQ);
        if (active == 0U) {
            continue;
        }
        __m512 vdp = _mm512_max_ps(vd, vzero);
        __m512 vt = _mm512_sub_ps(vone, _mm512_mul_ps(vdp, vinv_blur));
        __m512 vtt = _mm512_mul_ps(_mm512_mul_ps(vt, vt), v255f);
        __m512i vcov = _mm512_maskz_cvttps_epi32(active, vtt);
        __m512i vsa = avx512_div255_epu32(_mm512_mullo_epi32(vbase_a, vcov));

        __mmask16 nz = _mm512_mask_cmpneq_epi32_mask(active, vsa, vzero_i);
        if (nz == 0U) {
            continue;
        }
        __m512i vsrc;
        if (is_black) {
            vsrc = _mm512_slli_epi32(vsa, 24);
        } else {
            __m512i vr = avx512_div255_epu32(_mm512_mullo_epi32(vr_c, vsa));
            __m512i vg = avx512_div255_epu32(_mm512_mullo_epi32(vg_c, vsa));
            __m512i vb = avx512_div255_epu32(_mm512_mullo_epi32(vb_c, vsa));
            vsrc = _mm512_or_si512(
                _mm512_or_si512(vr, _mm512_slli_epi32(vg, 8)),
                _mm512_or_si512(_mm512_slli_epi32(vb, 16), _mm512_slli_epi32(vsa, 24)));
        }
        avx512_blend_over_masked(row + (x - x0), nz, vsrc);
    }
}

void gpui_avx512_quad_span_rgba8(
    uint32_t *GPUI_RESTRICT row,
    int32_t x0,
    int32_t x1,
    uint32_t bg_rgba,
    uint32_t border_rgba,
    uint32_t bg_premul,
    uint32_t border_premul,
    float cx,
    float hx_r,
    float qy,
    float my,
    float my2,
    float rad,
    float bw) {
    if (x1 <= x0) {
        return;
    }
    const __m512 voffs = _mm512_set_ps(
        15.5f, 14.5f, 13.5f, 12.5f, 11.5f, 10.5f, 9.5f, 8.5f,
        7.5f, 6.5f, 5.5f, 4.5f, 3.5f, 2.5f, 1.5f, 0.5f);
    const __m512 vcx = _mm512_set1_ps(cx);
    const __m512 vhx_r = _mm512_set1_ps(hx_r);
    const __m512 vqy = _mm512_set1_ps(qy);
    const __m512 vmy2 = _mm512_set1_ps(my2);
    const __m512 vrad = _mm512_set1_ps(rad);
    const __m512 vmy_minus_rad = _mm512_set1_ps(my - rad);
    const __m512 vzero = _mm512_setzero_ps();
    const __m512 vhalf = _mm512_set1_ps(0.5f);
    const __m512 vneg_half = _mm512_set1_ps(-0.5f);
    const __m512 vneg_bw = _mm512_set1_ps(-bw);
    const __m512 v255f = _mm512_set1_ps(255.0f);
    const __m512i vabs_mask = _mm512_set1_epi32(0x7FFFFFFF);
    const __m512i vff = _mm512_set1_epi32(0xFF);
    const __m512i vzero_i = _mm512_setzero_si512();
    const __m512i vbg_p = _mm512_set1_epi32((int)bg_premul);
    const __m512i vbdr_p = _mm512_set1_epi32((int)border_premul);
    const __m512i vbg_s = _mm512_set1_epi32((int)bg_rgba);
    const __m512i vbdr_s = _mm512_set1_epi32((int)border_rgba);

    for (int32_t x = x0; x < x1; x += 16) {
        int32_t rem = x1 - x;
        __mmask16 lane_k = (__mmask16)((rem >= 16) ? 0xFFFFU : ((1U << (unsigned)rem) - 1U));
        __m512 vpx = _mm512_add_ps(_mm512_set1_ps((float)x), voffs);
        __m512 vdiff = _mm512_sub_ps(vpx, vcx);
        __m512 vabs = _mm512_castsi512_ps(_mm512_and_si512(_mm512_castps_si512(vdiff), vabs_mask));
        __m512 vqx = _mm512_sub_ps(vabs, vhx_r);

        __m512 vd;
        if (qy > 0.0f) {
            __mmask16 pos_qx = _mm512_mask_cmp_ps_mask(lane_k, vqx, vzero, _CMP_GT_OQ);
            if (pos_qx == 0U) {
                vd = vmy_minus_rad;
            } else {
                __m512 vd2 = _mm512_add_ps(_mm512_mul_ps(vqx, vqx), vmy2);
                __m512 vd_pos = _mm512_sub_ps(_mm512_sqrt_ps(vd2), vrad);
                vd = _mm512_mask_blend_ps(pos_qx, vmy_minus_rad, vd_pos);
            }
        } else {
            vd = _mm512_sub_ps(_mm512_max_ps(vqx, vqy), vrad);
        }

        __mmask16 active = _mm512_mask_cmp_ps_mask(lane_k, vd, vhalf, _CMP_LT_OQ);
        if (active == 0U) {
            continue;
        }
        __mmask16 is_bdr = (bw > 0.0f) ? _mm512_mask_cmp_ps_mask(active, vd, vneg_bw, _CMP_GT_OQ) : 0U;
        __mmask16 is_solid = _mm512_mask_cmp_ps_mask(active, vd, vneg_half, _CMP_LE_OQ);
        __mmask16 is_aa = (__mmask16)(active & ~is_solid);

        __m512i vsrc = _mm512_mask_blend_epi32(is_bdr, vbg_p, vbdr_p);
        if (is_aa != 0U) {
            __m512 vcov_f = _mm512_mul_ps(_mm512_sub_ps(vhalf, vd), v255f);
            __m512i vcov = _mm512_maskz_cvttps_epi32(is_aa, vcov_f);
            __m512i vcol = _mm512_mask_blend_epi32(is_bdr, vbg_s, vbdr_s);
            __m512i va = avx512_div255_epu32(_mm512_mullo_epi32(_mm512_srli_epi32(vcol, 24), vcov));
            __m512i vr = avx512_div255_epu32(_mm512_mullo_epi32(_mm512_and_si512(vcol, vff), va));
            __m512i vg = avx512_div255_epu32(_mm512_mullo_epi32(_mm512_and_si512(_mm512_srli_epi32(vcol, 8), vff), va));
            __m512i vb = avx512_div255_epu32(_mm512_mullo_epi32(_mm512_and_si512(_mm512_srli_epi32(vcol, 16), vff), va));
            __m512i vaa = _mm512_or_si512(
                _mm512_or_si512(vr, _mm512_slli_epi32(vg, 8)),
                _mm512_or_si512(_mm512_slli_epi32(vb, 16), _mm512_slli_epi32(va, 24)));
            vsrc = _mm512_mask_blend_epi32(is_aa, vsrc, vaa);
        }

        __mmask16 nz = _mm512_mask_cmpneq_epi32_mask(active, _mm512_srli_epi32(vsrc, 24), vzero_i);
        if (nz == 0U) {
            continue;
        }
        avx512_blend_over_masked(row + (x - x0), nz, vsrc);
    }
}

/* OPT-19: 16-wide predicated AVX-512BW monochrome glyph blitter (zero vpermw/vpmovuswb, bit-exact div255) */
void gpui_avx512_blit_mono_sprite_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT src_row,
    size_t atlas_stride,
    size_t span_len,
    size_t rows,
    uint32_t color) {
    const uint32_t sa = (color >> 24U) & 0xFFU;
    if (sa == 0U || span_len == 0U || rows == 0U) {
        return;
    }
    const int16_t sr_s = AVX512_PMULHRSW_SCALE[color & 0xFFU];
    const int16_t sg_s = AVX512_PMULHRSW_SCALE[(color >> 8U) & 0xFFU];
    const int16_t sb_s = AVX512_PMULHRSW_SCALE[(color >> 16U) & 0xFFU];
    const int16_t sa_s = AVX512_PMULHRSW_SCALE[255U];
    const __m128i vcol_px = _mm_set_epi16(sa_s, sb_s, sg_s, sr_s, sa_s, sb_s, sg_s, sr_s);
    const __m512i vcol_scale = _mm512_broadcast_i32x4(vcol_px);
    const __m512i vzero = _mm512_setzero_si512();
    const __m512i v128 = _mm512_set1_epi16(128);
    const __m512i v255 = _mm512_set1_epi16(255);
    const __m512i v257 = _mm512_set1_epi16(257);
    const __m512i shuf_lo = _mm512_set_epi8(
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0);
    const __m512i shuf_hi = _mm512_set_epi8(
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8);
    const __m128i zero128 = _mm_setzero_si128();

    if (span_len <= 16U) {
        const __mmask16 k_row16 = (__mmask16)((span_len == 16U) ? 0xFFFFU : ((1U << span_len) - 1U));
        if (sa == 255U) {
            const __m128i full128 = _mm_set1_epi8((char)-1);
            const __m512i vcolor = _mm512_set1_epi32((int)color);
            for (size_t y = 0U; y < rows; ++y) {
                __m128i cov8 = _mm_maskz_loadu_epi8(k_row16, (const void *)src_row);
                __mmask16 k_nz16 = (__mmask16)(_mm_cmpneq_epu8_mask(cov8, zero128) & k_row16);
                if (k_nz16 != 0U) {
                    __mmask16 k_full16 = (__mmask16)(_mm_cmpeq_epu8_mask(cov8, full128) & k_row16);
                    if (k_nz16 == k_full16) {
                        _mm512_mask_storeu_epi32((void *)dst_row, k_nz16, vcolor);
                    } else {
                        __m512i va32 = _mm512_cvtepu8_epi32(cov8);
                        __m512i va_lo = _mm512_shuffle_epi8(va32, shuf_lo);
                        __m512i va_hi = _mm512_shuffle_epi8(va32, shuf_hi);
                        __m512i vd = (k_nz16 == 0xFFFFU)
                            ? _mm512_loadu_si512((const void *)dst_row)
                            : _mm512_maskz_loadu_epi32(k_nz16, (const void *)dst_row);
                        __m512i spm_lo = _mm512_mulhrs_epi16(va_lo, vcol_scale);
                        __m512i spm_hi = _mm512_mulhrs_epi16(va_hi, vcol_scale);
                        __m512i dsc_lo = _mm512_mulhi_epu16(
                            _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpacklo_epi8(vd, vzero), _mm512_sub_epi16(v255, va_lo)), v128), v257);
                        __m512i dsc_hi = _mm512_mulhi_epu16(
                            _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpackhi_epi8(vd, vzero), _mm512_sub_epi16(v255, va_hi)), v128), v257);
                        __m512i out = _mm512_packus_epi16(_mm512_add_epi16(spm_lo, dsc_lo), _mm512_add_epi16(spm_hi, dsc_hi));
                        if (k_nz16 == 0xFFFFU) {
                            _mm512_storeu_si512((void *)dst_row, out);
                        } else {
                            _mm512_mask_storeu_epi32((void *)dst_row, k_nz16, out);
                        }
                    }
                }
                if (y + 1U < rows) {
                    dst_row += fb_stride;
                    src_row += atlas_stride;
                }
            }
        } else {
            const __m256i vsa_scale256 = _mm256_set1_epi16(AVX512_PMULHRSW_SCALE[sa]);
            const __m256i zero256 = _mm256_setzero_si256();
            for (size_t y = 0U; y < rows; ++y) {
                __m128i cov8 = _mm_maskz_loadu_epi8(k_row16, (const void *)src_row);
                __mmask16 k_nz16 = (__mmask16)(_mm_cmpneq_epu8_mask(cov8, zero128) & k_row16);
                if (k_nz16 != 0U) {
                    __m256i veff16 = _mm256_mulhrs_epi16(_mm256_cvtepu8_epi16(cov8), vsa_scale256);
                    k_nz16 = (__mmask16)(_mm256_cmpneq_epi16_mask(veff16, zero256) & k_row16);
                    if (k_nz16 != 0U) {
                        __m512i va32 = _mm512_cvtepu16_epi32(veff16);
                        __m512i va_lo = _mm512_shuffle_epi8(va32, shuf_lo);
                        __m512i va_hi = _mm512_shuffle_epi8(va32, shuf_hi);
                        __m512i vd = (k_nz16 == 0xFFFFU)
                            ? _mm512_loadu_si512((const void *)dst_row)
                            : _mm512_maskz_loadu_epi32(k_nz16, (const void *)dst_row);
                        __m512i spm_lo = _mm512_mulhrs_epi16(va_lo, vcol_scale);
                        __m512i spm_hi = _mm512_mulhrs_epi16(va_hi, vcol_scale);
                        __m512i dsc_lo = _mm512_mulhi_epu16(
                            _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpacklo_epi8(vd, vzero), _mm512_sub_epi16(v255, va_lo)), v128), v257);
                        __m512i dsc_hi = _mm512_mulhi_epu16(
                            _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpackhi_epi8(vd, vzero), _mm512_sub_epi16(v255, va_hi)), v128), v257);
                        __m512i out = _mm512_packus_epi16(_mm512_add_epi16(spm_lo, dsc_lo), _mm512_add_epi16(spm_hi, dsc_hi));
                        if (k_nz16 == 0xFFFFU) {
                            _mm512_storeu_si512((void *)dst_row, out);
                        } else {
                            _mm512_mask_storeu_epi32((void *)dst_row, k_nz16, out);
                        }
                    }
                }
                if (y + 1U < rows) {
                    dst_row += fb_stride;
                    src_row += atlas_stride;
                }
            }
        }
        return;
    }

    if (sa == 255U) {
        const __m128i full128 = _mm_set1_epi8((char)-1);
        const __m512i vcolor = _mm512_set1_epi32((int)color);
        for (size_t y = 0U; y < rows; ++y) {
            for (size_t x = 0U; x < span_len; x += 16U) {
                size_t rem = span_len - x;
                const __mmask16 k_chunk = (__mmask16)((rem >= 16U) ? 0xFFFFU : ((1U << rem) - 1U));
                __m128i cov8 = (rem >= 16U)
                    ? _mm_loadu_si128((const __m128i *)(const void *)(src_row + x))
                    : _mm_maskz_loadu_epi8(k_chunk, (const void *)(src_row + x));
                __mmask16 k_nz16 = (__mmask16)(_mm_cmpneq_epu8_mask(cov8, zero128) & k_chunk);
                if (k_nz16 == 0U) {
                    continue;
                }
                __mmask16 k_full16 = (__mmask16)(_mm_cmpeq_epu8_mask(cov8, full128) & k_chunk);
                if (k_nz16 == k_full16) {
                    if (k_nz16 == 0xFFFFU) {
                        _mm512_storeu_si512((void *)(dst_row + x), vcolor);
                    } else {
                        _mm512_mask_storeu_epi32((void *)(dst_row + x), k_nz16, vcolor);
                    }
                    continue;
                }
                __m512i va32 = _mm512_cvtepu8_epi32(cov8);
                __m512i va_lo = _mm512_shuffle_epi8(va32, shuf_lo);
                __m512i va_hi = _mm512_shuffle_epi8(va32, shuf_hi);
                __m512i vd = (k_nz16 == 0xFFFFU)
                    ? _mm512_loadu_si512((const void *)(dst_row + x))
                    : _mm512_maskz_loadu_epi32(k_nz16, (const void *)(dst_row + x));
                __m512i spm_lo = _mm512_mulhrs_epi16(va_lo, vcol_scale);
                __m512i spm_hi = _mm512_mulhrs_epi16(va_hi, vcol_scale);
                __m512i dsc_lo = _mm512_mulhi_epu16(
                    _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpacklo_epi8(vd, vzero), _mm512_sub_epi16(v255, va_lo)), v128), v257);
                __m512i dsc_hi = _mm512_mulhi_epu16(
                    _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpackhi_epi8(vd, vzero), _mm512_sub_epi16(v255, va_hi)), v128), v257);
                __m512i out = _mm512_packus_epi16(_mm512_add_epi16(spm_lo, dsc_lo), _mm512_add_epi16(spm_hi, dsc_hi));
                if (k_nz16 == 0xFFFFU) {
                    _mm512_storeu_si512((void *)(dst_row + x), out);
                } else {
                    _mm512_mask_storeu_epi32((void *)(dst_row + x), k_nz16, out);
                }
            }
            if (y + 1U < rows) {
                dst_row += fb_stride;
                src_row += atlas_stride;
            }
        }
    } else {
        const __m256i vsa_scale256 = _mm256_set1_epi16(AVX512_PMULHRSW_SCALE[sa]);
        const __m256i zero256 = _mm256_setzero_si256();
        for (size_t y = 0U; y < rows; ++y) {
            for (size_t x = 0U; x < span_len; x += 16U) {
                size_t rem = span_len - x;
                const __mmask16 k_chunk = (__mmask16)((rem >= 16U) ? 0xFFFFU : ((1U << rem) - 1U));
                __m128i cov8 = (rem >= 16U)
                    ? _mm_loadu_si128((const __m128i *)(const void *)(src_row + x))
                    : _mm_maskz_loadu_epi8(k_chunk, (const void *)(src_row + x));
                __mmask16 k_nz16 = (__mmask16)(_mm_cmpneq_epu8_mask(cov8, zero128) & k_chunk);
                if (k_nz16 == 0U) {
                    continue;
                }
                __m256i veff16 = _mm256_mulhrs_epi16(_mm256_cvtepu8_epi16(cov8), vsa_scale256);
                k_nz16 = (__mmask16)(_mm256_cmpneq_epi16_mask(veff16, zero256) & k_chunk);
                if (k_nz16 == 0U) {
                    continue;
                }
                __m512i va32 = _mm512_cvtepu16_epi32(veff16);
                __m512i va_lo = _mm512_shuffle_epi8(va32, shuf_lo);
                __m512i va_hi = _mm512_shuffle_epi8(va32, shuf_hi);
                __m512i vd = (k_nz16 == 0xFFFFU)
                    ? _mm512_loadu_si512((const void *)(dst_row + x))
                    : _mm512_maskz_loadu_epi32(k_nz16, (const void *)(dst_row + x));
                __m512i spm_lo = _mm512_mulhrs_epi16(va_lo, vcol_scale);
                __m512i spm_hi = _mm512_mulhrs_epi16(va_hi, vcol_scale);
                __m512i dsc_lo = _mm512_mulhi_epu16(
                    _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpacklo_epi8(vd, vzero), _mm512_sub_epi16(v255, va_lo)), v128), v257);
                __m512i dsc_hi = _mm512_mulhi_epu16(
                    _mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpackhi_epi8(vd, vzero), _mm512_sub_epi16(v255, va_hi)), v128), v257);
                __m512i out = _mm512_packus_epi16(_mm512_add_epi16(spm_lo, dsc_lo), _mm512_add_epi16(spm_hi, dsc_hi));
                if (k_nz16 == 0xFFFFU) {
                    _mm512_storeu_si512((void *)(dst_row + x), out);
                } else {
                    _mm512_mask_storeu_epi32((void *)(dst_row + x), k_nz16, out);
                }
            }
            if (y + 1U < rows) {
                dst_row += fb_stride;
                src_row += atlas_stride;
            }
        }
    }
}

/* OPT-14 / OPT-17: 2D AVX-512 solid-rect overwrite & PMULHRSW premultiplied OVER blitter */
void gpui_avx512_fill_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const __m512i vsrc = _mm512_set1_epi32((int)color);
    const size_t full_end = width & ~(size_t)15U;
    const size_t rem = width - full_end;
    const __mmask16 k_rem = (__mmask16)(rem > 0U ? ((1U << rem) - 1U) : 0U);

    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < full_end; x += 16U) {
            _mm512_storeu_si512((void *)(dst_row + x), vsrc);
        }
        if (rem > 0U) {
            _mm512_mask_storeu_epi32((void *)(dst_row + full_end), k_rem, vsrc);
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

void gpui_avx512_blend_solid_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t src_premul_rgba) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const uint32_t sa = (src_premul_rgba >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        gpui_avx512_fill_rect_rgba8(dst_row, fb_stride, width, rows, src_premul_rgba);
        return;
    }

    const __m512i vsrc = _mm512_set1_epi32((int)src_premul_rgba);
    const __m512i vzero = _mm512_setzero_si512();
    const __m512i vscale = _mm512_set1_epi16(AVX512_PMULHRSW_SCALE[255U - sa]);
    const size_t full_end = width & ~(size_t)15U;
    const size_t rem = width - full_end;
    const __mmask16 k_rem = (__mmask16)(rem > 0U ? ((1U << rem) - 1U) : 0U);

    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < full_end; x += 16U) {
            __m512i vd = _mm512_loadu_si512((const void *)(dst_row + x));
            __m512i lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale);
            __m512i hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale);
            __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi));
            _mm512_storeu_si512((void *)(dst_row + x), out);
        }
        if (rem > 0U) {
            __m512i vd = _mm512_maskz_loadu_epi32(k_rem, (const void *)(dst_row + full_end));
            __m512i lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale);
            __m512i hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale);
            __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi));
            _mm512_mask_storeu_epi32((void *)(dst_row + full_end), k_rem, out);
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

void gpui_avx512_blend_row_repeat_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint32_t *GPUI_RESTRICT src_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const __m512i vzero = _mm512_setzero_si512();

    /* OPT-17: Process 16-pixel vertical strips with hoisted PMULHRSW scale vectors:
     * inner row loop is just 6 vector ops per 16 pixels! */
    static const uint8_t LO_IDX[8] = { 0U, 1U, 4U, 5U, 8U, 9U, 12U, 13U };
    static const uint8_t HI_IDX[8] = { 2U, 3U, 6U, 7U, 10U, 11U, 14U, 15U };
    for (size_t x = 0U; x < width; x += 16U) {
        const size_t rem = width - x;
        const size_t n = rem >= 16U ? 16U : rem;
        const __mmask16 k_lane = (__mmask16)(rem >= 16U ? 0xFFFFU : ((1U << rem) - 1U));
        const __m512i vsrc = (rem >= 16U)
            ? _mm512_loadu_si512((const void *)(src_row + x))
            : _mm512_maskz_loadu_epi32(k_lane, (const void *)(src_row + x));
        const __mmask16 k_nz = _mm512_mask_cmpneq_epi32_mask(k_lane, _mm512_srli_epi32(vsrc, 24), vzero);
        if (k_nz == 0U) {
            continue;
        }
        alignas(64) uint64_t lo_s[8];
        alignas(64) uint64_t hi_s[8];
        for (size_t p = 0U; p < 8U; ++p) {
            uint32_t idx_l = LO_IDX[p];
            uint32_t sa_l = (idx_l < n) ? ((src_row[x + idx_l] >> 24U) & 0xFFU) : 0U;
            lo_s[p] = (uint64_t)(uint16_t)AVX512_PMULHRSW_SCALE[255U - sa_l] * 0x0001000100010001ULL;
            uint32_t idx_h = HI_IDX[p];
            uint32_t sa_h = (idx_h < n) ? ((src_row[x + idx_h] >> 24U) & 0xFFU) : 0U;
            hi_s[p] = (uint64_t)(uint16_t)AVX512_PMULHRSW_SCALE[255U - sa_h] * 0x0001000100010001ULL;
        }
        const __m512i vscale_lo = _mm512_loadu_si512((const void *)lo_s);
        const __m512i vscale_hi = _mm512_loadu_si512((const void *)hi_s);
        uint32_t *col_dst = dst_row + x;
        if (k_nz == 0xFFFFU) {
            for (size_t y = 0U; y < rows; ++y) {
                __m512i vd = _mm512_loadu_si512((const void *)col_dst);
                __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale_lo);
                __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale_hi);
                __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(d_lo, d_hi));
                _mm512_storeu_si512((void *)col_dst, out);
                if (y + 1U < rows) {
                    col_dst += fb_stride;
                }
            }
        } else {
            for (size_t y = 0U; y < rows; ++y) {
                __m512i vd = _mm512_maskz_loadu_epi32(k_nz, (const void *)col_dst);
                __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale_lo);
                __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale_hi);
                __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(d_lo, d_hi));
                _mm512_mask_storeu_epi32((void *)col_dst, k_nz, out);
                if (y + 1U < rows) {
                    col_dst += fb_stride;
                }
            }
        }
    }
}

void gpui_avx512_blend_black_row_repeat_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT sa_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const __m128i zero128 = _mm_setzero_si128();
    const __m512i vzero = _mm512_setzero_si512();
    static const uint8_t LO_IDX[8] = { 0U, 1U, 4U, 5U, 8U, 9U, 12U, 13U };
    static const uint8_t HI_IDX[8] = { 2U, 3U, 6U, 7U, 10U, 11U, 14U, 15U };

    for (size_t x = 0U; x < width; x += 16U) {
        const size_t rem = width - x;
        const size_t n = rem >= 16U ? 16U : rem;
        const __mmask16 k_lane = (__mmask16)(rem >= 16U ? 0xFFFFU : ((1U << rem) - 1U));
        const __m128i sa16 = (rem >= 16U)
            ? _mm_loadu_si128((const __m128i *)(const void *)(sa_row + x))
            : _mm_maskz_loadu_epi8(k_lane, (const void *)(sa_row + x));
        const __mmask16 k_nz = (__mmask16)(_mm_cmpneq_epu8_mask(sa16, zero128) & k_lane);
        if (k_nz == 0U) {
            continue;
        }
        const __m512i vsrc = _mm512_slli_epi32(_mm512_cvtepu8_epi32(sa16), 24);
        alignas(64) uint64_t lo_s[8];
        alignas(64) uint64_t hi_s[8];
        for (size_t p = 0U; p < 8U; ++p) {
            uint32_t sa_l = (LO_IDX[p] < n) ? (uint32_t)sa_row[x + LO_IDX[p]] : 0U;
            lo_s[p] = (uint64_t)(uint16_t)AVX512_PMULHRSW_SCALE[255U - sa_l] * 0x0001000100010001ULL;
            uint32_t sa_h = (HI_IDX[p] < n) ? (uint32_t)sa_row[x + HI_IDX[p]] : 0U;
            hi_s[p] = (uint64_t)(uint16_t)AVX512_PMULHRSW_SCALE[255U - sa_h] * 0x0001000100010001ULL;
        }
        const __m512i vscale_lo = _mm512_loadu_si512((const void *)lo_s);
        const __m512i vscale_hi = _mm512_loadu_si512((const void *)hi_s);
        uint32_t *col_dst = dst_row + x;
        if (k_nz == 0xFFFFU) {
            for (size_t y = 0U; y < rows; ++y) {
                __m512i vd = _mm512_loadu_si512((const void *)col_dst);
                __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale_lo);
                __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale_hi);
                __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(d_lo, d_hi));
                _mm512_storeu_si512((void *)col_dst, out);
                if (y + 1U < rows) {
                    col_dst += fb_stride;
                }
            }
        } else {
            for (size_t y = 0U; y < rows; ++y) {
                __m512i vd = _mm512_maskz_loadu_epi32(k_nz, (const void *)col_dst);
                __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale_lo);
                __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale_hi);
                __m512i out = _mm512_adds_epu8(vsrc, _mm512_packus_epi16(d_lo, d_hi));
                _mm512_mask_storeu_epi32((void *)col_dst, k_nz, out);
                if (y + 1U < rows) {
                    col_dst += fb_stride;
                }
            }
        }
    }
}

void gpui_avx512_blend_black_alpha_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst,
    const uint8_t *GPUI_RESTRICT sa,
    size_t count) {
    if (count == 0U) {
        return;
    }
    const __m128i zero128 = _mm_setzero_si128();
    const __m512i vzero = _mm512_setzero_si512();
    const __m512i v255_32 = _mm512_set1_epi32(255);
    const __m512i v128 = _mm512_set1_epi16(128);
    const __m512i v257 = _mm512_set1_epi16(257);
    const __m512i shuf_inv_lo = _mm512_set_epi8(
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0);
    const __m512i shuf_inv_hi = _mm512_set_epi8(
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8);
    for (size_t i = 0U; i < count; i += 16U) {
        size_t rem = count - i;
        __mmask16 k = (__mmask16)(rem >= 16U ? 0xFFFFU : ((1U << rem) - 1U));
        __m128i sa8 = _mm_maskz_loadu_epi8(k, (const void *)(sa + i));
        __mmask16 k_nz = (__mmask16)(_mm_cmpneq_epu8_mask(sa8, zero128) & k);
        if (k_nz == 0U) {
            continue;
        }
        __m512i vsa = _mm512_cvtepu8_epi32(sa8);
        __m512i vinv32 = _mm512_sub_epi32(v255_32, vsa);
        __m512i inv_lo = _mm512_shuffle_epi8(vinv32, shuf_inv_lo);
        __m512i inv_hi = _mm512_shuffle_epi8(vinv32, shuf_inv_hi);
        __m512i vd = _mm512_maskz_loadu_epi32(k_nz, (const void *)(dst + i));
        __m512i d_lo = _mm512_mulhi_epu16(_mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpacklo_epi8(vd, vzero), inv_lo), v128), v257);
        __m512i d_hi = _mm512_mulhi_epu16(_mm512_add_epi16(_mm512_mullo_epi16(_mm512_unpackhi_epi8(vd, vzero), inv_hi), v128), v257);
        __m512i out = _mm512_adds_epu8(_mm512_slli_epi32(vsa, 24), _mm512_packus_epi16(d_lo, d_hi));
        _mm512_mask_storeu_epi32((void *)(dst + i), k_nz, out);
    }
}

static inline void avx512_blend_span_scaled_hoisted(
    uint32_t *GPUI_RESTRICT dst,
    const uint32_t *GPUI_RESTRICT src,
    const int16_t *GPUI_RESTRICT scale,
    size_t count,
    __m512i vzero,
    __m512i shuf_inv_lo,
    __m512i shuf_inv_hi) {
    if (count <= 16U) {
        const __mmask16 k = (__mmask16)(count == 16U ? 0xFFFFU : ((1U << count) - 1U));
        __m512i vs = (count == 16U)
            ? _mm512_loadu_si512((const void *)src)
            : _mm512_maskz_loadu_epi32(k, (const void *)src);
        __mmask16 k_nz = _mm512_mask_cmpneq_epi32_mask(k, _mm512_srli_epi32(vs, 24), vzero);
        if (k_nz == 0U) {
            return;
        }
        __m256i vsc16 = (count == 16U)
            ? _mm256_loadu_epi16((const void *)scale)
            : _mm256_maskz_loadu_epi16(k, (const void *)scale);
        __m512i vsc32 = _mm512_cvtepu16_epi32(vsc16);
        __m512i sc_lo = _mm512_shuffle_epi8(vsc32, shuf_inv_lo);
        __m512i sc_hi = _mm512_shuffle_epi8(vsc32, shuf_inv_hi);
        __m512i vd = (k_nz == 0xFFFFU)
            ? _mm512_loadu_si512((const void *)dst)
            : _mm512_maskz_loadu_epi32(k_nz, (const void *)dst);
        __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), sc_lo);
        __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), sc_hi);
        __m512i out = _mm512_adds_epu8(vs, _mm512_packus_epi16(d_lo, d_hi));
        if (k_nz == 0xFFFFU) {
            _mm512_storeu_si512((void *)dst, out);
        } else {
            _mm512_mask_storeu_epi32((void *)dst, k_nz, out);
        }
        return;
    }
    for (size_t i = 0U; i < count; i += 16U) {
        size_t rem = count - i;
        __mmask16 k = (__mmask16)(rem >= 16U ? 0xFFFFU : ((1U << rem) - 1U));
        __m512i vs = (rem >= 16U)
            ? _mm512_loadu_si512((const void *)(src + i))
            : _mm512_maskz_loadu_epi32(k, (const void *)(src + i));
        __mmask16 k_nz = _mm512_mask_cmpneq_epi32_mask(k, _mm512_srli_epi32(vs, 24), vzero);
        if (k_nz == 0U) {
            continue;
        }
        __m256i vsc16 = (rem >= 16U)
            ? _mm256_loadu_epi16((const void *)(scale + i))
            : _mm256_maskz_loadu_epi16(k, (const void *)(scale + i));
        __m512i vsc32 = _mm512_cvtepu16_epi32(vsc16);
        __m512i sc_lo = _mm512_shuffle_epi8(vsc32, shuf_inv_lo);
        __m512i sc_hi = _mm512_shuffle_epi8(vsc32, shuf_inv_hi);
        __m512i vd = (k_nz == 0xFFFFU)
            ? _mm512_loadu_si512((const void *)(dst + i))
            : _mm512_maskz_loadu_epi32(k_nz, (const void *)(dst + i));
        __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), sc_lo);
        __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), sc_hi);
        __m512i out = _mm512_adds_epu8(vs, _mm512_packus_epi16(d_lo, d_hi));
        if (k_nz == 0xFFFFU) {
            _mm512_storeu_si512((void *)(dst + i), out);
        } else {
            _mm512_mask_storeu_epi32((void *)(dst + i), k_nz, out);
        }
    }
}

static inline void avx512_blend_solid_hoisted(
    uint32_t *GPUI_RESTRICT dst,
    size_t count,
    uint32_t sa,
    __m512i vsrc,
    __m512i vscale,
    __m512i vzero) {
    if (sa == 255U) {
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
    size_t i = 0U;
    for (; i + 32U <= count; i += 32U) {
        __m512i vd0 = _mm512_loadu_si512((const void *)(dst + i));
        __m512i vd1 = _mm512_loadu_si512((const void *)(dst + i + 16U));
        __m512i lo0 = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd0, vzero), vscale);
        __m512i hi0 = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd0, vzero), vscale);
        __m512i lo1 = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd1, vzero), vscale);
        __m512i hi1 = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd1, vzero), vscale);
        _mm512_storeu_si512((void *)(dst + i), _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo0, hi0)));
        _mm512_storeu_si512((void *)(dst + i + 16U), _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo1, hi1)));
    }
    for (; i + 16U <= count; i += 16U) {
        __m512i vd = _mm512_loadu_si512((const void *)(dst + i));
        __m512i lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale);
        __m512i hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale);
        _mm512_storeu_si512((void *)(dst + i), _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi)));
    }
    size_t rem = count - i;
    if (rem > 0U) {
        __mmask16 k = (__mmask16)((1U << rem) - 1U);
        __m512i vd = _mm512_maskz_loadu_epi32(k, (const void *)(dst + i));
        __m512i lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), vscale);
        __m512i hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), vscale);
        _mm512_mask_storeu_epi32((void *)(dst + i), k, _mm512_adds_epu8(vsrc, _mm512_packus_epi16(lo, hi)));
    }
}

static inline void avx512_blend_black_packed_hoisted(
    uint32_t *GPUI_RESTRICT dst,
    const uint32_t *GPUI_RESTRICT packed,
    size_t count,
    __m512i vzero,
    __m512i vmask_a,
    __m512i shuf_inv_lo,
    __m512i shuf_inv_hi) {
    if (count <= 16U) {
        const __mmask16 k = (__mmask16)(count == 16U ? 0xFFFFU : ((1U << count) - 1U));
        __m512i vp = (count == 16U)
            ? _mm512_loadu_si512((const void *)packed)
            : _mm512_maskz_loadu_epi32(k, (const void *)packed);
        __mmask16 k_nz = _mm512_mask_cmpneq_epi32_mask(k, vp, vzero);
        if (k_nz == 0U) {
            return;
        }
        __m512i sc_lo = _mm512_shuffle_epi8(vp, shuf_inv_lo);
        __m512i sc_hi = _mm512_shuffle_epi8(vp, shuf_inv_hi);
        __m512i vd = (k_nz == 0xFFFFU)
            ? _mm512_loadu_si512((const void *)dst)
            : _mm512_maskz_loadu_epi32(k_nz, (const void *)dst);
        __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), sc_lo);
        __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), sc_hi);
        __m512i out = _mm512_adds_epu8(_mm512_and_si512(vp, vmask_a), _mm512_packus_epi16(d_lo, d_hi));
        if (k_nz == 0xFFFFU) {
            _mm512_storeu_si512((void *)dst, out);
        } else {
            _mm512_mask_storeu_epi32((void *)dst, k_nz, out);
        }
        return;
    }
    for (size_t i = 0U; i < count; i += 16U) {
        size_t rem = count - i;
        __mmask16 k = (__mmask16)(rem >= 16U ? 0xFFFFU : ((1U << rem) - 1U));
        __m512i vp = (rem >= 16U)
            ? _mm512_loadu_si512((const void *)(packed + i))
            : _mm512_maskz_loadu_epi32(k, (const void *)(packed + i));
        __mmask16 k_nz = _mm512_mask_cmpneq_epi32_mask(k, vp, vzero);
        if (k_nz == 0U) {
            continue;
        }
        __m512i sc_lo = _mm512_shuffle_epi8(vp, shuf_inv_lo);
        __m512i sc_hi = _mm512_shuffle_epi8(vp, shuf_inv_hi);
        __m512i vd = (k_nz == 0xFFFFU)
            ? _mm512_loadu_si512((const void *)(dst + i))
            : _mm512_maskz_loadu_epi32(k_nz, (const void *)(dst + i));
        __m512i d_lo = _mm512_mulhrs_epi16(_mm512_unpacklo_epi8(vd, vzero), sc_lo);
        __m512i d_hi = _mm512_mulhrs_epi16(_mm512_unpackhi_epi8(vd, vzero), sc_hi);
        __m512i out = _mm512_adds_epu8(_mm512_and_si512(vp, vmask_a), _mm512_packus_epi16(d_lo, d_hi));
        if (k_nz == 0xFFFFU) {
            _mm512_storeu_si512((void *)(dst + i), out);
        } else {
            _mm512_mask_storeu_epi32((void *)(dst + i), k_nz, out);
        }
    }
}

void gpui_avx512_blend_quad_lut_band_rgba8(const gpui_quad_lut_band_args_t *args) {
    if (args == nullptr) {
        return;
    }
    uint32_t *GPUI_RESTRICT fb = args->fb;
    const size_t fb_stride = args->fb_stride;
    const int32_t rx0 = args->rx0;
    const int32_t rx1 = args->rx1;
    const int32_t by0 = args->by0;
    const int32_t by1 = args->by1;
    const int32_t anchor_y = args->anchor_y;
    const bool is_top = args->is_top;
    const int32_t L = args->L;
    const int32_t R = args->R;
    const int32_t ext = args->ext;
    const size_t lut_stride = args->lut_stride;
    const uint8_t *GPUI_RESTRICT solid_end = args->solid_end;
    const uint8_t *GPUI_RESTRICT arc_end = args->arc_end;
    const uint32_t *GPUI_RESTRICT flat_col = args->flat_col;
    const uint32_t *GPUI_RESTRICT left_lut = args->left_lut;
    const uint32_t *GPUI_RESTRICT right_lut = args->right_lut;
    const int16_t *GPUI_RESTRICT left_scale = args->left_scale;
    const int16_t *GPUI_RESTRICT right_scale = args->right_scale;

    if (fb == nullptr || solid_end == nullptr || arc_end == nullptr ||
        flat_col == nullptr || left_lut == nullptr || right_lut == nullptr ||
        left_scale == nullptr || right_scale == nullptr ||
        by1 <= by0 || rx1 <= rx0 || by0 < 0 || rx0 < 0 || ext <= 0 ||
        lut_stride < (size_t)ext || fb_stride < (size_t)rx1) {
        return;
    }
    const __m512i vzero = _mm512_setzero_si512();
    const __m512i shuf_inv_lo = _mm512_set_epi8(
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0);
    const __m512i shuf_inv_hi = _mm512_set_epi8(
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8);

    const int64_t L64 = (int64_t)L;
    const int64_t R64 = (int64_t)R;
    const int64_t ext64 = (int64_t)ext;
    const int64_t rx0_64 = (int64_t)rx0;
    const int64_t rx1_64 = (int64_t)rx1;
    const int64_t anchor64 = (int64_t)anchor_y;

    uint32_t cached_fc = 0U;
    __m512i vsrc_fc = vzero;
    __m512i vscale_fc = vzero;

    for (int32_t y = by0; y < by1; ++y) {
        int64_t dy = is_top ? ((anchor64 - 1LL) - (int64_t)y) : ((int64_t)y - anchor64);
        if (dy < 0LL || dy >= ext64) {
            continue;
        }
        int64_t s_end = (int64_t)solid_end[dy];
        int64_t a_end = (int64_t)arc_end[dy];
        if (s_end > ext64) { s_end = ext64; }
        if (a_end > ext64) { a_end = ext64; }
        if (a_end < s_end) { a_end = s_end; }
        uint32_t fc = flat_col[dy];
        uint32_t *row = fb + ((size_t)y * fb_stride);
        size_t row_off = (size_t)dy * lut_stride;

        int64_t lx0 = (L64 - a_end) > rx0_64 ? (L64 - a_end) : rx0_64;
        int64_t lx1 = (L64 - s_end) < rx1_64 ? (L64 - s_end) : rx1_64;
        if (lx1 > lx0) {
            size_t loff = row_off + (size_t)(lx0 - (L64 - ext64));
            avx512_blend_span_scaled_hoisted(row + lx0, left_lut + loff, left_scale + loff,
                                             (size_t)(lx1 - lx0), vzero, shuf_inv_lo, shuf_inv_hi);
        }
        uint32_t fc_a = (fc >> 24U) & 0xFFU;
        if (fc_a != 0U) {
            int64_t mx0 = (L64 - s_end) > rx0_64 ? (L64 - s_end) : rx0_64;
            int64_t mx1 = (R64 + s_end) < rx1_64 ? (R64 + s_end) : rx1_64;
            if (mx1 > mx0) {
                if (fc != cached_fc) {
                    cached_fc = fc;
                    vsrc_fc = _mm512_set1_epi32((int)fc);
                    vscale_fc = _mm512_set1_epi16(AVX512_PMULHRSW_SCALE[255U - fc_a]);
                }
                avx512_blend_solid_hoisted(row + mx0, (size_t)(mx1 - mx0), fc_a,
                                           vsrc_fc, vscale_fc, vzero);
            }
        }
        int64_t rx_s = (R64 + s_end) > rx0_64 ? (R64 + s_end) : rx0_64;
        int64_t rx_e = (R64 + a_end) < rx1_64 ? (R64 + a_end) : rx1_64;
        if (rx_e > rx_s) {
            size_t roff = row_off + (size_t)(rx_s - R64);
            avx512_blend_span_scaled_hoisted(row + rx_s, right_lut + roff, right_scale + roff,
                                             (size_t)(rx_e - rx_s), vzero, shuf_inv_lo, shuf_inv_hi);
        }
    }
}

void gpui_avx512_blend_shadow_black_lut_band_rgba8(const gpui_shadow_lut_band_args_t *args) {
    if (args == nullptr) {
        return;
    }
    uint32_t *GPUI_RESTRICT fb = args->fb;
    const size_t fb_stride = args->fb_stride;
    const int32_t rx0 = args->rx0;
    const int32_t rx1 = args->rx1;
    const int32_t by0 = args->by0;
    const int32_t by1 = args->by1;
    const int32_t anchor_y = args->anchor_y;
    const bool is_top = args->is_top;
    const int32_t L = args->L;
    const int32_t R = args->R;
    const int32_t ext = args->ext;
    const size_t lut_stride = args->lut_stride;
    const uint8_t *GPUI_RESTRICT full_end = args->full_end;
    const uint8_t *GPUI_RESTRICT nz_end = args->nz_end;
    const uint32_t *GPUI_RESTRICT flat_col = args->flat_col;
    const uint32_t *GPUI_RESTRICT left_packed = args->left_packed;
    const uint32_t *GPUI_RESTRICT right_packed = args->right_packed;

    if (fb == nullptr || full_end == nullptr || nz_end == nullptr ||
        flat_col == nullptr || left_packed == nullptr || right_packed == nullptr ||
        by1 <= by0 || rx1 <= rx0 || by0 < 0 || rx0 < 0 || ext <= 0 ||
        lut_stride < (size_t)ext || fb_stride < (size_t)rx1) {
        return;
    }
    const __m512i vzero = _mm512_setzero_si512();
    const __m512i vmask_a = _mm512_set1_epi32((int)0xFF000000U);
    const __m512i shuf_inv_lo = _mm512_set_epi8(
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0);
    const __m512i shuf_inv_hi = _mm512_set_epi8(
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8);

    const int64_t L64 = (int64_t)L;
    const int64_t R64 = (int64_t)R;
    const int64_t ext64 = (int64_t)ext;
    const int64_t rx0_64 = (int64_t)rx0;
    const int64_t rx1_64 = (int64_t)rx1;
    const int64_t anchor64 = (int64_t)anchor_y;

    uint32_t cached_fc = 0U;
    __m512i vsrc_fc = vzero;
    __m512i vscale_fc = vzero;

    for (int32_t y = by0; y < by1; ++y) {
        int64_t dy = is_top ? ((anchor64 - 1LL) - (int64_t)y) : ((int64_t)y - anchor64);
        if (dy < 0LL || dy >= ext64) {
            continue;
        }
        int64_t f_end = (int64_t)full_end[dy];
        int64_t n_end = (int64_t)nz_end[dy];
        if (f_end > ext64) { f_end = ext64; }
        if (n_end > ext64) { n_end = ext64; }
        if (n_end < f_end) { n_end = f_end; }
        uint32_t fc = flat_col[dy];
        uint32_t *row = fb + ((size_t)y * fb_stride);
        size_t row_off = (size_t)dy * lut_stride;

        int64_t lx0 = (L64 - n_end) > rx0_64 ? (L64 - n_end) : rx0_64;
        int64_t lx1 = (L64 - f_end) < rx1_64 ? (L64 - f_end) : rx1_64;
        if (lx1 > lx0) {
            avx512_blend_black_packed_hoisted(row + lx0, left_packed + row_off + (size_t)(lx0 - (L64 - ext64)),
                                              (size_t)(lx1 - lx0), vzero, vmask_a, shuf_inv_lo, shuf_inv_hi);
        }
        uint32_t fc_a = (fc >> 24U) & 0xFFU;
        if (fc_a != 0U) {
            int64_t mx0 = (L64 - f_end) > rx0_64 ? (L64 - f_end) : rx0_64;
            int64_t mx1 = (R64 + f_end) < rx1_64 ? (R64 + f_end) : rx1_64;
            if (mx1 > mx0) {
                if (fc != cached_fc) {
                    cached_fc = fc;
                    vsrc_fc = _mm512_set1_epi32((int)fc);
                    vscale_fc = _mm512_set1_epi16(AVX512_PMULHRSW_SCALE[255U - fc_a]);
                }
                avx512_blend_solid_hoisted(row + mx0, (size_t)(mx1 - mx0), fc_a,
                                           vsrc_fc, vscale_fc, vzero);
            }
        }
        int64_t rx_s = (R64 + f_end) > rx0_64 ? (R64 + f_end) : rx0_64;
        int64_t rx_e = (R64 + n_end) < rx1_64 ? (R64 + n_end) : rx1_64;
        if (rx_e > rx_s) {
            avx512_blend_black_packed_hoisted(row + rx_s, right_packed + row_off + (size_t)(rx_s - R64),
                                              (size_t)(rx_e - rx_s), vzero, vmask_a, shuf_inv_lo, shuf_inv_hi);
        }
    }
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
