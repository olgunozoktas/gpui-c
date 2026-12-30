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

        v128_t vd_px = wasm_v128_load(row + x);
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
        wasm_v128_store(row + x, out);
    }
    return x;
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
