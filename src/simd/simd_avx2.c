#include "simd/simd_internal.h"

#include <immintrin.h>

static const int16_t AVX2_PMULHRSW_SCALE[256] = {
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
    __m256i vscale = _mm256_set1_epi16(AVX2_PMULHRSW_SCALE[255U - sa]);

    size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)(dst + i));
        __m256i lo = _mm256_mulhrs_epi16(_mm256_unpacklo_epi8(vd, vzero), vscale);
        __m256i hi = _mm256_mulhrs_epi16(_mm256_unpackhi_epi8(vd, vzero), vscale);
        __m256i out = _mm256_adds_epu8(vsrc, _mm256_packus_epi16(lo, hi));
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
    __m256i v257 = _mm256_set1_epi16(257);
    __m256i shuf_alpha = _mm256_setr_epi8(
        6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15,
        6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15);

    size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        __m256i vs = _mm256_loadu_si256((const __m256i *)(const void *)(src + i));
        __m256i nz_mask = _mm256_cmpgt_epi32(_mm256_srli_epi32(vs, 24), vzero);
        if (_mm256_testz_si256(nz_mask, nz_mask)) {
            continue;
        }
        vs = _mm256_and_si256(vs, nz_mask);
        __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)(dst + i));

        __m256i s_lo = _mm256_unpacklo_epi8(vs, vzero);
        __m256i s_hi = _mm256_unpackhi_epi8(vs, vzero);
        __m256i inv_lo = _mm256_sub_epi16(v255, _mm256_shuffle_epi8(s_lo, shuf_alpha));
        __m256i inv_hi = _mm256_sub_epi16(v255, _mm256_shuffle_epi8(s_hi, shuf_alpha));

        __m256i d_lo = _mm256_mulhi_epu16(_mm256_add_epi16(_mm256_mullo_epi16(_mm256_unpacklo_epi8(vd, vzero), inv_lo), v128), v257);
        __m256i d_hi = _mm256_mulhi_epu16(_mm256_add_epi16(_mm256_mullo_epi16(_mm256_unpackhi_epi8(vd, vzero), inv_hi), v128), v257);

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

static inline __m256i avx2_div255_epu32(__m256i prod) {
    __m256i v128 = _mm256_set1_epi32(128);
    __m256i t = _mm256_add_epi32(prod, v128);
    return _mm256_srli_epi32(_mm256_add_epi32(t, _mm256_srli_epi32(t, 8)), 8);
}

int32_t gpui_avx2_shadow_span_rgba8(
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
    if (x1 - x0 < 8) {
        return x0;
    }
    const uint32_t base_a = color_rgba >> 24U;
    if (base_a == 0U) {
        return x1;
    }
    const bool is_black = ((color_rgba & 0x00FFFFFFU) == 0U);
    const __m256 voffs = _mm256_set_ps(7.5f, 6.5f, 5.5f, 4.5f, 3.5f, 2.5f, 1.5f, 0.5f);
    const __m256 vcx = _mm256_set1_ps(cx);
    const __m256 vhx_r = _mm256_set1_ps(hx_r);
    const __m256 vmy2 = _mm256_set1_ps(my2);
    const __m256 vrad = _mm256_set1_ps(rad);
    const __m256 vmy_minus_rad = _mm256_set1_ps(my - rad);
    const __m256 vblur = _mm256_set1_ps(blur);
    const __m256 vinv_blur = _mm256_set1_ps(inv_blur);
    const __m256 vzero = _mm256_setzero_ps();
    const __m256 vone = _mm256_set1_ps(1.0f);
    const __m256 v255f = _mm256_set1_ps(255.0f);
    const __m256 vabs_mask = _mm256_castsi256_ps(_mm256_set1_epi32(0x7FFFFFFF));
    const __m256i vbase_a = _mm256_set1_epi32((int)base_a);
    const __m256i vzero_i = _mm256_setzero_si256();
    const __m256i v255_16 = _mm256_set1_epi16(255);
    const __m256i v128_16 = _mm256_set1_epi16(128);
    const __m256i shuf_alpha = _mm256_set_epi8(
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6,
        15, 14, 15, 14, 15, 14, 15, 14, 7, 6, 7, 6, 7, 6, 7, 6);
    const __m256i vr_c = _mm256_set1_epi32((int)(color_rgba & 0xFFU));
    const __m256i vg_c = _mm256_set1_epi32((int)((color_rgba >> 8U) & 0xFFU));
    const __m256i vb_c = _mm256_set1_epi32((int)((color_rgba >> 16U) & 0xFFU));

    int32_t x = x0;
    for (; x + 8 <= x1; x += 8) {
        __m256 vpx = _mm256_add_ps(_mm256_set1_ps((float)x), voffs);
        __m256 vqx = _mm256_sub_ps(_mm256_and_ps(_mm256_sub_ps(vpx, vcx), vabs_mask), vhx_r);

        __m256 vd;
        if (qy <= 0.0f) {
            vd = _mm256_sub_ps(vqx, vrad);
        } else {
            __m256 pos_m = _mm256_cmp_ps(vqx, vzero, _CMP_GT_OQ);
            if (_mm256_movemask_ps(pos_m) == 0) {
                vd = vmy_minus_rad;
            } else {
                __m256 vd2 = _mm256_add_ps(_mm256_mul_ps(vqx, vqx), vmy2);
                __m256 vd_pos = _mm256_sub_ps(_mm256_sqrt_ps(vd2), vrad);
                vd = _mm256_blendv_ps(vmy_minus_rad, vd_pos, pos_m);
            }
        }

        __m256 act_m = _mm256_cmp_ps(vd, vblur, _CMP_LT_OQ);
        if (_mm256_movemask_ps(act_m) == 0) {
            continue;
        }
        __m256 vdp = _mm256_max_ps(vd, vzero);
        __m256 vt = _mm256_sub_ps(vone, _mm256_mul_ps(vdp, vinv_blur));
        __m256 vtt = _mm256_mul_ps(_mm256_mul_ps(vt, vt), v255f);
        __m256i vcov = _mm256_and_si256(_mm256_cvttps_epi32(vtt), _mm256_castps_si256(act_m));
        __m256i vsa = avx2_div255_epu32(_mm256_mullo_epi32(vbase_a, vcov));
        if (_mm256_testz_si256(vsa, vsa)) {
            continue;
        }

        __m256i vsrc;
        if (is_black) {
            vsrc = _mm256_slli_epi32(vsa, 24);
        } else {
            __m256i vr = avx2_div255_epu32(_mm256_mullo_epi32(vr_c, vsa));
            __m256i vg = avx2_div255_epu32(_mm256_mullo_epi32(vg_c, vsa));
            __m256i vb = avx2_div255_epu32(_mm256_mullo_epi32(vb_c, vsa));
            vsrc = _mm256_or_si256(
                _mm256_or_si256(vr, _mm256_slli_epi32(vg, 8)),
                _mm256_or_si256(_mm256_slli_epi32(vb, 16), _mm256_slli_epi32(vsa, 24)));
        }

        __m256i vd_px = _mm256_loadu_si256((const __m256i *)(const void *)(row + (x - x0)));
        __m256i s_lo = _mm256_unpacklo_epi8(vsrc, vzero_i);
        __m256i s_hi = _mm256_unpackhi_epi8(vsrc, vzero_i);
        __m256i inv_lo = _mm256_sub_epi16(v255_16, _mm256_shuffle_epi8(s_lo, shuf_alpha));
        __m256i inv_hi = _mm256_sub_epi16(v255_16, _mm256_shuffle_epi8(s_hi, shuf_alpha));
        __m256i d_lo = _mm256_unpacklo_epi8(vd_px, vzero_i);
        __m256i d_hi = _mm256_unpackhi_epi8(vd_px, vzero_i);
        d_lo = _mm256_add_epi16(_mm256_mullo_epi16(d_lo, inv_lo), v128_16);
        d_lo = _mm256_srli_epi16(_mm256_add_epi16(d_lo, _mm256_srli_epi16(d_lo, 8)), 8);
        d_hi = _mm256_add_epi16(_mm256_mullo_epi16(d_hi, inv_hi), v128_16);
        d_hi = _mm256_srli_epi16(_mm256_add_epi16(d_hi, _mm256_srli_epi16(d_hi, 8)), 8);
        __m256i out = _mm256_adds_epu8(vsrc, _mm256_packus_epi16(d_lo, d_hi));
        _mm256_storeu_si256((__m256i *)(void *)(row + (x - x0)), out);
    }
    return x;
}

GPUI_INLINE uint32_t avx2_div255_u32(uint32_t x) {
    uint32_t t = x + 128U;
    return (t + (t >> 8U)) >> 8U;
}

GPUI_INLINE uint32_t avx2_blend_sprite_tail_px(uint32_t dst, uint32_t color, uint32_t eff_a) {
    if (eff_a == 0U) { return dst; }
    if (eff_a == 255U) { return (color & 0x00FFFFFFU) | 0xFF000000U; }
    uint32_t inv_a = 255U - eff_a;
    uint32_t r = avx2_div255_u32((color & 0xFFU) * eff_a) + avx2_div255_u32((dst & 0xFFU) * inv_a);
    uint32_t g = avx2_div255_u32(((color >> 8U) & 0xFFU) * eff_a) + avx2_div255_u32(((dst >> 8U) & 0xFFU) * inv_a);
    uint32_t b = avx2_div255_u32(((color >> 16U) & 0xFFU) * eff_a) + avx2_div255_u32(((dst >> 16U) & 0xFFU) * inv_a);
    uint32_t a = eff_a + avx2_div255_u32(((dst >> 24U) & 0xFFU) * inv_a);
    if (r > 255U) { r = 255U; }
    if (g > 255U) { g = 255U; }
    if (b > 255U) { b = 255U; }
    if (a > 255U) { a = 255U; }
    return r | (g << 8U) | (b << 16U) | (a << 24U);
}

/* OPT-13: 4-wide AVX2 monochrome glyph blitter (bit-exact div255 + empty-quad skip) */
void gpui_avx2_blit_mono_sprite_rgba8(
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
    const int16_t sr_s = AVX2_PMULHRSW_SCALE[color & 0xFFU];
    const int16_t sg_s = AVX2_PMULHRSW_SCALE[(color >> 8U) & 0xFFU];
    const int16_t sb_s = AVX2_PMULHRSW_SCALE[(color >> 16U) & 0xFFU];
    const int16_t sa_s = AVX2_PMULHRSW_SCALE[255U];
    const __m128i vcol_px = _mm_set_epi16(sa_s, sb_s, sg_s, sr_s, sa_s, sb_s, sg_s, sr_s);
    const __m256i vcol_scale = _mm256_broadcastsi128_si256(vcol_px);
    const __m256i v128 = _mm256_set1_epi16(128);
    const __m256i v255 = _mm256_set1_epi16(255);
    const __m256i v257 = _mm256_set1_epi16(257);
    const __m128i vsa_scale128 = _mm_set1_epi16(AVX2_PMULHRSW_SCALE[sa]);
    const __m128i shuf_lo = _mm_set_epi8(3, 2, 3, 2, 3, 2, 3, 2, 1, 0, 1, 0, 1, 0, 1, 0);
    const __m128i shuf_hi = _mm_set_epi8(7, 6, 7, 6, 7, 6, 7, 6, 5, 4, 5, 4, 5, 4, 5, 4);

    for (size_t y = 0U; y < rows; ++y) {
        size_t x = 0U;
        for (; x + 4U <= span_len; x += 4U) {
            uint32_t c4 = (uint32_t)src_row[x] | ((uint32_t)src_row[x + 1U] << 8U) |
                          ((uint32_t)src_row[x + 2U] << 16U) | ((uint32_t)src_row[x + 3U] << 24U);
            if (c4 == 0U) {
                continue;
            }
            __m128i veff = _mm_cvtepu8_epi16(_mm_cvtsi32_si128((int)c4));
            if (sa != 255U) {
                veff = _mm_mulhrs_epi16(veff, vsa_scale128);
                if (_mm_testz_si128(veff, veff)) {
                    continue;
                }
            }
            __m256i va = _mm256_set_m128i(_mm_shuffle_epi8(veff, shuf_hi), _mm_shuffle_epi8(veff, shuf_lo));
            __m128i vd8 = _mm_loadu_si128((const __m128i *)(const void *)(dst_row + x));
            __m256i vd16 = _mm256_cvtepu8_epi16(vd8);
            __m256i spm = _mm256_mulhrs_epi16(va, vcol_scale);
            __m256i dsc = _mm256_mulhi_epu16(_mm256_add_epi16(_mm256_mullo_epi16(vd16, _mm256_sub_epi16(v255, va)), v128), v257);
            __m256i out16 = _mm256_add_epi16(spm, dsc);
            __m128i out8 = _mm_packus_epi16(_mm256_castsi256_si128(out16), _mm256_extracti128_si256(out16, 1));
            _mm_storeu_si128((__m128i *)(void *)(dst_row + x), out8);
        }
        for (; x < span_len; ++x) {
            uint8_t cov = src_row[x];
            if (cov == 0U) { continue; }
            uint32_t eff_a = (sa == 255U) ? (uint32_t)cov : avx2_div255_u32(sa * (uint32_t)cov);
            if (eff_a != 0U) {
                dst_row[x] = avx2_blend_sprite_tail_px(dst_row[x], color, eff_a);
            }
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
            src_row += atlas_stride;
        }
    }
}

/* OPT-14 / OPT-17: 2D AVX2 solid-rect overwrite & PMULHRSW premultiplied OVER blitter */
void gpui_avx2_fill_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const __m256i vsrc = _mm256_set1_epi32((int)color);
    const size_t full_end = width & ~(size_t)7U;

    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < full_end; x += 8U) {
            _mm256_storeu_si256((__m256i *)(void *)(dst_row + x), vsrc);
        }
        for (size_t x = full_end; x < width; ++x) {
            dst_row[x] = color;
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

void gpui_avx2_blend_solid_rect_rgba8(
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
        gpui_avx2_fill_rect_rgba8(dst_row, fb_stride, width, rows, src_premul_rgba);
        return;
    }

    const __m256i vsrc = _mm256_set1_epi32((int)src_premul_rgba);
    const __m256i vzero = _mm256_setzero_si256();
    const __m256i vscale = _mm256_set1_epi16(AVX2_PMULHRSW_SCALE[255U - sa]);
    const size_t full_end = width & ~(size_t)7U;
    const size_t rem = width - full_end;

    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < full_end; x += 8U) {
            __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)(dst_row + x));
            __m256i lo = _mm256_mulhrs_epi16(_mm256_unpacklo_epi8(vd, vzero), vscale);
            __m256i hi = _mm256_mulhrs_epi16(_mm256_unpackhi_epi8(vd, vzero), vscale);
            __m256i out = _mm256_adds_epu8(vsrc, _mm256_packus_epi16(lo, hi));
            _mm256_storeu_si256((__m256i *)(void *)(dst_row + x), out);
        }
        if (rem > 0U) {
            gpui_scalar_blend_solid_rgba8(dst_row + full_end, src_premul_rgba, rem);
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

void gpui_avx2_blend_row_repeat_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint32_t *GPUI_RESTRICT src_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const __m256i vzero = _mm256_setzero_si256();
    static const uint8_t LO_IDX[4] = { 0U, 1U, 4U, 5U };
    static const uint8_t HI_IDX[4] = { 2U, 3U, 6U, 7U };

    const size_t full_end = width & ~(size_t)7U;
    for (size_t x = 0U; x < full_end; x += 8U) {
        const __m256i vsrc = _mm256_loadu_si256((const __m256i *)(const void *)(src_row + x));
        const __m256i nz_mask = _mm256_cmpgt_epi32(_mm256_srli_epi32(vsrc, 24), vzero);
        if (_mm256_testz_si256(nz_mask, nz_mask)) {
            continue;
        }
        const __m256i vsrc_clean = _mm256_and_si256(vsrc, nz_mask);
        uint64_t lo_s[4];
        uint64_t hi_s[4];
        for (size_t p = 0U; p < 4U; ++p) {
            uint32_t sa_l = (src_row[x + LO_IDX[p]] >> 24U) & 0xFFU;
            lo_s[p] = (uint64_t)(uint16_t)AVX2_PMULHRSW_SCALE[255U - sa_l] * 0x0001000100010001ULL;
            uint32_t sa_h = (src_row[x + HI_IDX[p]] >> 24U) & 0xFFU;
            hi_s[p] = (uint64_t)(uint16_t)AVX2_PMULHRSW_SCALE[255U - sa_h] * 0x0001000100010001ULL;
        }
        const __m256i vscale_lo = _mm256_loadu_si256((const __m256i *)(const void *)lo_s);
        const __m256i vscale_hi = _mm256_loadu_si256((const __m256i *)(const void *)hi_s);
        uint32_t *col_dst = dst_row + x;
        for (size_t y = 0U; y < rows; ++y) {
            __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)col_dst);
            __m256i d_lo = _mm256_mulhrs_epi16(_mm256_unpacklo_epi8(vd, vzero), vscale_lo);
            __m256i d_hi = _mm256_mulhrs_epi16(_mm256_unpackhi_epi8(vd, vzero), vscale_hi);
            __m256i out = _mm256_adds_epu8(vsrc_clean, _mm256_packus_epi16(d_lo, d_hi));
            _mm256_storeu_si256((__m256i *)(void *)col_dst, out);
            if (y + 1U < rows) {
                col_dst += fb_stride;
            }
        }
    }
    const size_t rem = width - full_end;
    if (rem > 0U) {
        uint32_t *col_dst = dst_row + full_end;
        for (size_t y = 0U; y < rows; ++y) {
            gpui_scalar_blend_span_rgba8(col_dst, src_row + full_end, rem);
            if (y + 1U < rows) {
                col_dst += fb_stride;
            }
        }
    }
}

void gpui_avx2_blend_black_alpha_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst,
    const uint8_t *GPUI_RESTRICT sa,
    size_t count) {
    if (count == 0U) {
        return;
    }
    const __m256i vzero = _mm256_setzero_si256();
    const __m256i v255_32 = _mm256_set1_epi32(255);
    const __m256i v128 = _mm256_set1_epi16(128);
    const __m256i v257 = _mm256_set1_epi16(257);
    const __m256i shuf_inv_lo = _mm256_set_epi8(
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0,
        5, 4, 5, 4, 5, 4, 5, 4, 1, 0, 1, 0, 1, 0, 1, 0);
    const __m256i shuf_inv_hi = _mm256_set_epi8(
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8,
        13, 12, 13, 12, 13, 12, 13, 12, 9, 8, 9, 8, 9, 8, 9, 8);
    size_t i = 0U;
    for (; i + 8U <= count; i += 8U) {
        uint64_t sa64 = 0U;
        __builtin_memcpy(&sa64, sa + i, sizeof(sa64));
        if (sa64 == 0U) {
            continue;
        }
        __m128i sa8 = _mm_cvtsi64_si128((long long)sa64);
        __m256i vsa = _mm256_cvtepu8_epi32(sa8);
        __m256i vinv32 = _mm256_sub_epi32(v255_32, vsa);
        __m256i inv_lo = _mm256_shuffle_epi8(vinv32, shuf_inv_lo);
        __m256i inv_hi = _mm256_shuffle_epi8(vinv32, shuf_inv_hi);
        __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)(dst + i));
        __m256i d_lo = _mm256_mulhi_epu16(_mm256_add_epi16(_mm256_mullo_epi16(_mm256_unpacklo_epi8(vd, vzero), inv_lo), v128), v257);
        __m256i d_hi = _mm256_mulhi_epu16(_mm256_add_epi16(_mm256_mullo_epi16(_mm256_unpackhi_epi8(vd, vzero), inv_hi), v128), v257);
        __m256i out = _mm256_adds_epu8(_mm256_slli_epi32(vsa, 24), _mm256_packus_epi16(d_lo, d_hi));
        _mm256_storeu_si256((__m256i *)(void *)(dst + i), out);
    }
    for (; i < count; ++i) {
        uint32_t a = (uint32_t)sa[i];
        if (a == 0U) {
            continue;
        }
        if (a == 255U) {
            dst[i] = 0xFF000000U;
            continue;
        }
        uint32_t inv_a = 255U - a;
        uint32_t d = dst[i];
        uint32_t d_rb = (d & 0x00FF00FFU) * inv_a + 0x00800080U;
        d_rb = ((d_rb + ((d_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
        uint32_t d_ga = ((d >> 8U) & 0x00FF00FFU) * inv_a + 0x00800080U;
        d_ga = ((d_ga + ((d_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
        uint32_t da = (d_ga >> 16U) + a;
        if (da > 255U) { da = 255U; }
        dst[i] = d_rb | ((d_ga & 0xFFU) << 8U) | (da << 24U);
    }
}

void gpui_avx2_blend_black_row_repeat_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT sa_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const __m256i vzero = _mm256_setzero_si256();
    static const uint8_t LO_IDX[4] = { 0U, 1U, 4U, 5U };
    static const uint8_t HI_IDX[4] = { 2U, 3U, 6U, 7U };

    const size_t full_end = width & ~(size_t)7U;
    for (size_t x = 0U; x < full_end; x += 8U) {
        uint64_t sa64 = 0U;
        __builtin_memcpy(&sa64, sa_row + x, sizeof(sa64));
        if (sa64 == 0U) {
            continue;
        }
        __m128i sa8 = _mm_cvtsi64_si128((long long)sa64);
        const __m256i vsrc = _mm256_slli_epi32(_mm256_cvtepu8_epi32(sa8), 24);
        uint64_t lo_s[4];
        uint64_t hi_s[4];
        for (size_t p = 0U; p < 4U; ++p) {
            uint32_t sa_l = (uint32_t)sa_row[x + LO_IDX[p]];
            lo_s[p] = (uint64_t)(uint16_t)AVX2_PMULHRSW_SCALE[255U - sa_l] * 0x0001000100010001ULL;
            uint32_t sa_h = (uint32_t)sa_row[x + HI_IDX[p]];
            hi_s[p] = (uint64_t)(uint16_t)AVX2_PMULHRSW_SCALE[255U - sa_h] * 0x0001000100010001ULL;
        }
        const __m256i vscale_lo = _mm256_loadu_si256((const __m256i *)(const void *)lo_s);
        const __m256i vscale_hi = _mm256_loadu_si256((const __m256i *)(const void *)hi_s);
        uint32_t *col_dst = dst_row + x;
        for (size_t y = 0U; y < rows; ++y) {
            __m256i vd = _mm256_loadu_si256((const __m256i *)(const void *)col_dst);
            __m256i d_lo = _mm256_mulhrs_epi16(_mm256_unpacklo_epi8(vd, vzero), vscale_lo);
            __m256i d_hi = _mm256_mulhrs_epi16(_mm256_unpackhi_epi8(vd, vzero), vscale_hi);
            __m256i out = _mm256_adds_epu8(vsrc, _mm256_packus_epi16(d_lo, d_hi));
            _mm256_storeu_si256((__m256i *)(void *)col_dst, out);
            if (y + 1U < rows) {
                col_dst += fb_stride;
            }
        }
    }
    const size_t rem = width - full_end;
    if (rem > 0U) {
        uint32_t *col_dst = dst_row + full_end;
        for (size_t y = 0U; y < rows; ++y) {
            gpui_avx2_blend_black_alpha_u8_rgba8(col_dst, sa_row + full_end, rem);
            if (y + 1U < rows) {
                col_dst += fb_stride;
            }
        }
    }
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
