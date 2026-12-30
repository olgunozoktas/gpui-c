#ifndef GPUI_SIMD_INTERNAL_H
#define GPUI_SIMD_INTERNAL_H

#include "gpui/simd.h"

extern const gpui_simd_ops_t gpui_simd_ops_scalar;

#if defined(__x86_64__) || defined(_M_X64)
extern const gpui_simd_ops_t gpui_simd_ops_sse42;
extern const gpui_simd_ops_t gpui_simd_ops_avx2;
extern const gpui_simd_ops_t gpui_simd_ops_avx512;
#elif defined(__aarch64__) || defined(_M_ARM64)
extern const gpui_simd_ops_t gpui_simd_ops_neon;
#elif defined(__wasm_simd128__)
extern const gpui_simd_ops_t gpui_simd_ops_wasm128;
#endif

/* Shared scalar helpers for SIMD tail loops */
void gpui_scalar_blend_solid_rgba8(uint32_t *GPUI_RESTRICT dst, uint32_t src_premul_rgba, size_t count);
void gpui_scalar_blend_span_rgba8(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count);
bool gpui_scalar_validate_utf8_from(const uint8_t *data, size_t len, size_t start_idx);
/* Validates contiguous non-ASCII codepoints starting at *io_idx until ASCII or end, allowing SIMD resume */
bool gpui_scalar_validate_utf8_non_ascii_run(const uint8_t *data, size_t len, size_t *io_idx);

/* OPT-12 / OPT-19B: Internal bit-exact vectorized SDF shadow & rounded-quad span rasterizers.
 * `dst` points directly to pixel `x0` (writes `dst[0 .. (x1 - x0 - 1)]`). */
#if defined(__x86_64__) || defined(_M_X64)
void gpui_avx512_shadow_span_rgba8(
    uint32_t *GPUI_RESTRICT dst,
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
    float inv_blur);
void gpui_avx512_quad_span_rgba8(
    uint32_t *GPUI_RESTRICT dst,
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
    float bw);
int32_t gpui_avx2_shadow_span_rgba8(
    uint32_t *GPUI_RESTRICT dst,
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
    float inv_blur);
/* OPT-13: Bit-exact vectorized 2D monochrome glyph sprite blitters */
void gpui_avx512_blit_mono_sprite_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT src_row,
    size_t atlas_stride,
    size_t span_len,
    size_t rows,
    uint32_t color);
void gpui_avx2_blit_mono_sprite_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT src_row,
    size_t atlas_stride,
    size_t span_len,
    size_t rows,
    uint32_t color);
/* OPT-14: Bit-exact vectorized 2D solid-rect blitters & tile-fill kernels */
void gpui_avx512_fill_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color);
void gpui_avx512_blend_solid_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t src_premul_rgba);
void gpui_avx2_fill_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color);
void gpui_avx2_blend_solid_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t src_premul_rgba);
/* OPT-15: 2D vertical repeat of a 1D premultiplied RGBA8 scanline (hoisted alpha unpack) */
void gpui_avx512_blend_row_repeat_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint32_t *GPUI_RESTRICT src_row,
    size_t width,
    size_t rows);
void gpui_avx2_blend_row_repeat_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint32_t *GPUI_RESTRICT src_row,
    size_t width,
    size_t rows);
/* OPT-17 / OPT-20: Single authoritative 256-entry PMULHRSW scale table (defined in simd_avx512.c). */
extern const int16_t gpui_pmulhrsw_scale[256];

/* OPT-16 / OPT-20: Fast L1-hot black-shadow uint8 alpha span & precomputed-scale 2D LUT corner-band blitters */
typedef struct gpui_quad_lut_band_args {
    uint32_t *GPUI_RESTRICT fb;
    size_t fb_stride;
    int32_t rx0;
    int32_t rx1;
    int32_t by0;
    int32_t by1;
    int32_t anchor_y;
    bool is_top;
    int32_t L;
    int32_t R;
    int32_t ext;
    size_t lut_stride;
    const uint8_t *GPUI_RESTRICT solid_end;
    const uint8_t *GPUI_RESTRICT arc_end;
    const uint32_t *GPUI_RESTRICT flat_col;
    const uint32_t *GPUI_RESTRICT left_lut;
    const uint32_t *GPUI_RESTRICT right_lut;
    const int16_t *GPUI_RESTRICT left_scale;
    const int16_t *GPUI_RESTRICT right_scale;
} gpui_quad_lut_band_args_t;

/* Canonical encoding invariant for left_packed / right_packed:
 *   entry == 0U  iff  sa == 0U;
 *   entry == ((uint32_t)sa << 24U) | (uint32_t)(uint16_t)gpui_pmulhrsw_scale[255U - sa]  when sa in [1..255]. */
typedef struct gpui_shadow_lut_band_args {
    uint32_t *GPUI_RESTRICT fb;
    size_t fb_stride;
    int32_t rx0;
    int32_t rx1;
    int32_t by0;
    int32_t by1;
    int32_t anchor_y;
    bool is_top;
    int32_t L;
    int32_t R;
    int32_t ext;
    size_t lut_stride;
    const uint8_t *GPUI_RESTRICT full_end;
    const uint8_t *GPUI_RESTRICT nz_end;
    const uint32_t *GPUI_RESTRICT flat_col;
    const uint32_t *GPUI_RESTRICT left_packed;
    const uint32_t *GPUI_RESTRICT right_packed;
} gpui_shadow_lut_band_args_t;

void gpui_avx512_blend_black_alpha_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst,
    const uint8_t *GPUI_RESTRICT sa,
    size_t count);
void gpui_avx512_blend_quad_lut_band_rgba8(const gpui_quad_lut_band_args_t *args);
void gpui_avx512_blend_shadow_black_lut_band_rgba8(const gpui_shadow_lut_band_args_t *args);
void gpui_avx2_blend_black_alpha_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst,
    const uint8_t *GPUI_RESTRICT sa,
    size_t count);
void gpui_avx512_blend_black_row_repeat_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT sa_row,
    size_t width,
    size_t rows);
void gpui_avx2_blend_black_row_repeat_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT sa_row,
    size_t width,
    size_t rows);
#elif defined(__wasm_simd128__)
int32_t gpui_wasm128_shadow_span_rgba8(
    uint32_t *GPUI_RESTRICT dst,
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
    float inv_blur);
void gpui_wasm128_blit_mono_sprite_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint8_t *GPUI_RESTRICT src_row,
    size_t atlas_stride,
    size_t span_len,
    size_t rows,
    uint32_t color);
void gpui_wasm128_fill_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color);
void gpui_wasm128_blend_solid_rect_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t src_premul_rgba);
void gpui_wasm128_blend_row_repeat_rgba8(
    uint32_t *GPUI_RESTRICT dst_row,
    size_t fb_stride,
    const uint32_t *GPUI_RESTRICT src_row,
    size_t width,
    size_t rows);
void gpui_wasm128_blend_black_alpha_u8_rgba8(
    uint32_t *GPUI_RESTRICT dst,
    const uint8_t *GPUI_RESTRICT sa,
    size_t count);
#endif

#endif /* GPUI_SIMD_INTERNAL_H */
