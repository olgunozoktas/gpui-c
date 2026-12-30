#include "simd/simd_internal.h"

#if defined(__wasm_simd128__)
#include <wasm_simd128.h>

static void wasm128_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src_premul_rgba, size_t count) {
    uint32_t sa = (src_premul_rgba >> 24U) & 0xFFU;
    if (sa == 0U) {
        return;
    }
    if (sa == 255U) {
        v128_t vsrc = wasm_i32x4_splat((int32_t)src_premul_rgba);
        size_t i = 0U;
        for (; i + 4U <= count; i += 4U) {
            wasm_v128_store(dst + i, vsrc);
        }
        gpui_scalar_blend_solid_rgba8(dst + i, src_premul_rgba, count - i);
        return;
    }

    uint16_t inv_a = (uint16_t)(255U - sa);
    v128_t vsrc = wasm_i32x4_splat((int32_t)src_premul_rgba);
    v128_t vinv = wasm_i16x8_splat((int16_t)inv_a);
    v128_t vround = wasm_i16x8_splat(128);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        v128_t vd = wasm_v128_load(dst + i);
        v128_t lo = wasm_u16x8_extend_low_u8x16(vd);
        v128_t hi = wasm_u16x8_extend_high_u8x16(vd);

        v128_t plo = wasm_i16x8_add(wasm_i16x8_mul(lo, vinv), vround);
        plo = wasm_u16x8_shr(wasm_i16x8_add(plo, wasm_u16x8_shr(plo, 8U)), 8U);

        v128_t phi = wasm_i16x8_add(wasm_i16x8_mul(hi, vinv), vround);
        phi = wasm_u16x8_shr(wasm_i16x8_add(phi, wasm_u16x8_shr(phi, 8U)), 8U);

        v128_t scaled = wasm_u8x16_narrow_i16x8(plo, phi);
        v128_t out = wasm_u8x16_add_sat(vsrc, scaled);
        wasm_v128_store(dst + i, out);
    }
    gpui_scalar_blend_solid_rgba8(dst + i, src_premul_rgba, count - i);
}

static void wasm128_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count) {
    const v128_t v255 = wasm_i16x8_splat(255);
    const v128_t vround = wasm_i16x8_splat(128);
    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        v128_t vs = wasm_v128_load(src + i);
        v128_t vd = wasm_v128_load(dst + i);

        /* Broadcast each pixel's alpha byte to all 4 lanes of that pixel */
        v128_t sa_bytes = wasm_i8x16_shuffle(vs, vs, 3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15);
        v128_t inv_lo = wasm_i16x8_sub(v255, wasm_u16x8_extend_low_u8x16(sa_bytes));
        v128_t inv_hi = wasm_i16x8_sub(v255, wasm_u16x8_extend_high_u8x16(sa_bytes));

        v128_t dlo = wasm_u16x8_extend_low_u8x16(vd);
        v128_t dhi = wasm_u16x8_extend_high_u8x16(vd);

        v128_t plo = wasm_i16x8_add(wasm_i16x8_mul(dlo, inv_lo), vround);
        plo = wasm_u16x8_shr(wasm_i16x8_add(plo, wasm_u16x8_shr(plo, 8U)), 8U);

        v128_t phi = wasm_i16x8_add(wasm_i16x8_mul(dhi, inv_hi), vround);
        phi = wasm_u16x8_shr(wasm_i16x8_add(phi, wasm_u16x8_shr(phi, 8U)), 8U);

        v128_t scaled = wasm_u8x16_narrow_i16x8(plo, phi);
        wasm_v128_store(dst + i, wasm_u8x16_add_sat(vs, scaled));
    }
    gpui_scalar_blend_span_rgba8(dst + i, src + i, count - i);
}

static inline v128_t wasm128_hit_4(
    const float *rx, const float *ry, const float *rw, const float *rh,
    v128_t vpx, v128_t vpy) {
    v128_t x = wasm_v128_load(rx);
    v128_t y = wasm_v128_load(ry);
    v128_t x2 = wasm_f32x4_add(x, wasm_v128_load(rw));
    v128_t y2 = wasm_f32x4_add(y, wasm_v128_load(rh));
    v128_t c1 = wasm_f32x4_ge(vpx, x);
    v128_t c2 = wasm_f32x4_le(vpx, x2);
    v128_t c3 = wasm_f32x4_ge(vpy, y);
    v128_t c4 = wasm_f32x4_le(vpy, y2);
    return wasm_v128_and(wasm_v128_and(c1, c2), wasm_v128_and(c3, c4));
}

static void wasm128_hit_test_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    float px,
    float py,
    uint8_t *GPUI_RESTRICT out_mask) {
    v128_t vpx = wasm_f32x4_splat(px);
    v128_t vpy = wasm_f32x4_splat(py);
    v128_t vones = wasm_i8x16_splat(1);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        v128_t m0 = wasm128_hit_4(rx + i, ry + i, rw + i, rh + i, vpx, vpy);
        v128_t m1 = wasm128_hit_4(rx + i + 4U, ry + i + 4U, rw + i + 4U, rh + i + 4U, vpx, vpy);
        v128_t m2 = wasm128_hit_4(rx + i + 8U, ry + i + 8U, rw + i + 8U, rh + i + 8U, vpx, vpy);
        v128_t m3 = wasm128_hit_4(rx + i + 12U, ry + i + 12U, rw + i + 12U, rh + i + 12U, vpx, vpy);
        v128_t p01 = wasm_i16x8_narrow_i32x4(m0, m1);
        v128_t p23 = wasm_i16x8_narrow_i32x4(m2, m3);
        v128_t bytes = wasm_v128_and(wasm_i8x16_narrow_i16x8(p01, p23), vones);
        wasm_v128_store(out_mask + i, bytes);
    }
    gpui_simd_ops_scalar.hit_test_rects_soa(
        rx + i, ry + i, rw + i, rh + i, count - i, px, py, out_mask + i);
}

static inline v128_t wasm128_isect_4(
    const float *rx, const float *ry, const float *rw, const float *rh,
    v128_t cx0, v128_t cy0, v128_t cx1, v128_t cy1) {
    v128_t x0 = wasm_v128_load(rx);
    v128_t y0 = wasm_v128_load(ry);
    v128_t x1 = wasm_f32x4_add(x0, wasm_v128_load(rw));
    v128_t y1 = wasm_f32x4_add(y0, wasm_v128_load(rh));
    v128_t c1 = wasm_f32x4_lt(x0, cx1);
    v128_t c2 = wasm_f32x4_gt(x1, cx0);
    v128_t c3 = wasm_f32x4_lt(y0, cy1);
    v128_t c4 = wasm_f32x4_gt(y1, cy0);
    return wasm_v128_and(wasm_v128_and(c1, c2), wasm_v128_and(c3, c4));
}

static void wasm128_intersect_rects_soa(
    const float *GPUI_RESTRICT rx,
    const float *GPUI_RESTRICT ry,
    const float *GPUI_RESTRICT rw,
    const float *GPUI_RESTRICT rh,
    size_t count,
    gpui_rect_f_t clip,
    uint8_t *GPUI_RESTRICT out_mask) {
    v128_t cx0 = wasm_f32x4_splat(clip.x);
    v128_t cy0 = wasm_f32x4_splat(clip.y);
    v128_t cx1 = wasm_f32x4_splat(clip.x + clip.w);
    v128_t cy1 = wasm_f32x4_splat(clip.y + clip.h);
    v128_t vones = wasm_i8x16_splat(1);

    size_t i = 0U;
    for (; i + 16U <= count; i += 16U) {
        v128_t m0 = wasm128_isect_4(rx + i, ry + i, rw + i, rh + i, cx0, cy0, cx1, cy1);
        v128_t m1 = wasm128_isect_4(rx + i + 4U, ry + i + 4U, rw + i + 4U, rh + i + 4U, cx0, cy0, cx1, cy1);
        v128_t m2 = wasm128_isect_4(rx + i + 8U, ry + i + 8U, rw + i + 8U, rh + i + 8U, cx0, cy0, cx1, cy1);
        v128_t m3 = wasm128_isect_4(rx + i + 12U, ry + i + 12U, rw + i + 12U, rh + i + 12U, cx0, cy0, cx1, cy1);
        v128_t p01 = wasm_i16x8_narrow_i32x4(m0, m1);
        v128_t p23 = wasm_i16x8_narrow_i32x4(m2, m3);
        v128_t bytes = wasm_v128_and(wasm_i8x16_narrow_i16x8(p01, p23), vones);
        wasm_v128_store(out_mask + i, bytes);
    }
    gpui_simd_ops_scalar.intersect_rects_soa(
        rx + i, ry + i, rw + i, rh + i, count - i, clip, out_mask + i);
}

static void wasm128_transform_points_2d(
    const gpui_mat4_t *mat,
    const float *GPUI_RESTRICT in_x,
    const float *GPUI_RESTRICT in_y,
    float *GPUI_RESTRICT out_x,
    float *GPUI_RESTRICT out_y,
    size_t count) {
    v128_t m0 = wasm_f32x4_splat(mat->m[0]);
    v128_t m4 = wasm_f32x4_splat(mat->m[4]);
    v128_t m12 = wasm_f32x4_splat(mat->m[12]);
    v128_t m1 = wasm_f32x4_splat(mat->m[1]);
    v128_t m5 = wasm_f32x4_splat(mat->m[5]);
    v128_t m13 = wasm_f32x4_splat(mat->m[13]);

    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        v128_t x = wasm_v128_load(in_x + i);
        v128_t y = wasm_v128_load(in_y + i);
        v128_t ox = wasm_f32x4_add(wasm_f32x4_add(wasm_f32x4_mul(m0, x), wasm_f32x4_mul(m4, y)), m12);
        v128_t oy = wasm_f32x4_add(wasm_f32x4_add(wasm_f32x4_mul(m1, x), wasm_f32x4_mul(m5, y)), m13);
        wasm_v128_store(out_x + i, ox);
        wasm_v128_store(out_y + i, oy);
    }
    gpui_simd_ops_scalar.transform_points_2d(mat, in_x + i, in_y + i, out_x + i, out_y + i, count - i);
}

static bool wasm128_validate_utf8(const uint8_t *data, size_t len) {
    if (len == 0U) {
        return true;
    }
    if (data == nullptr) {
        return false;
    }
    size_t i = 0U;
    while (i + 16U <= len) {
        v128_t v = wasm_v128_load(data + i);
        uint32_t mask = (uint32_t)wasm_i8x16_bitmask(v);
        if (mask == 0U) {
            i += 16U;
            continue;
        }
        i += (size_t)__builtin_ctz(mask);
        if (!gpui_scalar_validate_utf8_non_ascii_run(data, len, &i)) {
            return false;
        }
    }
    return gpui_scalar_validate_utf8_from(data, len, i);
}

static inline v128_t wasm_div255_u32x4(v128_t prod) {
    v128_t t = wasm_i32x4_add(prod, wasm_i32x4_splat(128));
    return wasm_u32x4_shr(wasm_i32x4_add(t, wasm_u32x4_shr(t, 8)), 8);
}

int32_t gpui_wasm128_shadow_span_rgba8(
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
    if (x1 - x0 < 4) {
        return x0;
    }
    const uint32_t base_a = color_rgba >> 24U;
    if (base_a == 0U) {
        return x1;
    }
    const bool is_black = ((color_rgba & 0x00FFFFFFU) == 0U);
    const v128_t voffs = wasm_f32x4_make(0.5f, 1.5f, 2.5f, 3.5f);
    const v128_t vcx = wasm_f32x4_splat(cx);
    const v128_t vhx_r = wasm_f32x4_splat(hx_r);
    const v128_t vmy2 = wasm_f32x4_splat(my2);
    const v128_t vrad = wasm_f32x4_splat(rad);
    const v128_t vmy_minus_rad = wasm_f32x4_splat(my - rad);
    const v128_t vblur = wasm_f32x4_splat(blur);
    const v128_t vinv_blur = wasm_f32x4_splat(inv_blur);
    const v128_t vzero = wasm_f32x4_splat(0.0f);
    const v128_t vone = wasm_f32x4_splat(1.0f);
    const v128_t v255f = wasm_f32x4_splat(255.0f);
    const v128_t vbase_a = wasm_i32x4_splat((int32_t)base_a);
    const v128_t v255_16 = wasm_i16x8_splat(255);
    const v128_t v128_16 = wasm_i16x8_splat(128);
    const v128_t vr_c = wasm_i32x4_splat((int32_t)(color_rgba & 0xFFU));
    const v128_t vg_c = wasm_i32x4_splat((int32_t)((color_rgba >> 8U) & 0xFFU));
    const v128_t vb_c = wasm_i32x4_splat((int32_t)((color_rgba >> 16U) & 0xFFU));

    int32_t x = x0;
    for (; x + 4 <= x1; x += 4) {
        v128_t vpx = wasm_f32x4_add(wasm_f32x4_splat((float)x), voffs);
        v128_t vqx = wasm_f32x4_sub(wasm_f32x4_abs(wasm_f32x4_sub(vpx, vcx)), vhx_r);

        v128_t vd;
        if (qy <= 0.0f) {
            vd = wasm_f32x4_sub(vqx, vrad);
        } else {
            v128_t pos_m = wasm_f32x4_gt(vqx, vzero);
            if (!wasm_v128_any_true(pos_m)) {
                vd = vmy_minus_rad;
            } else {
                v128_t vd2 = wasm_f32x4_add(wasm_f32x4_mul(vqx, vqx), vmy2);
                v128_t vd_pos = wasm_f32x4_sub(wasm_f32x4_sqrt(vd2), vrad);
                vd = wasm_v128_bitselect(vd_pos, vmy_minus_rad, pos_m);
            }
        }

        v128_t act_m = wasm_f32x4_lt(vd, vblur);
        if (!wasm_v128_any_true(act_m)) {
            continue;
        }
        v128_t vdp = wasm_f32x4_pmax(vzero, vd);
        v128_t vt = wasm_f32x4_sub(vone, wasm_f32x4_mul(vdp, vinv_blur));
        v128_t vtt = wasm_f32x4_mul(wasm_f32x4_mul(vt, vt), v255f);
        v128_t vcov = wasm_v128_and(wasm_u32x4_trunc_sat_f32x4(vtt), act_m);
        v128_t vsa = wasm_div255_u32x4(wasm_i32x4_mul(vbase_a, vcov));
        if (!wasm_v128_any_true(vsa)) {
            continue;
        }

        v128_t vsrc;
        if (is_black) {
            vsrc = wasm_i32x4_shl(vsa, 24);
        } else {
            v128_t vr = wasm_div255_u32x4(wasm_i32x4_mul(vr_c, vsa));
            v128_t vg = wasm_div255_u32x4(wasm_i32x4_mul(vg_c, vsa));
            v128_t vb = wasm_div255_u32x4(wasm_i32x4_mul(vb_c, vsa));
            vsrc = wasm_v128_or(
                wasm_v128_or(vr, wasm_i32x4_shl(vg, 8)),
                wasm_v128_or(wasm_i32x4_shl(vb, 16), wasm_i32x4_shl(vsa, 24)));
        }

        v128_t vd_px = wasm_v128_load(row + (x - x0));
        v128_t s_lo = wasm_u16x8_extend_low_u8x16(vsrc);
        v128_t s_hi = wasm_u16x8_extend_high_u8x16(vsrc);
        v128_t inv_lo = wasm_i16x8_sub(v255_16, wasm_i8x16_shuffle(s_lo, s_lo, 6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15));
        v128_t inv_hi = wasm_i16x8_sub(v255_16, wasm_i8x16_shuffle(s_hi, s_hi, 6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15));
        v128_t d_lo = wasm_u16x8_extend_low_u8x16(vd_px);
        v128_t d_hi = wasm_u16x8_extend_high_u8x16(vd_px);
        d_lo = wasm_i16x8_add(wasm_i16x8_mul(d_lo, inv_lo), v128_16);
        d_lo = wasm_u16x8_shr(wasm_i16x8_add(d_lo, wasm_u16x8_shr(d_lo, 8)), 8);
        d_hi = wasm_i16x8_add(wasm_i16x8_mul(d_hi, inv_hi), v128_16);
        d_hi = wasm_u16x8_shr(wasm_i16x8_add(d_hi, wasm_u16x8_shr(d_hi, 8)), 8);
        v128_t out = wasm_u8x16_add_sat(vsrc, wasm_u8x16_narrow_i16x8(d_lo, d_hi));
        wasm_v128_store(row + (x - x0), out);
    }
    return x;
}

GPUI_INLINE uint32_t wasm_div255_u32(uint32_t x) {
    uint32_t t = x + 128U;
    return (t + (t >> 8U)) >> 8U;
}

GPUI_INLINE uint32_t wasm_blend_sprite_tail_px(uint32_t dst, uint32_t color, uint32_t eff_a) {
    if (eff_a == 0U) { return dst; }
    if (eff_a == 255U) { return (color & 0x00FFFFFFU) | 0xFF000000U; }
    uint32_t inv_a = 255U - eff_a;
    uint32_t r = wasm_div255_u32((color & 0xFFU) * eff_a) + wasm_div255_u32((dst & 0xFFU) * inv_a);
    uint32_t g = wasm_div255_u32(((color >> 8U) & 0xFFU) * eff_a) + wasm_div255_u32(((dst >> 8U) & 0xFFU) * inv_a);
    uint32_t b = wasm_div255_u32(((color >> 16U) & 0xFFU) * eff_a) + wasm_div255_u32(((dst >> 16U) & 0xFFU) * inv_a);
    uint32_t a = eff_a + wasm_div255_u32(((dst >> 24U) & 0xFFU) * inv_a);
    if (r > 255U) { r = 255U; }
    if (g > 255U) { g = 255U; }
    if (b > 255U) { b = 255U; }
    if (a > 255U) { a = 255U; }
    return r | (g << 8U) | (b << 16U) | (a << 24U);
}

/* OPT-13: 4-wide WebAssembly SIMD128 monochrome glyph blitter (bit-exact div255 + empty-quad skip) */
void gpui_wasm128_blit_mono_sprite_rgba8(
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
    const int16_t sr = (int16_t)(color & 0xFFU);
    const int16_t sg = (int16_t)((color >> 8U) & 0xFFU);
    const int16_t sb = (int16_t)((color >> 16U) & 0xFFU);
    const v128_t vcol16 = wasm_i16x8_make(sr, sg, sb, 255, sr, sg, sb, 255);
    const v128_t v128 = wasm_i16x8_splat(128);
    const v128_t v255 = wasm_i16x8_splat(255);
    const v128_t vsa16 = wasm_i16x8_splat((int16_t)sa);

    for (size_t y = 0U; y < rows; ++y) {
        size_t x = 0U;
        for (; x + 4U <= span_len; x += 4U) {
            uint32_t c4 = (uint32_t)src_row[x] | ((uint32_t)src_row[x + 1U] << 8U) |
                          ((uint32_t)src_row[x + 2U] << 16U) | ((uint32_t)src_row[x + 3U] << 24U);
            if (c4 == 0U) {
                continue;
            }
            v128_t veff = wasm_u16x8_extend_low_u8x16(wasm_i32x4_make((int32_t)c4, 0, 0, 0));
            if (sa != 255U) {
                veff = wasm_i16x8_add(wasm_i16x8_mul(veff, vsa16), v128);
                veff = wasm_u16x8_shr(wasm_i16x8_add(veff, wasm_u16x8_shr(veff, 8)), 8);
                if (!wasm_v128_any_true(veff)) {
                    continue;
                }
            }
            v128_t va_lo = wasm_i8x16_shuffle(veff, veff, 0, 1, 0, 1, 0, 1, 0, 1, 2, 3, 2, 3, 2, 3, 2, 3);
            v128_t va_hi = wasm_i8x16_shuffle(veff, veff, 4, 5, 4, 5, 4, 5, 4, 5, 6, 7, 6, 7, 6, 7, 6, 7);
            v128_t vd8 = wasm_v128_load(dst_row + x);
            v128_t d_lo = wasm_u16x8_extend_low_u8x16(vd8);
            v128_t d_hi = wasm_u16x8_extend_high_u8x16(vd8);

            v128_t ts_lo = wasm_i16x8_add(wasm_i16x8_mul(vcol16, va_lo), v128);
            v128_t sp_lo = wasm_u16x8_shr(wasm_i16x8_add(ts_lo, wasm_u16x8_shr(ts_lo, 8)), 8);
            v128_t td_lo = wasm_i16x8_add(wasm_i16x8_mul(d_lo, wasm_i16x8_sub(v255, va_lo)), v128);
            v128_t ds_lo = wasm_u16x8_shr(wasm_i16x8_add(td_lo, wasm_u16x8_shr(td_lo, 8)), 8);

            v128_t ts_hi = wasm_i16x8_add(wasm_i16x8_mul(vcol16, va_hi), v128);
            v128_t sp_hi = wasm_u16x8_shr(wasm_i16x8_add(ts_hi, wasm_u16x8_shr(ts_hi, 8)), 8);
            v128_t td_hi = wasm_i16x8_add(wasm_i16x8_mul(d_hi, wasm_i16x8_sub(v255, va_hi)), v128);
            v128_t ds_hi = wasm_u16x8_shr(wasm_i16x8_add(td_hi, wasm_u16x8_shr(td_hi, 8)), 8);

            v128_t out8 = wasm_u8x16_narrow_i16x8(wasm_i16x8_add(sp_lo, ds_lo), wasm_i16x8_add(sp_hi, ds_hi));
            wasm_v128_store(dst_row + x, out8);
        }
        for (; x < span_len; ++x) {
            uint8_t cov = src_row[x];
            if (cov == 0U) { continue; }
            uint32_t eff_a = (sa == 255U) ? (uint32_t)cov : wasm_div255_u32(sa * (uint32_t)cov);
            if (eff_a != 0U) {
                dst_row[x] = wasm_blend_sprite_tail_px(dst_row[x], color, eff_a);
            }
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
            src_row += atlas_stride;
        }
    }
}

/* OPT-14: 2D WebAssembly SIMD128 solid-rect overwrite & premultiplied OVER blitter */
void gpui_wasm128_fill_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const v128_t vsrc = wasm_i32x4_splat((int32_t)color);
    const size_t full_end = width & ~(size_t)3U;

    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < full_end; x += 4U) {
            wasm_v128_store(dst_row + x, vsrc);
        }
        for (size_t x = full_end; x < width; ++x) {
            dst_row[x] = color;
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

void gpui_wasm128_blend_solid_rect_rgba8(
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
        gpui_wasm128_fill_rect_rgba8(dst_row, fb_stride, width, rows, src_premul_rgba);
        return;
    }

    const uint16_t inv_a = (uint16_t)(255U - sa);
    const v128_t vsrc = wasm_i32x4_splat((int32_t)src_premul_rgba);
    const v128_t vinv = wasm_i16x8_splat((int16_t)inv_a);
    const v128_t vround = wasm_i16x8_splat(128);
    const size_t full_end = width & ~(size_t)3U;
    const size_t rem = width - full_end;

    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < full_end; x += 4U) {
            v128_t vd = wasm_v128_load(dst_row + x);
            v128_t lo = wasm_u16x8_extend_low_u8x16(vd);
            v128_t hi = wasm_u16x8_extend_high_u8x16(vd);
            v128_t plo = wasm_i16x8_add(wasm_i16x8_mul(lo, vinv), vround);
            plo = wasm_u16x8_shr(wasm_i16x8_add(plo, wasm_u16x8_shr(plo, 8U)), 8U);
            v128_t phi = wasm_i16x8_add(wasm_i16x8_mul(hi, vinv), vround);
            phi = wasm_u16x8_shr(wasm_i16x8_add(phi, wasm_u16x8_shr(phi, 8U)), 8U);
            v128_t out = wasm_u8x16_add_sat(vsrc, wasm_u8x16_narrow_i16x8(plo, phi));
            wasm_v128_store(dst_row + x, out);
        }
        if (rem > 0U) {
            gpui_scalar_blend_solid_rgba8(dst_row + full_end, src_premul_rgba, rem);
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

void gpui_wasm128_blend_row_repeat_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint32_t *GPUI_RESTRICT src_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    const v128_t vzero = wasm_i32x4_splat(0);
    const v128_t v255 = wasm_i16x8_splat(255);
    const v128_t vround = wasm_i16x8_splat(128);
    const size_t full_end = width & ~(size_t)3U;
    for (size_t x = 0U; x < full_end; x += 4U) {
        const v128_t vsrc = wasm_v128_load(src_row + x);
        const v128_t nz_mask = wasm_i32x4_gt(wasm_u32x4_shr(vsrc, 24U), vzero);
        if (!wasm_v128_any_true(nz_mask)) {
            continue;
        }
        const v128_t vsrc_clean = wasm_v128_and(vsrc, nz_mask);
        const v128_t s_lo = wasm_u16x8_extend_low_u8x16(vsrc_clean);
        const v128_t s_hi = wasm_u16x8_extend_high_u8x16(vsrc_clean);
        const v128_t a_lo = wasm_i8x16_shuffle(s_lo, s_lo, 6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15);
        const v128_t a_hi = wasm_i8x16_shuffle(s_hi, s_hi, 6, 7, 6, 7, 6, 7, 6, 7, 14, 15, 14, 15, 14, 15, 14, 15);
        const v128_t inv_lo = wasm_i16x8_sub(v255, a_lo);
        const v128_t inv_hi = wasm_i16x8_sub(v255, a_hi);
        uint32_t *col_dst = dst_row + x;
        for (size_t y = 0U; y < rows; ++y) {
            v128_t vd = wasm_v128_load(col_dst);
            v128_t lo = wasm_u16x8_extend_low_u8x16(vd);
            v128_t hi = wasm_u16x8_extend_high_u8x16(vd);
            v128_t plo = wasm_i16x8_add(wasm_i16x8_mul(lo, inv_lo), vround);
            plo = wasm_u16x8_shr(wasm_i16x8_add(plo, wasm_u16x8_shr(plo, 8U)), 8U);
            v128_t phi = wasm_i16x8_add(wasm_i16x8_mul(hi, inv_hi), vround);
            phi = wasm_u16x8_shr(wasm_i16x8_add(phi, wasm_u16x8_shr(phi, 8U)), 8U);
            v128_t out = wasm_u8x16_add_sat(vsrc_clean, wasm_u8x16_narrow_i16x8(plo, phi));
            wasm_v128_store(col_dst, out);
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

void gpui_wasm128_blend_black_alpha_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst,
    const uint8_t *GPUI_RESTRICT sa,
    size_t count) {
    if (count == 0U) {
        return;
    }
    const v128_t v255_16 = wasm_i16x8_splat(255);
    const v128_t vround = wasm_i16x8_splat(128);
    size_t i = 0U;
    for (; i + 4U <= count; i += 4U) {
        uint32_t sa32 = 0U;
        __builtin_memcpy(&sa32, sa + i, sizeof(sa32));
        if (sa32 == 0U) {
            continue;
        }
        v128_t sa_u8 = wasm_i32x4_make((int32_t)sa32, 0, 0, 0);
        v128_t sa_u16 = wasm_u16x8_extend_low_u8x16(sa_u8);
        v128_t sa_u32 = wasm_u32x4_extend_low_u16x8(sa_u16);
        v128_t vsrc = wasm_i32x4_shl(sa_u32, 24U);
        v128_t inv16 = wasm_i16x8_sub(v255_16, sa_u16);
        v128_t inv_lo = wasm_i8x16_shuffle(inv16, inv16, 0, 1, 0, 1, 0, 1, 0, 1, 2, 3, 2, 3, 2, 3, 2, 3);
        v128_t inv_hi = wasm_i8x16_shuffle(inv16, inv16, 4, 5, 4, 5, 4, 5, 4, 5, 6, 7, 6, 7, 6, 7, 6, 7);
        v128_t vd = wasm_v128_load(dst + i);
        v128_t lo = wasm_u16x8_extend_low_u8x16(vd);
        v128_t hi = wasm_u16x8_extend_high_u8x16(vd);
        v128_t plo = wasm_i16x8_add(wasm_i16x8_mul(lo, inv_lo), vround);
        plo = wasm_u16x8_shr(wasm_i16x8_add(plo, wasm_u16x8_shr(plo, 8U)), 8U);
        v128_t phi = wasm_i16x8_add(wasm_i16x8_mul(hi, inv_hi), vround);
        phi = wasm_u16x8_shr(wasm_i16x8_add(phi, wasm_u16x8_shr(phi, 8U)), 8U);
        v128_t out = wasm_u8x16_add_sat(vsrc, wasm_u8x16_narrow_i16x8(plo, phi));
        wasm_v128_store(dst + i, out);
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

const gpui_simd_ops_t gpui_simd_ops_wasm128 = {
    .level = GPUI_SIMD_LEVEL_WASM128,
    .name = "WebAssembly SIMD128 (128-bit)",
    .blend_solid_rgba8 = wasm128_blend_solid_rgba8,
    .blend_span_rgba8 = wasm128_blend_span_rgba8,
    .hit_test_rects_soa = wasm128_hit_test_rects_soa,
    .intersect_rects_soa = wasm128_intersect_rects_soa,
    .transform_points_2d = wasm128_transform_points_2d,
    .validate_utf8 = wasm128_validate_utf8,
};
#endif /* __wasm_simd128__ */
