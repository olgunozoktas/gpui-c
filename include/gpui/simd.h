#ifndef GPUI_SIMD_H
#define GPUI_SIMD_H

#include "gpui/config.h"

GPUI_EXTERN_C_BEGIN

typedef enum gpui_simd_isa : uint32_t {
    GPUI_SIMD_SCALAR  = 0U,
    GPUI_SIMD_SSE2    = 1U << 0U,
    GPUI_SIMD_SSE42   = 1U << 1U,
    GPUI_SIMD_AVX2    = 1U << 2U,
    GPUI_SIMD_FMA     = 1U << 3U,
    GPUI_SIMD_AVX512F = 1U << 4U,
    GPUI_SIMD_NEON    = 1U << 5U,
    GPUI_SIMD_WASM128 = 1U << 6U
} gpui_simd_isa_t;

typedef enum gpui_simd_level : uint32_t {
    GPUI_SIMD_LEVEL_SCALAR  = 0U,
    GPUI_SIMD_LEVEL_SSE42   = 1U,
    GPUI_SIMD_LEVEL_AVX2    = 2U,
    GPUI_SIMD_LEVEL_AVX512  = 3U,
    GPUI_SIMD_LEVEL_NEON    = 4U,
    GPUI_SIMD_LEVEL_WASM128 = 5U
} gpui_simd_level_t;

typedef struct gpui_rect_f {
    float x;
    float y;
    float w;
    float h;
} gpui_rect_f_t;

typedef struct gpui_mat4 {
    float m[16]; /* Column-major 4x4 matrix */
} gpui_mat4_t;

typedef struct gpui_vec2 {
    float x;
    float y;
} gpui_vec2_t;

typedef struct gpui_simd_ops {
    gpui_simd_level_t level;
    const char *name;

    /* Premultiplied RGBA8 alpha blend: dst[i] = src_rgba OVER dst[i] for count pixels */
    void (*blend_solid_rgba8)(uint32_t *GPUI_RESTRICT dst, uint32_t src_premul_rgba, size_t count);

    /* Premultiplied RGBA8 buffer blend: dst[i] = src[i] OVER dst[i] */
    void (*blend_span_rgba8)(uint32_t *GPUI_RESTRICT dst, const uint32_t *GPUI_RESTRICT src, size_t count);

    /* Batch AABB hit test: out_mask[i] = 1 iff point (px, py) lies inside SoA rect [i] */
    void (*hit_test_rects_soa)(
        const float *GPUI_RESTRICT rx,
        const float *GPUI_RESTRICT ry,
        const float *GPUI_RESTRICT rw,
        const float *GPUI_RESTRICT rh,
        size_t count,
        float px,
        float py,
        uint8_t *GPUI_RESTRICT out_mask);

    /* Batch rect intersection against clip rect: out_mask[i] = 1 iff rects[i] intersects clip */
    void (*intersect_rects_soa)(
        const float *GPUI_RESTRICT rx,
        const float *GPUI_RESTRICT ry,
        const float *GPUI_RESTRICT rw,
        const float *GPUI_RESTRICT rh,
        size_t count,
        gpui_rect_f_t clip,
        uint8_t *GPUI_RESTRICT out_mask);

    /* Batch 2D affine/projective point transform by 4x4 matrix */
    void (*transform_points_2d)(
        const gpui_mat4_t *mat,
        const float *GPUI_RESTRICT in_x,
        const float *GPUI_RESTRICT in_y,
        float *GPUI_RESTRICT out_x,
        float *GPUI_RESTRICT out_y,
        size_t count);

    /* Fast UTF-8 validation (RFC 3629 strict: rejects surrogates, overlongs, >U+10FFFF) */
    bool (*validate_utf8)(const uint8_t *data, size_t len);
} gpui_simd_ops_t;

/* Runtime CPU detection (CPUID + XGETBV OSXSAVE check) */
GPUI_API uint32_t gpui_simd_detect_features(void);
GPUI_API const gpui_simd_ops_t *gpui_simd_get(void);
GPUI_API const gpui_simd_ops_t *gpui_simd_get_for_level(gpui_simd_level_t level);
GPUI_API bool gpui_simd_level_supported(gpui_simd_level_t level);

/* Convenience scalar color helpers (RGBA8: R=bits 0..7, G=8..15, B=16..23, A=24..31) */
GPUI_INLINE uint32_t gpui_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8U) | ((uint32_t)b << 16U) | ((uint32_t)a << 24U);
}

GPUI_INLINE uint32_t gpui_rgba8_premultiply(uint32_t rgba) {
    uint32_t a = (rgba >> 24U) & 0xFFU;
    if (a == 255U) {
        return rgba;
    }
    if (a == 0U) {
        return 0U;
    }
    uint32_t r = ((rgba & 0xFFU) * a + 127U) / 255U;
    uint32_t g = (((rgba >> 8U) & 0xFFU) * a + 127U) / 255U;
    uint32_t b = (((rgba >> 16U) & 0xFFU) * a + 127U) / 255U;
    return r | (g << 8U) | (b << 16U) | (a << 24U);
}

GPUI_EXTERN_C_END

#endif /* GPUI_SIMD_H */
