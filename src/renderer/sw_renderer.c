#include "gpui/renderer.h"
#include "gpui/collections.h"
#include "gpui/scheduler.h"
#include "gpui/simd.h"
#include "simd/simd_internal.h"

#if defined(__wasm_simd128__)
#  include <wasm_simd128.h>
#endif
#include <math.h>
#include <stdio.h>
#include <string.h>

#if !defined(__wasm__) && !defined(GPUI_WEB_BUILD) && !defined(GPUI_WEB) && !defined(_WIN32)
#  define GPUI_SW_PARALLEL 1
#  include <pthread.h>
#  include <stdatomic.h>
#  include <unistd.h>
#else
#  define GPUI_SW_PARALLEL 0
#endif

#if GPUI_HAS_LIBPNG
#  include <png.h>
#endif

#define TILE_SIZE 64U
#define MAX_RENDERER_DIM 32768U
static_assert(MAX_RENDERER_DIM < UINT16_MAX,
              "pixel box coordinates must fit in uint16_t strictly below UINT16_MAX sentinel");
#define MAX_SW_WORKERS 3U /* + calling thread = up to 4 concurrent tile-row rasterizers */
#define CORNER_LUT_MAX_E 48U
#define CORNER_LUT_SLOTS 4U

typedef enum gpu_device_state : uint8_t {
    DEV_HEALTHY = 0U,
    DEV_LOST = 1U,
    DEV_RECOVERING = 2U
} gpu_device_state_t;

/* OPT-16 / OPT-20: Per-worker Quarter-Corner LUT cache (zero steady-state allocs, zero locks, L1-hot) */
typedef struct sw_quad_corner_lut {
    bool valid;
    uint32_t bg_rgba;
    uint32_t border_rgba;
    float rad;
    float bw;
    uint32_t bg_premul;
    uint32_t border_premul;
    uint8_t extent;
    uint8_t mid_solid_end;
    uint8_t mid_arc_end;
    uint8_t solid_end[CORNER_LUT_MAX_E];
    uint8_t arc_end[CORNER_LUT_MAX_E];
    uint32_t flat_col[CORNER_LUT_MAX_E];
    uint32_t mid_left[CORNER_LUT_MAX_E];
    uint32_t right[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
    uint32_t left[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
#if defined(__x86_64__) || defined(_M_X64)
    int16_t scale_right[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
    int16_t scale_left[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
#endif
} sw_quad_corner_lut_t;

typedef struct sw_shadow_corner_lut {
    bool valid;
    bool is_black;
    bool is_packed;
    uint32_t color_rgba;
    uint32_t full_premul;
    float rad;
    float blur;
    uint8_t extent;
    uint8_t mid_full_end;
    uint8_t mid_nz_end;
    uint8_t full_end[CORNER_LUT_MAX_E];
    uint8_t nz_end[CORNER_LUT_MAX_E];
    uint32_t flat_col[CORNER_LUT_MAX_E];
    uint32_t mid_left[CORNER_LUT_MAX_E];
    uint8_t mid_black_left[CORNER_LUT_MAX_E];
    uint8_t mid_black_right[CORNER_LUT_MAX_E];
    union {
        struct {
            uint8_t right[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
            uint8_t left[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
        } black;
        struct {
            uint32_t right[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
            uint32_t left[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
        } black_packed;
        struct {
            uint32_t right[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
            uint32_t left[CORNER_LUT_MAX_E * CORNER_LUT_MAX_E];
        } rgba;
    } data;
} sw_shadow_corner_lut_t;

typedef struct sw_corner_cache {
#if !defined(__wasm__)
    alignas(64) uint32_t tile_buf[TILE_SIZE * TILE_SIZE];
#endif
    alignas(64) sw_quad_corner_lut_t quads[CORNER_LUT_SLOTS];
    sw_shadow_corner_lut_t shadows[CORNER_LUT_SLOTS];
    uint32_t quad_next;
    uint32_t shadow_next;
} sw_corner_cache_t;

typedef struct sw_target {
    uint32_t *fb;
    size_t    stride;
    int32_t   off_x;
    int32_t   off_y;
} sw_target_t;

#if GPUI_SW_PARALLEL
typedef struct sw_worker_stats {
    alignas(64) uint32_t drawn;
    uint32_t skipped;
    uint64_t pixels_shaded;
} sw_worker_stats_t;

typedef struct sw_worker_arg {
    struct gpui_renderer *r;
    uint32_t slot;
} sw_worker_arg_t;
#endif

struct gpui_renderer {
    uint32_t width;
    uint32_t height;
    uint32_t tiles_x;
    uint32_t tiles_y;
    uint32_t *framebuffer; /* Premultiplied RGBA8, 64-byte aligned */
    size_t fb_bytes;

    /* Reusable zero-steady-alloc CSR tile-binning buffers (P0 optimization: O(T + C) vs O(T * C)) */
    uint32_t *tile_counts;
    uint32_t *tile_offsets;
    uint32_t *tile_write;
    uint32_t *tile_cmds;
    uint16_t *cmd_ranges; /* OPT-20: 4 x uint16_t {ix0, iy0, ix1, iy1} clipped pixel box cached from Pass 1 */
    size_t tile_grid_cap;
    size_t tile_cmds_cap;
    size_t cmd_ranges_cap;
    sw_corner_cache_t *corner_caches; /* OPT-16: per-worker Quarter-Corner LUT caches */
    uint32_t corner_cache_count;

    gpu_device_state_t device_state;
    gpui_backend_kind_t active_backend;
    gpui_render_stats_t stats;
    gpui_allocator_t backing;

#if GPUI_SW_PARALLEL
    pthread_t workers[MAX_SW_WORKERS];
    sw_worker_arg_t worker_args[MAX_SW_WORKERS];
    uint32_t worker_count;
    bool pool_ready;
    bool pool_stop;
    pthread_mutex_t pool_mu;
    pthread_cond_t pool_cv_work;
    pthread_cond_t pool_cv_done;
    uint64_t job_gen;
    uint32_t workers_active;
    uint32_t workers_finished;
    alignas(64) atomic_uint next_tile_row;
    const gpui_scene_t *cur_scene;
    const gpui_simd_ops_t *cur_simd;
    uint32_t cur_clear_premul;
    const uint8_t *cur_atlas;
    uint32_t cur_atlas_w;
    uint32_t cur_atlas_h;
    bool cur_has_opaque_cover;
    bool cur_has_large_quad;
    sw_worker_stats_t slot_stats[MAX_SW_WORKERS + 1U];
#endif
};

static GPUI_NOINLINE int32_t clamp_f_to_i32_slow(float v, int32_t lo, int32_t hi, bool use_ceil) {
    int32_t iv = use_ceil ? (int32_t)ceilf(v) : (int32_t)floorf(v);
    if (iv < lo) { return lo; }
    if (iv > hi) { return hi; }
    return iv;
}

/* OPT-17: Zero-PLT bit-exact IEEE-754 float-to-int clamping for bounded tile/screen ranges.
 * All screen/tile bounds satisfy -16777216 <= lo <= hi <= 16777216 (2^24), where every
 * int32_t is exactly representable in float32, eliminating 65 libm floorf/ceilf PLT calls
 * and keeping hot rasterizer loops completely free of XMM-clobbering PLT calls. */
GPUI_INLINE int32_t clamp_f_to_i32(float v, int32_t lo, int32_t hi, bool use_ceil) {
    if (!(v > (float)lo)) { /* Also handles NaN and -Inf */
        return lo;
    }
    if (v >= (float)hi) {
        return hi;
    }
    if (GPUI_LIKELY(lo >= -16777216 && hi <= 16777216)) {
        int32_t iv = (int32_t)v;
        if (use_ceil) {
            if ((float)iv < v) { iv += 1; }
        } else {
            if ((float)iv > v) { iv -= 1; }
        }
        if (iv < lo) { return lo; }
        if (iv > hi) { return hi; }
        return iv;
    }
    return clamp_f_to_i32_slow(v, lo, hi, use_ceil);
}

static GPUI_NOINLINE bool is_exact_int_f32_slow(float v) {
    return GPUI_ISFINITE(v) && (v == floorf(v));
}

GPUI_INLINE bool is_exact_int_f32(float v) {
    if (GPUI_UNLIKELY(!(fabsf(v) < 8388608.0f))) {
        return is_exact_int_f32_slow(v);
    }
    return v == (float)(int32_t)v;
}

static GPUI_NOINLINE int32_t fast_ceil_pos_i32_slow(float v) {
    if (!GPUI_ISFINITE(v) || v >= 2147483520.0f) { return INT32_MAX; }
    return (int32_t)ceilf(v);
}

GPUI_INLINE int32_t fast_ceil_pos_i32(float v) {
    if (!(v > 0.0f)) {
        return 0;
    }
    if (GPUI_LIKELY(v < 8388608.0f)) {
        int32_t iv = (int32_t)v;
        return ((float)iv < v) ? (iv + 1) : iv;
    }
    return fast_ceil_pos_i32_slow(v);
}

static GPUI_NOINLINE int32_t fast_lround_f32_slow(float v) {
    if (isnan(v)) { return 0; }
    if (v >= 2147483520.0f) { return INT32_MAX; }
    if (v <= -2147483648.0f) { return INT32_MIN; }
    return (int32_t)lroundf(v);
}

GPUI_INLINE int32_t fast_lround_f32(float v) {
    /* Exact round-halfway-away-from-zero for |v| < 2^23 using exact Sterbenz remainder (v - (float)t). */
    if (GPUI_LIKELY(fabsf(v) < 8388608.0f)) {
        int32_t t = (int32_t)v;
        float frac = v - (float)t;
        if (frac >= 0.5f) { return t + 1; }
        if (frac <= -0.5f) { return t - 1; }
        return t;
    }
    return fast_lround_f32_slow(v);
}

GPUI_INLINE float fast_fmaxf(float a, float b) {
    if (isnan(a)) { return b; }
    if (isnan(b)) { return a; }
    return (a > b) ? a : b;
}

GPUI_INLINE float fast_fminf(float a, float b) {
    if (isnan(a)) { return b; }
    if (isnan(b)) { return a; }
    return (a < b) ? a : b;
}

GPUI_INLINE uint32_t div255_exact(uint32_t x) {
    /* Exact for all x = a*b with a,b in [0..255] (0/65536 mismatches vs (x+127)/255). */
    uint32_t t = x + 128U;
    return (t + (t >> 8U)) >> 8U;
}

GPUI_INLINE float gpui_nextup_f32(float x) {
    /* Portable IEEE-754 nextafterf(x, +INFINITY) (works in freestanding WASM too). */
    if (!GPUI_ISFINITE(x)) { return x; }
    if (x == 0.0f) { return 1.40129846e-45f; }
    uint32_t bits = 0U;
    memcpy(&bits, &x, sizeof(bits));
    bits = (x > 0.0f) ? (bits + 1U) : (bits - 1U);
    float out = 0.0f;
    memcpy(&out, &bits, sizeof(out));
    return out;
}

GPUI_INLINE float rounded_rect_sdf_row(float px, float cx, float hx_r, float qy, float my, float my2, float r) {
    float qx = fabsf(px - cx) - hx_r;
    if (qx > 0.0f) {
        if (qy > 0.0f) {
            return sqrtf(qx * qx + my2) - r;
        }
        return qx - r;
    }
    if (qy > 0.0f) {
        return my - r;
    }
    return (qx > qy ? qx : qy) - r;
}

GPUI_INLINE uint32_t swar_sat_add_pairs(uint32_t a, uint32_t b) {
    uint32_t sum = a + b;
    uint32_t ov = ((sum >> 8U) & 0x00010001U) * 0xFFU;
    return (sum | ov) & 0x00FF00FFU;
}

GPUI_INLINE uint32_t blend_pixel_premul(uint32_t dst, uint32_t src_premul) {
    uint32_t sa = src_premul >> 24U;
    if (sa == 0U) { return dst; }
    if (sa == 255U) { return src_premul; }
    uint32_t inv_a = 255U - sa;
    uint32_t d_rb = (dst & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_rb = ((d_rb + ((d_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t d_ga = ((dst >> 8U) & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_ga = ((d_ga + ((d_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t rb = swar_sat_add_pairs(src_premul & 0x00FF00FFU, d_rb);
    uint32_t ga = swar_sat_add_pairs((src_premul >> 8U) & 0x00FF00FFU, d_ga);
    return rb | (ga << 8U);
}

GPUI_INLINE uint32_t scale_rgba_alpha(uint32_t straight_rgba, uint32_t cov_u8) {
    uint32_t a = div255_exact((straight_rgba >> 24U) * cov_u8);
    if (a == 0U) { return 0U; }
    if ((straight_rgba & 0x00FFFFFFU) == 0U) {
        return a << 24U;
    }
    uint32_t rb = (straight_rgba & 0x00FF00FFU) * a + 0x00800080U;
    rb = ((rb + ((rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t g = div255_exact(((straight_rgba >> 8U) & 0xFFU) * a);
    return rb | (g << 8U) | (a << 24U);
}

static bool rect_intersects_tile(gpui_rect_f_t r, int32_t tx0, int32_t ty0, int32_t tx1, int32_t ty1) {
    if (!GPUI_ISFINITE(r.x) || !GPUI_ISFINITE(r.y) ||
        !GPUI_ISFINITE(r.w) || !GPUI_ISFINITE(r.h) ||
        !(r.w > 0.0f) || !(r.h > 0.0f)) {
        return false;
    }
    float rx1 = r.x + r.w;
    float ry1 = r.y + r.h;
    return (rx1 > r.x) && (ry1 > r.y) &&
           (rx1 > (float)tx0) && (r.x < (float)tx1) &&
           (ry1 > (float)ty0) && (r.y < (float)ty1);
}

GPUI_INLINE uint32_t quad_sdf_color_fast(const gpui_quad_t *q, float d, float bw, uint32_t bg_premul, uint32_t border_premul) {
    if (!(d < 0.5f)) { return 0U; }
    bool is_border = (bw > 0.0f && d > -bw);
    if (d <= -0.5f) {
        return is_border ? border_premul : bg_premul;
    }
    float cov = 0.5f - d;
    uint32_t col = is_border ? q->border_rgba : q->bg_rgba;
    return scale_rgba_alpha(col, (uint32_t)(cov * 255.0f));
}

/* A complete tile row has a compile-time trip count. Keep overwrite
 * (including translucent clears) separate from source-over blending. */
#if defined(__wasm__)
/* One copy of the unrolled stores. Partial framebuffer rows can start at
 * odd word offsets, so do not assume alignment beyond a single pixel. */
static GPUI_NOINLINE void overwrite_tile_row(uint32_t *dst, uint32_t color) {
    static_assert(TILE_SIZE % 4U == 0U, "tile must contain whole vectors");
#  if defined(__wasm_simd128__)
    v128_t four = wasm_i32x4_splat((int32_t)color);
    for (size_t x = 0; x < TILE_SIZE; x += 4U) wasm_v128_store(dst + x, four);
#  else
    uint64_t two = ((uint64_t)color << 32U) | color;
    for (size_t x = 0; x < TILE_SIZE; x += 2U) __builtin_memcpy(dst + x, &two, sizeof(two));
#  endif
}
#endif

GPUI_INLINE void blend_quad_row(const gpui_simd_ops_t *simd, uint32_t *dst,
                                uint32_t color, size_t width) {
#if defined(__wasm__)
    if (width == TILE_SIZE && (color >> 24U) == 255U) {
        overwrite_tile_row(dst, color);
        return;
    }
#endif
    simd->blend_solid_rgba8(dst, color, width);
}

static void fill_rect_fast(
    const gpui_simd_ops_t *simd,
    uint32_t *dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t color) {
    (void)simd;
    if (width == 0U || rows == 0U) {
        return;
    }
#if defined(__x86_64__) || defined(_M_X64)
    if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
        gpui_avx512_fill_rect_rgba8(dst_row, fb_stride, width, rows, color);
        return;
    }
    if (simd->level == GPUI_SIMD_LEVEL_AVX2) {
        gpui_avx2_fill_rect_rgba8(dst_row, fb_stride, width, rows, color);
        return;
    }
#elif defined(__wasm_simd128__)
    if (simd->level == GPUI_SIMD_LEVEL_WASM128) {
        gpui_wasm128_fill_rect_rgba8(dst_row, fb_stride, width, rows, color);
        return;
    }
#endif
    for (size_t y = 0U; y < rows; ++y) {
        for (size_t x = 0U; x < width; ++x) {
            dst_row[x] = color;
        }
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

static void blend_solid_rect_fast(
    const gpui_simd_ops_t *simd,
    uint32_t *dst_row,
    size_t fb_stride,
    size_t width,
    size_t rows,
    uint32_t premul) {
    if (width == 0U || rows == 0U || (premul >> 24U) == 0U) {
        return;
    }
#if defined(__x86_64__) || defined(_M_X64)
    if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
        gpui_avx512_blend_solid_rect_rgba8(dst_row, fb_stride, width, rows, premul);
        return;
    }
    if (simd->level == GPUI_SIMD_LEVEL_AVX2) {
        gpui_avx2_blend_solid_rect_rgba8(dst_row, fb_stride, width, rows, premul);
        return;
    }
#elif defined(__wasm_simd128__)
    if (simd->level == GPUI_SIMD_LEVEL_WASM128) {
        gpui_wasm128_blend_solid_rect_rgba8(dst_row, fb_stride, width, rows, premul);
        return;
    }
#endif
    for (size_t y = 0U; y < rows; ++y) {
        blend_quad_row(simd, dst_row, premul, width);
        if (y + 1U < rows) {
            dst_row += fb_stride;
        }
    }
}

static void blend_row_repeat_fast(
    const gpui_simd_ops_t *simd,
    uint32_t *dst_row,
    size_t fb_stride,
    const uint32_t *src_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    size_t start = 0U;
    while (start < width && (src_row[start] >> 24U) == 0U) {
        start++;
    }
    if (start == width) {
        return;
    }
    size_t end = width;
    while (end > start && (src_row[end - 1U] >> 24U) == 0U) {
        end--;
    }
    const size_t w = end - start;
    uint32_t *dst = dst_row + start;
    const uint32_t *src = src_row + start;
    if (w == 1U) {
        const uint32_t c0 = src[0];
        if ((c0 >> 24U) == 255U) {
            for (size_t y = 0U; y < rows; ++y) {
                dst[0] = c0;
                if (y + 1U < rows) { dst += fb_stride; }
            }
        } else {
            for (size_t y = 0U; y < rows; ++y) {
                dst[0] = blend_pixel_premul(dst[0], c0);
                if (y + 1U < rows) { dst += fb_stride; }
            }
        }
        return;
    }
    if (w == 2U) {
        const uint32_t c0 = src[0];
        const uint32_t c1 = src[1];
        for (size_t y = 0U; y < rows; ++y) {
            dst[0] = blend_pixel_premul(dst[0], c0);
            dst[1] = blend_pixel_premul(dst[1], c1);
            if (y + 1U < rows) { dst += fb_stride; }
        }
        return;
    }
#if defined(__x86_64__) || defined(_M_X64)
    if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
        gpui_avx512_blend_row_repeat_rgba8(dst, fb_stride, src, w, rows);
        return;
    }
    if (simd->level == GPUI_SIMD_LEVEL_AVX2) {
        gpui_avx2_blend_row_repeat_rgba8(dst, fb_stride, src, w, rows);
        return;
    }
#elif defined(__wasm_simd128__)
    if (simd->level == GPUI_SIMD_LEVEL_WASM128) {
        gpui_wasm128_blend_row_repeat_rgba8(dst, fb_stride, src, w, rows);
        return;
    }
#endif
    for (size_t y = 0U; y < rows; ++y) {
        simd->blend_span_rgba8(dst, src, w);
        if (y + 1U < rows) {
            dst += fb_stride;
        }
    }
}

static GPUI_NOINLINE const sw_quad_corner_lut_t *get_quad_corner_lut(
    sw_corner_cache_t *cache,
    const gpui_quad_t *q,
    float rad,
    float bw,
    uint32_t bg_premul,
    uint32_t border_premul,
    uint8_t extent) {
    uint32_t bdr_key = (bw > 0.0f) ? q->border_rgba : 0U;
    for (uint32_t i = 0U; i < CORNER_LUT_SLOTS; ++i) {
        const sw_quad_corner_lut_t *e = &cache->quads[i];
        if (e->valid && e->extent == extent &&
            e->bg_rgba == q->bg_rgba && e->border_rgba == bdr_key &&
            e->rad == rad && e->bw == bw) {
            return e;
        }
    }
    uint32_t idx = cache->quad_next % CORNER_LUT_SLOTS;
    cache->quad_next = idx + 1U;
    sw_quad_corner_lut_t *lut = &cache->quads[idx];
    lut->valid = true;
    lut->bg_rgba = q->bg_rgba;
    lut->border_rgba = bdr_key;
    lut->rad = rad;
    lut->bw = bw;
    lut->bg_premul = bg_premul;
    lut->border_premul = border_premul;
    lut->extent = extent;

    for (uint32_t dy = 0U; dy < (uint32_t)extent; ++dy) {
        float qy = (float)dy + 0.5f;
        float my2 = qy * qy;
        uint32_t fc = quad_sdf_color_fast(q, qy - rad, bw, bg_premul, border_premul);
        lut->flat_col[dy] = fc;
        size_t row_off = (size_t)dy * CORNER_LUT_MAX_E;
        uint32_t *rrow = lut->right + row_off;
        uint32_t *lrow = lut->left + row_off;
#if defined(__x86_64__) || defined(_M_X64)
        int16_t *rsrow = lut->scale_right + row_off;
        int16_t *lsrow = lut->scale_left + row_off;
#endif
        for (uint32_t dx = 0U; dx < (uint32_t)extent; ++dx) {
            float qx = (float)dx + 0.5f;
            float d = sqrtf(qx * qx + my2) - rad;
            uint32_t sc = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
            uint32_t mirror_x = (uint32_t)extent - 1U - dx;
            rrow[dx] = sc;
            lrow[mirror_x] = sc;
#if defined(__x86_64__) || defined(_M_X64)
            int16_t scale = gpui_pmulhrsw_scale[255U - ((sc >> 24U) & 0xFFU)];
            rsrow[dx] = scale;
            lsrow[mirror_x] = scale;
#endif
        }
        uint8_t s_end = 0U;
        while (s_end < extent && rrow[s_end] == fc) {
            s_end++;
        }
        uint8_t a_end = extent;
        while (a_end > s_end && rrow[a_end - 1U] == 0U) {
            a_end--;
        }
        lut->solid_end[dy] = s_end;
        lut->arc_end[dy] = a_end;
    }
    uint8_t ms_end = 0U;
    while (ms_end < extent && lut->flat_col[ms_end] == bg_premul) {
        ms_end++;
    }
    uint8_t ma_end = extent;
    while (ma_end > ms_end && lut->flat_col[ma_end - 1U] == 0U) {
        ma_end--;
    }
    lut->mid_solid_end = ms_end;
    lut->mid_arc_end = ma_end;
    for (uint32_t dx = 0U; dx < (uint32_t)extent; ++dx) {
        lut->mid_left[(uint32_t)extent - 1U - dx] = lut->flat_col[dx];
    }
    return lut;
}

static GPUI_NOINLINE void rasterize_rounded_quad_tile(
    const sw_target_t *tgt,
    const gpui_quad_t *q,
    int32_t rx0,
    int32_t ry0,
    int32_t rx1,
    int32_t ry1,
    float rad,
    float bw,
    const gpui_simd_ops_t *simd,
    sw_corner_cache_t *cache);

static void rasterize_quad_tile(
    const sw_target_t *tgt,
    const gpui_quad_t *q,
    const uint16_t *cmd_box,
    int32_t tx0,
    int32_t ty0,
    int32_t tx1,
    int32_t ty1,
    const gpui_simd_ops_t *simd,
    sw_corner_cache_t *cache,
    uint64_t *pixels_shaded) {
    int32_t rx0 = (int32_t)cmd_box[0] > tx0 ? (int32_t)cmd_box[0] : tx0;
    int32_t ry0 = (int32_t)cmd_box[1] > ty0 ? (int32_t)cmd_box[1] : ty0;
    int32_t rx1 = (int32_t)cmd_box[2] < tx1 ? (int32_t)cmd_box[2] : tx1;
    int32_t ry1 = (int32_t)cmd_box[3] < ty1 ? (int32_t)cmd_box[3] : ty1;
    if (rx1 <= rx0 || ry1 <= ry0) {
        return;
    }

    size_t span_w = (size_t)(rx1 - rx0);
    size_t rows = (size_t)(ry1 - ry0);
    *pixels_shaded += span_w * rows;

    float rad = q->corner_radius > 0.0f ? q->corner_radius : 0.0f;
    float bw = q->border_width > 0.0f ? q->border_width : 0.0f;

    /* Fast path: sharp axis-aligned rectangle without border or corner radius -> 2D SIMD rect blend! */
    if (rad <= 0.01f && bw <= 0.01f) {
        uint32_t premul = gpui_rgba8_premultiply(q->bg_rgba);
        if ((premul >> 24U) == 0U) {
            return;
        }
        uint32_t *dst = tgt->fb + ((size_t)(ry0 - tgt->off_y) * tgt->stride) + (size_t)(rx0 - tgt->off_x);
        blend_solid_rect_fast(simd, dst, tgt->stride, span_w, rows, premul);
        return;
    }

    rasterize_rounded_quad_tile(tgt, q, rx0, ry0, rx1, ry1, rad, bw, simd, cache);
}

static GPUI_NOINLINE void rasterize_rounded_quad_tile(
    const sw_target_t *tgt,
    const gpui_quad_t *q,
    int32_t rx0,
    int32_t ry0,
    int32_t rx1,
    int32_t ry1,
    float rad,
    float bw,
    const gpui_simd_ops_t *simd,
    sw_corner_cache_t *cache) {
    const int32_t ox = tgt->off_x;
    const int32_t oy = tgt->off_y;
    const size_t stride = tgt->stride;
    /* SDF anti-aliased rounded rectangle + border */
    float hx = q->bounds.w * 0.5f;
    float hy = q->bounds.h * 0.5f;
    float cx = q->bounds.x + hx;
    float cy = q->bounds.y + hy;
    float max_r = hx < hy ? hx : hy;
    if (rad > max_r) { rad = max_r; }
    float hx_r = hx - rad;
    float hy_r = hy - rad;
    uint32_t bg_premul = gpui_rgba8_premultiply(q->bg_rgba);
    uint32_t border_premul = bw > 0.0f ? gpui_rgba8_premultiply(q->border_rgba) : bg_premul;

    /* OPT-16: Exact Quarter-Corner LUT Cache fast path (zero per-pixel sqrtf/AA math on integer corners!) */
    const float min_mid_r = bw > 0.5f ? bw : 0.5f;
    if (cache != nullptr && rad >= min_mid_r && rad <= (float)(CORNER_LUT_MAX_E - 1U) &&
        bw <= (float)CORNER_LUT_MAX_E &&
        GPUI_ISFINITE(cx) && GPUI_ISFINITE(cy) && GPUI_ISFINITE(hx_r) && GPUI_ISFINITE(hy_r) &&
        fabsf(cx) < 1e6f && fabsf(cy) < 1e6f &&
        hx_r >= 0.0f && hx_r < 1e6f && hy_r >= 0.0f && hy_r < 1e6f &&
        is_exact_int_f32(2.0f * cx) && is_exact_int_f32(2.0f * hx_r) &&
        is_exact_int_f32(2.0f * cy) && is_exact_int_f32(2.0f * hy_r) &&
        (rx1 - rx0) <= (int32_t)TILE_SIZE) {
        float L_f = cx - hx_r;
        float R_f = cx + hx_r;
        float T_f = cy - hy_r;
        float B_f = cy + hy_r;
        int32_t ext = fast_ceil_pos_i32(rad);
        if (ext < 1) { ext = 1; }
        while (ext < (int32_t)CORNER_LUT_MAX_E && (((float)ext + 0.5f) - rad) < 0.5f) {
            ext++;
        }
        if (is_exact_int_f32(L_f) && is_exact_int_f32(R_f) &&
            is_exact_int_f32(T_f) && is_exact_int_f32(B_f) &&
            ext <= (int32_t)CORNER_LUT_MAX_E && (((float)ext + 0.5f) - rad) >= 0.5f) {
            const int32_t L = (int32_t)L_f;
            const int32_t R = (int32_t)R_f;
            const int32_t T = (int32_t)T_f;
            const int32_t B = (int32_t)B_f;
            const sw_quad_corner_lut_t *lut = get_quad_corner_lut(
                cache, q, rad, bw, bg_premul, border_premul, (uint8_t)ext);

            /* 1. Middle vertical band [T, B): qy <= 0 & rad >= max(bw, 0.5) => 100% y-invariant LUT! */
            int32_t mid_y0 = T > ry0 ? T : ry0;
            int32_t mid_y1 = B < ry1 ? B : ry1;
            if (mid_y1 > mid_y0) {
                const size_t mid_rows = (size_t)(mid_y1 - mid_y0);
                uint32_t *base_row = tgt->fb + ((size_t)(mid_y0 - oy) * stride);
                const int32_t ms = (int32_t)lut->mid_solid_end;
                const int32_t ma = (int32_t)lut->mid_arc_end;

                /* Left edge [L - ma, L - ms) */
                int32_t lx0 = (L - ma) > rx0 ? (L - ma) : rx0;
                int32_t lx1 = (L - ms) < rx1 ? (L - ms) : rx1;
                if (lx1 > lx0) {
                    blend_row_repeat_fast(simd, base_row + (size_t)(lx0 - ox), stride,
                                          lut->mid_left + (size_t)(lx0 - (L - ext)),
                                          (size_t)(lx1 - lx0), mid_rows);
                }
                /* Solid interior [L - ms, R + ms) */
                if ((bg_premul >> 24U) != 0U) {
                    int32_t mx0 = (L - ms) > rx0 ? (L - ms) : rx0;
                    int32_t mx1 = (R + ms) < rx1 ? (R + ms) : rx1;
                    if (mx1 > mx0) {
                        blend_solid_rect_fast(simd, base_row + (size_t)(mx0 - ox), stride,
                                              (size_t)(mx1 - mx0), mid_rows, bg_premul);
                    }
                }
                /* Right edge [R + ms, R + ma) */
                int32_t rx_s = (R + ms) > rx0 ? (R + ms) : rx0;
                int32_t rx_e = (R + ma) < rx1 ? (R + ma) : rx1;
                if (rx_e > rx_s) {
                    blend_row_repeat_fast(simd, base_row + (size_t)(rx_s - ox), stride,
                                          lut->flat_col + (size_t)(rx_s - R),
                                          (size_t)(rx_e - rx_s), mid_rows);
                }
            }

            /* 2. Top corner band [ry0, min(ry1, T)) and Bottom corner band [max(ry0, B), ry1) via LUT! */
            int32_t top_y0 = (T - ext) > ry0 ? (T - ext) : ry0;
            int32_t top_y1 = T < ry1 ? T : ry1;
            int32_t bot_y0 = B > ry0 ? B : ry0;
            int32_t bot_y1 = (B + ext) < ry1 ? (B + ext) : ry1;
            const int32_t bands[2][3] = {
                { top_y0, top_y1, 1 }, /* top: dy = (T - 1) - y */
                { bot_y0, bot_y1, 0 }, /* bot: dy = y - B */
            };
            for (int bi = 0; bi < 2; ++bi) {
                int32_t by0 = bands[bi][0];
                int32_t by1 = bands[bi][1];
                if (by1 <= by0) {
                    continue;
                }
                bool is_top = (bands[bi][2] != 0);
#if defined(__x86_64__) || defined(_M_X64)
                if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
                    const gpui_quad_lut_band_args_t band_args = {
                        .fb = tgt->fb,
                        .fb_stride = stride,
                        .rx0 = rx0 - ox,
                        .rx1 = rx1 - ox,
                        .by0 = by0 - oy,
                        .by1 = by1 - oy,
                        .anchor_y = (is_top ? T : B) - oy,
                        .is_top = is_top,
                        .L = L - ox,
                        .R = R - ox,
                        .ext = ext,
                        .lut_stride = CORNER_LUT_MAX_E,
                        .solid_end = lut->solid_end,
                        .arc_end = lut->arc_end,
                        .flat_col = lut->flat_col,
                        .left_lut = lut->left,
                        .right_lut = lut->right,
                        .left_scale = lut->scale_left,
                        .right_scale = lut->scale_right,
                    };
                    gpui_avx512_blend_quad_lut_band_rgba8(&band_args);
                    continue;
                }
#endif
                for (int32_t y = by0; y < by1; ++y) {
                    int32_t dy = is_top ? ((T - 1) - y) : (y - B);
                    int32_t s_end = (int32_t)lut->solid_end[dy];
                    int32_t a_end = (int32_t)lut->arc_end[dy];
                    uint32_t fc = lut->flat_col[dy];
                    uint32_t *row = tgt->fb + ((size_t)(y - oy) * stride);
                    const uint32_t *lrow = lut->left + ((size_t)dy * CORNER_LUT_MAX_E);
                    const uint32_t *rrow = lut->right + ((size_t)dy * CORNER_LUT_MAX_E);

                    /* Left corner arc [L - a_end, L - s_end) */
                    int32_t lx0 = (L - a_end) > rx0 ? (L - a_end) : rx0;
                    int32_t lx1 = (L - s_end) < rx1 ? (L - s_end) : rx1;
                    if (lx1 > lx0) {
                        simd->blend_span_rgba8(row + (size_t)(lx0 - ox), lrow + (lx0 - (L - ext)), (size_t)(lx1 - lx0));
                    }
                    /* Constant middle span [L - s_end, R + s_end) */
                    if ((fc >> 24U) != 0U) {
                        int32_t mx0 = (L - s_end) > rx0 ? (L - s_end) : rx0;
                        int32_t mx1 = (R + s_end) < rx1 ? (R + s_end) : rx1;
                        if (mx1 > mx0) {
                            blend_quad_row(simd, row + (size_t)(mx0 - ox), fc, (size_t)(mx1 - mx0));
                        }
                    }
                    /* Right corner arc [R + s_end, R + a_end) */
                    int32_t rx_s = (R + s_end) > rx0 ? (R + s_end) : rx0;
                    int32_t rx_e = (R + a_end) < rx1 ? (R + a_end) : rx1;
                    if (rx_e > rx_s) {
                        simd->blend_span_rgba8(row + (size_t)(rx_s - ox), rrow + (rx_s - R), (size_t)(rx_e - rx_s));
                    }
                }
            }
            return;
        }
    }

    /* Safe clamped interior SIMD band (no float-cast-overflow on huge scrolled rects) */
    int32_t inner_y0 = clamp_f_to_i32(q->bounds.y + rad + bw + 1.0f, ry0, ry1, true);
    int32_t inner_y1 = clamp_f_to_i32(q->bounds.y + q->bounds.h - rad - bw - 1.0f, ry0, ry1, false);
    int32_t inner_x0 = clamp_f_to_i32(q->bounds.x + bw + 1.0f, rx0, rx1, true);
    int32_t inner_x1 = clamp_f_to_i32(q->bounds.x + q->bounds.w - bw - 1.0f, rx0, rx1, false);

    /* In the top and bottom bands, the SDF is constant wherever qx <= 0
       and qx <= qy. Check the largest qx (at one of the span endpoints)
       so fractional bounds, clipped tiles and thick borders stay exact. */
    int32_t flat_x0 = clamp_f_to_i32(q->bounds.x + rad + bw + 1.0f, rx0, rx1, true);
    int32_t flat_x1 = clamp_f_to_i32(q->bounds.x + q->bounds.w - rad - bw - 1.0f, rx0, rx1, false);
    float left = fabsf((float)flat_x0 + 0.5f - cx);
    float right = fabsf((float)flat_x1 - 0.5f - cx);
    float max_qx = (left > right ? left : right) - hx_r;

    /* Hoisted circular arc radii for OPT-11 row-level corner culling & interior SIMD widening.
     * Round cull bounds upward so float32 rounding on rad >= 2^20 can never over-cull (Audit MEDIUM-1). */
    const float rad_out = gpui_nextup_f32(rad + 0.5f);
    const float rad_out2 = gpui_nextup_f32(rad_out * rad_out);
    const bool can_cull_out = GPUI_ISFINITE(rad_out2) && ((rad_out - rad) >= 0.5f);
    const float rad_in = rad - (bw > 0.5f ? bw : 0.5f) - 0.5f;
    const float rad_in2 = (rad_in > 0.0f) ? (rad_in * rad_in) : -1.0f;
    const bool can_widen_in = (rad_in > 0.0f) && GPUI_ISFINITE(rad_in2);

    /* OPT-15: Middle vertical band where qy <= -max(bw, 0.5) has 100% y-invariant left/right edges
     * and a constant solid interior rect — compute left/right edges ONCE and stamp 2D! */
    int32_t mid_y0 = inner_y0;
    int32_t mid_y1 = inner_y1;
    const float mid_thresh = -(bw > 0.5f ? bw : 0.5f);
    bool has_mid_band = GPUI_ISFINITE(cx) && GPUI_ISFINITE(cy) &&
                        GPUI_ISFINITE(hx_r) && GPUI_ISFINITE(hy_r) &&
                        GPUI_ISFINITE(rad) && GPUI_ISFINITE(bw) &&
                        (rx1 - rx0) <= (int32_t)TILE_SIZE &&
                        inner_x1 > inner_x0 && mid_y1 > mid_y0;
    if (has_mid_band) {
        while (mid_y0 < mid_y1 && !((fabsf(((float)mid_y0 + 0.5f) - cy) - hy_r) <= mid_thresh)) {
            mid_y0++;
        }
        while (mid_y1 > mid_y0 && !((fabsf(((float)(mid_y1 - 1) + 0.5f) - cy) - hy_r) <= mid_thresh)) {
            mid_y1--;
        }
        if ((mid_y1 - mid_y0) < 2) {
            has_mid_band = false;
        }
    }

    for (int32_t y = ry0; y < ry1; ++y) {
        if (has_mid_band && y == mid_y0) {
            const size_t mid_rows = (size_t)(mid_y1 - mid_y0);
            uint32_t *base_row = tgt->fb + ((size_t)(mid_y0 - oy) * stride);
            uint32_t edge_buf[TILE_SIZE];
            if (inner_x0 > rx0) {
                for (int32_t x = rx0; x < inner_x0; ++x) {
                    float d = (fabsf(((float)x + 0.5f) - cx) - hx_r) - rad;
                    edge_buf[x - rx0] = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
                }
                blend_row_repeat_fast(simd, base_row + (size_t)(rx0 - ox), stride, edge_buf, (size_t)(inner_x0 - rx0), mid_rows);
            }
            if ((bg_premul >> 24U) != 0U) {
                blend_solid_rect_fast(simd, base_row + (size_t)(inner_x0 - ox), stride,
                                      (size_t)(inner_x1 - inner_x0), mid_rows, bg_premul);
            }
            if (rx1 > inner_x1) {
                for (int32_t x = inner_x1; x < rx1; ++x) {
                    float d = (fabsf(((float)x + 0.5f) - cx) - hx_r) - rad;
                    edge_buf[x - inner_x1] = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
                }
                blend_row_repeat_fast(simd, base_row + (size_t)(inner_x1 - ox), stride, edge_buf, (size_t)(rx1 - inner_x1), mid_rows);
            }
            y = mid_y1 - 1;
            continue;
        }

        uint32_t *row = tgt->fb + ((size_t)(y - oy) * stride);
        float py = (float)y + 0.5f;
        float qy = fabsf(py - cy) - hy_r;
        if (can_cull_out && qy >= rad_out) {
            continue;
        }
        float my = qy > 0.0f ? qy : 0.0f;
        float my2 = my * my;
        int32_t arc_x0 = rx0;
        int32_t arc_x1 = rx1;
        if (can_cull_out && qy > 0.0f) {
            float dx_out = hx_r + sqrtf(rad_out2 - my2) + 1.0f;
            if (GPUI_ISFINITE(dx_out)) {
                arc_x0 = clamp_f_to_i32(cx - dx_out, rx0, rx1, false);
                arc_x1 = clamp_f_to_i32(cx + dx_out, rx0, rx1, true);
                if (arc_x1 <= arc_x0) {
                    continue;
                }
            }
        }
        int32_t span_x0 = arc_x0, span_x1 = arc_x0;
        uint32_t color = bg_premul;
        if (y >= inner_y0 && y < inner_y1 && inner_x1 > inner_x0) {
            span_x0 = inner_x0 > arc_x0 ? inner_x0 : arc_x0;
            span_x1 = inner_x1 < arc_x1 ? inner_x1 : arc_x1;
        } else if (can_widen_in && qy > 0.0f && my < rad_in) {
            /* Widen corner interior span up to the circular inner arc (d <= -bw - 0.5) */
            float dx_in = hx_r + sqrtf(rad_in2 - my2) - 1.0f;
            if (GPUI_ISFINITE(dx_in) && dx_in > 0.0f) {
                int32_t ix0 = clamp_f_to_i32(cx - dx_in, arc_x0, arc_x1, true);
                int32_t ix1 = clamp_f_to_i32(cx + dx_in, arc_x0, arc_x1, false);
                if (ix1 > ix0) {
                    float d_l = rounded_rect_sdf_row((float)ix0 + 0.5f, cx, hx_r, qy, my, my2, rad);
                    float d_r = rounded_rect_sdf_row((float)(ix1 - 1) + 0.5f, cx, hx_r, qy, my, my2, rad);
                    float thresh = -(bw > 0.5f ? bw : 0.5f);
                    if (d_l <= thresh && d_r <= thresh) {
                        span_x0 = ix0;
                        span_x1 = ix1;
                    }
                }
            }
        } else if (flat_x1 > flat_x0 && max_qx <= 0.0f && max_qx <= qy) {
            span_x0 = flat_x0 > arc_x0 ? flat_x0 : arc_x0;
            span_x1 = flat_x1 < arc_x1 ? flat_x1 : arc_x1;
            if (span_x1 > span_x0) {
                float d = rounded_rect_sdf_row((float)flat_x0 + 0.5f, cx, hx_r, qy, my, my2, rad);
                color = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
            }
        }
        if (span_x1 <= span_x0) {
            span_x0 = arc_x0;
            span_x1 = arc_x0;
        }
#if defined(__x86_64__) || defined(_M_X64)
        const bool use_avx512_quad = (simd->level == GPUI_SIMD_LEVEL_AVX512) && can_cull_out &&
                                     GPUI_ISFINITE(cx) && GPUI_ISFINITE(hx_r) && GPUI_ISFINITE(qy) &&
                                     GPUI_ISFINITE(my2) && GPUI_ISFINITE(bw);
        if (use_avx512_quad) {
            if (span_x0 - arc_x0 >= 3) {
                gpui_avx512_quad_span_rgba8(row + (size_t)(arc_x0 - ox), arc_x0, span_x0, q->bg_rgba, q->border_rgba,
                                            bg_premul, border_premul, cx, hx_r, qy, my, my2, rad, bw);
            } else {
                for (int32_t x = arc_x0; x < span_x0; ++x) {
                    float d = rounded_rect_sdf_row((float)x + 0.5f, cx, hx_r, qy, my, my2, rad);
                    uint32_t sc = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
                    if (sc != 0U) { row[x - ox] = blend_pixel_premul(row[x - ox], sc); }
                }
            }
            if (span_x1 > span_x0 && (color >> 24U) != 0U) {
                simd->blend_solid_rgba8(row + (size_t)(span_x0 - ox), color, (size_t)(span_x1 - span_x0));
            }
            if (arc_x1 - span_x1 >= 3) {
                gpui_avx512_quad_span_rgba8(row + (size_t)(span_x1 - ox), span_x1, arc_x1, q->bg_rgba, q->border_rgba,
                                            bg_premul, border_premul, cx, hx_r, qy, my, my2, rad, bw);
            } else {
                for (int32_t x = span_x1; x < arc_x1; ++x) {
                    float d = rounded_rect_sdf_row((float)x + 0.5f, cx, hx_r, qy, my, my2, rad);
                    uint32_t sc = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
                    if (sc != 0U) { row[x - ox] = blend_pixel_premul(row[x - ox], sc); }
                }
            }
            continue;
        }
#endif
        for (int32_t x = arc_x0; x < span_x0; ++x) {
            float qx = fabsf(((float)x + 0.5f) - cx) - hx_r;
            if (can_cull_out && qx > 0.0f && qy > 0.0f && (qx * qx + my2) >= rad_out2) { continue; }
            float d = rounded_rect_sdf_row((float)x + 0.5f, cx, hx_r, qy, my, my2, rad);
            uint32_t sc = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
            if (sc != 0U) { row[x - ox] = blend_pixel_premul(row[x - ox], sc); }
        }
        if (span_x1 > span_x0 && (color >> 24U) != 0U) {
            blend_quad_row(simd, row + (size_t)(span_x0 - ox), color, (size_t)(span_x1 - span_x0));
        }
        for (int32_t x = span_x1; x < arc_x1; ++x) {
            float qx = fabsf(((float)x + 0.5f) - cx) - hx_r;
            if (can_cull_out && qx > 0.0f && qy > 0.0f && (qx * qx + my2) >= rad_out2) { continue; }
            float d = rounded_rect_sdf_row((float)x + 0.5f, cx, hx_r, qy, my, my2, rad);
            uint32_t sc = quad_sdf_color_fast(q, d, bw, bg_premul, border_premul);
            if (sc != 0U) { row[x - ox] = blend_pixel_premul(row[x - ox], sc); }
        }
    }
}

GPUI_INLINE uint32_t shadow_color(uint32_t color, float d, float blur, float inv_blur) {
    if (!(d < blur)) { return 0U; }
    float t = 1.0f - ((d > 0.0f ? d : 0.0f) * inv_blur);
    return scale_rgba_alpha(color, (uint32_t)((t * t) * 255.0f));
}

GPUI_INLINE uint32_t blend_black_alpha_swar(uint32_t dst, uint32_t sa) {
    uint32_t inv_a = 255U - sa;
    uint32_t d_rb = (dst & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_rb = ((d_rb + ((d_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t d_ga = ((dst >> 8U) & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_ga = ((d_ga + ((d_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t ga = swar_sat_add_pairs(sa << 16U, d_ga);
    return d_rb | (ga << 8U);
}

static void rasterize_shadow_span_scalar(
    uint32_t *dst,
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
    float inv_blur,
    float cull_max_d2) {
    const uint32_t base_a = color_rgba >> 24U;
    const bool is_black = ((color_rgba & 0x00FFFFFFU) == 0U);
    if (qy <= 0.0f) {
        if (is_black) {
            for (int32_t x = x0; x < x1; ++x) {
                /* Preserve exact (|px - cx| - hx_r) - rad associativity (Audit LOW-1) */
                float d = (fabsf(((float)x + 0.5f) - cx) - hx_r) - rad;
                if (!(d < blur)) { continue; }
                float t = 1.0f - ((d > 0.0f ? d : 0.0f) * inv_blur);
                uint32_t sa = div255_exact(base_a * (uint32_t)((t * t) * 255.0f));
                if (sa != 0U) {
                    dst[x - x0] = (sa == 255U) ? 0xFF000000U : blend_black_alpha_swar(dst[x - x0], sa);
                }
            }
        } else {
            for (int32_t x = x0; x < x1; ++x) {
                float d = (fabsf(((float)x + 0.5f) - cx) - hx_r) - rad;
                uint32_t sc = shadow_color(color_rgba, d, blur, inv_blur);
                if (sc != 0U) { dst[x - x0] = blend_pixel_premul(dst[x - x0], sc); }
            }
        }
        return;
    }

    if (is_black) {
        for (int32_t x = x0; x < x1; ++x) {
            float qx = fabsf(((float)x + 0.5f) - cx) - hx_r;
            float d;
            if (qx > 0.0f) {
                float d2 = qx * qx + my2;
                if (d2 >= cull_max_d2) { continue; }
                d = sqrtf(d2) - rad;
            } else {
                d = my - rad;
            }
            if (!(d < blur)) { continue; }
            float t = 1.0f - ((d > 0.0f ? d : 0.0f) * inv_blur);
            uint32_t sa = div255_exact(base_a * (uint32_t)((t * t) * 255.0f));
            if (sa != 0U) {
                dst[x - x0] = (sa == 255U) ? 0xFF000000U : blend_black_alpha_swar(dst[x - x0], sa);
            }
        }
    } else {
        for (int32_t x = x0; x < x1; ++x) {
            float qx = fabsf(((float)x + 0.5f) - cx) - hx_r;
            float d;
            if (qx > 0.0f) {
                float d2 = qx * qx + my2;
                if (d2 >= cull_max_d2) { continue; }
                d = sqrtf(d2) - rad;
            } else {
                d = my - rad;
            }
            uint32_t sc = shadow_color(color_rgba, d, blur, inv_blur);
            if (sc != 0U) { dst[x - x0] = blend_pixel_premul(dst[x - x0], sc); }
        }
    }
}

static void rasterize_shadow_span_dispatch(
    const gpui_simd_ops_t *simd,
    bool simd_safe,
    uint32_t *dst,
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
    float inv_blur,
    float cull_max_d2) {
    if (x1 <= x0) {
        return;
    }
    if (simd_safe) {
#if defined(__x86_64__) || defined(_M_X64)
        if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
            gpui_avx512_shadow_span_rgba8(dst, x0, x1, color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur);
            return;
        }
        if (simd->level == GPUI_SIMD_LEVEL_AVX2 && (x1 - x0) >= 8) {
            int32_t nx = gpui_avx2_shadow_span_rgba8(dst, x0, x1, color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur);
            if (nx >= x1) { return; }
            dst += (size_t)(nx - x0);
            x0 = nx;
        }
#elif defined(__wasm_simd128__)
        if (simd->level == GPUI_SIMD_LEVEL_WASM128 && (x1 - x0) >= 4) {
            int32_t nx = gpui_wasm128_shadow_span_rgba8(dst, x0, x1, color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur);
            if (nx >= x1) { return; }
            dst += (size_t)(nx - x0);
            x0 = nx;
        }
#else
        (void)simd;
#endif
    }
    rasterize_shadow_span_scalar(dst, x0, x1, color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur, cull_max_d2);
}

static void blend_black_alpha_u8_fast(
    const gpui_simd_ops_t *simd,
    uint32_t *dst,
    const uint8_t *sa,
    size_t count) {
    if (count == 0U) {
        return;
    }
#if defined(__x86_64__) || defined(_M_X64)
    if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
        gpui_avx512_blend_black_alpha_u8_rgba8(dst, sa, count);
        return;
    }
    if (simd->level == GPUI_SIMD_LEVEL_AVX2) {
        gpui_avx2_blend_black_alpha_u8_rgba8(dst, sa, count);
        return;
    }
#elif defined(__wasm_simd128__)
    if (simd->level == GPUI_SIMD_LEVEL_WASM128) {
        gpui_wasm128_blend_black_alpha_u8_rgba8(dst, sa, count);
        return;
    }
#else
    (void)simd;
#endif
    for (size_t i = 0U; i < count; ++i) {
        uint32_t a = (uint32_t)sa[i];
        if (a != 0U) {
            dst[i] = (a == 255U) ? 0xFF000000U : blend_black_alpha_swar(dst[i], a);
        }
    }
}

static void blend_black_row_repeat_u8_fast(
    const gpui_simd_ops_t *simd,
    uint32_t *dst_row,
    size_t fb_stride,
    const uint8_t *sa_row,
    size_t width,
    size_t rows) {
    if (width == 0U || rows == 0U) {
        return;
    }
    size_t start = 0U;
    while (start < width && sa_row[start] == 0U) {
        start++;
    }
    if (start == width) {
        return;
    }
    size_t end = width;
    while (end > start && sa_row[end - 1U] == 0U) {
        end--;
    }
    const size_t w = end - start;
    uint32_t *dst = dst_row + start;
    const uint8_t *sa = sa_row + start;
    if (w == 1U) {
        const uint32_t a0 = (uint32_t)sa[0];
        if (a0 == 255U) {
            for (size_t y = 0U; y < rows; ++y) {
                dst[0] = 0xFF000000U;
                if (y + 1U < rows) { dst += fb_stride; }
            }
        } else {
            for (size_t y = 0U; y < rows; ++y) {
                dst[0] = blend_black_alpha_swar(dst[0], a0);
                if (y + 1U < rows) { dst += fb_stride; }
            }
        }
        return;
    }
    if (w == 2U) {
        const uint32_t a0 = (uint32_t)sa[0];
        const uint32_t a1 = (uint32_t)sa[1];
        for (size_t y = 0U; y < rows; ++y) {
            dst[0] = (a0 == 255U) ? 0xFF000000U : blend_black_alpha_swar(dst[0], a0);
            dst[1] = (a1 == 255U) ? 0xFF000000U : blend_black_alpha_swar(dst[1], a1);
            if (y + 1U < rows) { dst += fb_stride; }
        }
        return;
    }
#if defined(__x86_64__) || defined(_M_X64)
    if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
        gpui_avx512_blend_black_row_repeat_u8_rgba8(dst, fb_stride, sa, w, rows);
        return;
    }
    if (simd->level == GPUI_SIMD_LEVEL_AVX2) {
        gpui_avx2_blend_black_row_repeat_u8_rgba8(dst, fb_stride, sa, w, rows);
        return;
    }
#endif
    for (size_t y = 0U; y < rows; ++y) {
        blend_black_alpha_u8_fast(simd, dst, sa, w);
        if (y + 1U < rows) {
            dst += fb_stride;
        }
    }
}

static GPUI_NOINLINE const sw_shadow_corner_lut_t *get_shadow_corner_lut(
    sw_corner_cache_t *cache,
    uint32_t color_rgba,
    uint32_t full_premul,
    float rad,
    float blur,
    float inv_blur,
    uint8_t extent,
    bool want_packed) {
    const bool is_black = ((color_rgba & 0x00FFFFFFU) == 0U);
#if defined(__x86_64__) || defined(_M_X64)
    const bool pack = is_black && want_packed;
#else
    (void)want_packed;
    const bool pack = false;
#endif
    for (uint32_t i = 0U; i < CORNER_LUT_SLOTS; ++i) {
        const sw_shadow_corner_lut_t *e = &cache->shadows[i];
        if (e->valid && e->extent == extent && e->is_packed == pack &&
            e->color_rgba == color_rgba && e->rad == rad && e->blur == blur) {
            return e;
        }
    }
    uint32_t idx = cache->shadow_next % CORNER_LUT_SLOTS;
    cache->shadow_next = idx + 1U;
    sw_shadow_corner_lut_t *lut = &cache->shadows[idx];
    lut->valid = true;
    lut->is_black = is_black;
    lut->is_packed = pack;
    lut->color_rgba = color_rgba;
    lut->full_premul = full_premul;
    lut->rad = rad;
    lut->blur = blur;
    lut->extent = extent;

    for (uint32_t dy = 0U; dy < (uint32_t)extent; ++dy) {
        float qy = (float)dy + 0.5f;
        float my2 = qy * qy;
        uint32_t fc = shadow_color(color_rgba, qy - rad, blur, inv_blur);
        lut->flat_col[dy] = fc;
        size_t row_off = (size_t)dy * CORNER_LUT_MAX_E;
#if defined(__x86_64__) || defined(_M_X64)
        if (pack) {
            uint8_t fc_a = (uint8_t)(fc >> 24U);
            uint32_t fc_p = (fc_a == 0U) ? 0U : (((uint32_t)fc_a << 24U) | (uint32_t)(uint16_t)gpui_pmulhrsw_scale[255U - fc_a]);
            uint32_t *rrow = lut->data.black_packed.right + row_off;
            uint32_t *lrow = lut->data.black_packed.left + row_off;
            for (uint32_t dx = 0U; dx < (uint32_t)extent; ++dx) {
                float qx = (float)dx + 0.5f;
                float d = sqrtf(qx * qx + my2) - rad;
                uint32_t a = (shadow_color(color_rgba, d, blur, inv_blur) >> 24U) & 0xFFU;
                uint32_t p = (a == 0U) ? 0U : ((a << 24U) | (uint32_t)(uint16_t)gpui_pmulhrsw_scale[255U - a]);
                rrow[dx] = p;
                lrow[(uint32_t)extent - 1U - dx] = p;
            }
            uint8_t f_end = 0U;
            while (f_end < extent && rrow[f_end] == fc_p) {
                f_end++;
            }
            uint8_t n_end = extent;
            while (n_end > f_end && rrow[n_end - 1U] == 0U) {
                n_end--;
            }
            lut->full_end[dy] = f_end;
            lut->nz_end[dy] = n_end;
        } else
#endif
        if (is_black) {
            uint8_t fc_a = (uint8_t)(fc >> 24U);
            uint8_t *rrow = lut->data.black.right + row_off;
            uint8_t *lrow = lut->data.black.left + row_off;
            for (uint32_t dx = 0U; dx < (uint32_t)extent; ++dx) {
                float qx = (float)dx + 0.5f;
                float d = sqrtf(qx * qx + my2) - rad;
                uint8_t a = (uint8_t)(shadow_color(color_rgba, d, blur, inv_blur) >> 24U);
                rrow[dx] = a;
                lrow[(uint32_t)extent - 1U - dx] = a;
            }
            uint8_t f_end = 0U;
            while (f_end < extent && rrow[f_end] == fc_a) {
                f_end++;
            }
            uint8_t n_end = extent;
            while (n_end > f_end && rrow[n_end - 1U] == 0U) {
                n_end--;
            }
            lut->full_end[dy] = f_end;
            lut->nz_end[dy] = n_end;
        } else {
            uint32_t *rrow = lut->data.rgba.right + row_off;
            uint32_t *lrow = lut->data.rgba.left + row_off;
            for (uint32_t dx = 0U; dx < (uint32_t)extent; ++dx) {
                float qx = (float)dx + 0.5f;
                float d = sqrtf(qx * qx + my2) - rad;
                uint32_t sc = shadow_color(color_rgba, d, blur, inv_blur);
                rrow[dx] = sc;
                lrow[(uint32_t)extent - 1U - dx] = sc;
            }
            uint8_t f_end = 0U;
            while (f_end < extent && rrow[f_end] == fc) {
                f_end++;
            }
            uint8_t n_end = extent;
            while (n_end > f_end && rrow[n_end - 1U] == 0U) {
                n_end--;
            }
            lut->full_end[dy] = f_end;
            lut->nz_end[dy] = n_end;
        }
    }
    uint8_t mf_end = 0U;
    while (mf_end < extent && lut->flat_col[mf_end] == full_premul) {
        mf_end++;
    }
    uint8_t mn_end = extent;
    while (mn_end > mf_end && lut->flat_col[mn_end - 1U] == 0U) {
        mn_end--;
    }
    lut->mid_full_end = mf_end;
    lut->mid_nz_end = mn_end;
    for (uint32_t dx = 0U; dx < (uint32_t)extent; ++dx) {
        uint32_t fc = lut->flat_col[dx];
        lut->mid_left[(uint32_t)extent - 1U - dx] = fc;
        if (is_black) {
            uint8_t fa = (uint8_t)(fc >> 24U);
            lut->mid_black_right[dx] = fa;
            lut->mid_black_left[(uint32_t)extent - 1U - dx] = fa;
        }
    }
    return lut;
}

GPUI_INLINE void render_shadow_mid_band_clipped(
    const gpui_simd_ops_t *simd,
    const sw_shadow_corner_lut_t *lut,
    uint32_t *base_row,
    size_t fb_stride,
    size_t rows,
    int32_t L,
    int32_t R,
    int32_t ext,
    int32_t clip_x0,
    int32_t clip_x1) {
    if (clip_x1 <= clip_x0 || rows == 0U) {
        return;
    }
    const int32_t mf = (int32_t)lut->mid_full_end;
    const int32_t mn = (int32_t)lut->mid_nz_end;

    /* Left blur edge [L - mn, L - mf) */
    int32_t lx0 = (L - mn) > clip_x0 ? (L - mn) : clip_x0;
    int32_t lx1 = (L - mf) < clip_x1 ? (L - mf) : clip_x1;
    if (lx1 > lx0) {
        size_t loff = (size_t)(lx0 - (L - ext));
        if (lut->is_black) {
            blend_black_row_repeat_u8_fast(simd, base_row + lx0, fb_stride,
                                           lut->mid_black_left + loff,
                                           (size_t)(lx1 - lx0), rows);
        } else {
            blend_row_repeat_fast(simd, base_row + lx0, fb_stride,
                                  lut->mid_left + loff,
                                  (size_t)(lx1 - lx0), rows);
        }
    }
    /* Constant full-shadow middle [L - mf, R + mf) */
    int32_t mx0 = (L - mf) > clip_x0 ? (L - mf) : clip_x0;
    int32_t mx1 = (R + mf) < clip_x1 ? (R + mf) : clip_x1;
    if (mx1 > mx0) {
        blend_solid_rect_fast(simd, base_row + mx0, fb_stride,
                              (size_t)(mx1 - mx0), rows, lut->full_premul);
    }
    /* Right blur edge [R + mf, R + mn) */
    int32_t rx_s = (R + mf) > clip_x0 ? (R + mf) : clip_x0;
    int32_t rx_e = (R + mn) < clip_x1 ? (R + mn) : clip_x1;
    if (rx_e > rx_s) {
        size_t roff = (size_t)(rx_s - R);
        if (lut->is_black) {
            blend_black_row_repeat_u8_fast(simd, base_row + rx_s, fb_stride,
                                           lut->mid_black_right + roff,
                                           (size_t)(rx_e - rx_s), rows);
        } else {
            blend_row_repeat_fast(simd, base_row + rx_s, fb_stride,
                                  lut->flat_col + roff,
                                  (size_t)(rx_e - rx_s), rows);
        }
    }
}

GPUI_INLINE void render_shadow_lut_row_clipped(
    const gpui_simd_ops_t *simd,
    const sw_shadow_corner_lut_t *lut,
    uint32_t *row,
    int32_t L,
    int32_t R,
    int32_t ext,
    int32_t dy,
    int32_t clip_x0,
    int32_t clip_x1) {
    if (clip_x1 <= clip_x0) {
        return;
    }
    int32_t f_end = (int32_t)lut->full_end[dy];
    int32_t n_end = (int32_t)lut->nz_end[dy];
    uint32_t fc = lut->flat_col[dy];
    size_t row_off = (size_t)dy * CORNER_LUT_MAX_E;

    /* Left corner [L - n_end, L - f_end) */
    int32_t lx0 = (L - n_end) > clip_x0 ? (L - n_end) : clip_x0;
    int32_t lx1 = (L - f_end) < clip_x1 ? (L - f_end) : clip_x1;
    if (lx1 > lx0) {
        size_t loff = row_off + (size_t)(lx0 - (L - ext));
        if (lut->is_black) {
            blend_black_alpha_u8_fast(simd, row + lx0, lut->data.black.left + loff, (size_t)(lx1 - lx0));
        } else {
            simd->blend_span_rgba8(row + lx0, lut->data.rgba.left + loff, (size_t)(lx1 - lx0));
        }
    }
    /* Constant middle span [L - f_end, R + f_end) */
    if (fc != 0U) {
        int32_t mx0 = (L - f_end) > clip_x0 ? (L - f_end) : clip_x0;
        int32_t mx1 = (R + f_end) < clip_x1 ? (R + f_end) : clip_x1;
        if (mx1 > mx0) {
            simd->blend_solid_rgba8(row + mx0, fc, (size_t)(mx1 - mx0));
        }
    }
    /* Right corner [R + f_end, R + n_end) */
    int32_t rx_s = (R + f_end) > clip_x0 ? (R + f_end) : clip_x0;
    int32_t rx_e = (R + n_end) < clip_x1 ? (R + n_end) : clip_x1;
    if (rx_e > rx_s) {
        size_t roff = row_off + (size_t)(rx_s - R);
        if (lut->is_black) {
            blend_black_alpha_u8_fast(simd, row + rx_s, lut->data.black.right + roff, (size_t)(rx_e - rx_s));
        } else {
            simd->blend_span_rgba8(row + rx_s, lut->data.rgba.right + roff, (size_t)(rx_e - rx_s));
        }
    }
}

static void rasterize_shadow_tile(
    const sw_target_t *tgt,
    const gpui_shadow_t *s,
    const gpui_quad_t *cover,
    const uint16_t *cmd_box,
    int32_t tx0,
    int32_t ty0,
    int32_t tx1,
    int32_t ty1,
    const gpui_simd_ops_t *simd,
    sw_corner_cache_t *cache,
    uint64_t *pixels_shaded) {
    const int32_t ox = tgt->off_x;
    const int32_t oy = tgt->off_y;
    const size_t stride = tgt->stride;
    uint32_t full_premul = scale_rgba_alpha(s->color_rgba, 255U);
    if (full_premul == 0U) {
        return;
    }
    int32_t rx0 = (int32_t)cmd_box[0] > tx0 ? (int32_t)cmd_box[0] : tx0;
    int32_t ry0 = (int32_t)cmd_box[1] > ty0 ? (int32_t)cmd_box[1] : ty0;
    int32_t rx1 = (int32_t)cmd_box[2] < tx1 ? (int32_t)cmd_box[2] : tx1;
    int32_t ry1 = (int32_t)cmd_box[3] < ty1 ? (int32_t)cmd_box[3] : ty1;
    if (rx1 <= rx0 || ry1 <= ry0) {
        return;
    }
    float blur = (GPUI_ISFINITE(s->blur_radius) && s->blur_radius > 1.0f) ? s->blur_radius : 1.0f;

    float hx = s->bounds.w * 0.5f;
    float hy = s->bounds.h * 0.5f;
    float cx = s->bounds.x + hx + s->offset_x;
    float cy = s->bounds.y + hy + s->offset_y;
    float rad = (GPUI_ISFINITE(s->corner_radius) && s->corner_radius > 0.0f) ? s->corner_radius : 0.0f;
    float inv_blur = 1.0f / blur;
    *pixels_shaded += (uint64_t)(rx1 - rx0) * (uint64_t)(ry1 - ry0);

    /* Only the immediate next tile command may hide this span. Match the
       flat interior used by rasterize_quad_tile, intersected with its clip.
       Guard all cover bounds against NaN/Inf (Audit LOW-2). */
    int32_t skip_left = rx1, skip_right = rx1, skip_top = ry1, skip_bottom = ry1;
    if (cover && (cover->bg_rgba >> 24) == 255U &&
        GPUI_ISFINITE(cover->bounds.x) && GPUI_ISFINITE(cover->bounds.y) &&
        GPUI_ISFINITE(cover->bounds.w) && GPUI_ISFINITE(cover->bounds.h) &&
        cover->bounds.w > 0.0f && cover->bounds.h > 0.0f) {
        gpui_rect_f_t b = cover->bounds, c = cover->clip;
        float bw = (GPUI_ISFINITE(cover->border_width) && cover->border_width > 0.0f) ? cover->border_width : 0.0f;
        float radius = (GPUI_ISFINITE(cover->corner_radius) && cover->corner_radius > 0.0f) ? cover->corner_radius : 0.0f;
        skip_left = clamp_f_to_i32(fast_fmaxf(b.x + bw + 1, c.x), rx0, rx1, true);
        skip_right = clamp_f_to_i32(fast_fminf(b.x + b.w - bw - 1, c.x + c.w), rx0, rx1, false);
        skip_top = clamp_f_to_i32(fast_fmaxf(b.y + radius + bw + 1, c.y), ry0, ry1, true);
        skip_bottom = clamp_f_to_i32(fast_fminf(b.y + b.h - radius - bw - 1, c.y + c.h), ry0, ry1, false);
    }
    float hx_r = hx - rad;
    float hy_r = hy - rad;

    /* OPT-16/18: Exact Shadow Quarter-Corner LUT Cache fast path (zero per-pixel sqrtf/blur math!) */
    if (cache != nullptr && (rad + blur) <= (float)CORNER_LUT_MAX_E &&
        GPUI_ISFINITE(cx) && GPUI_ISFINITE(cy) && GPUI_ISFINITE(hx_r) && GPUI_ISFINITE(hy_r) &&
        GPUI_ISFINITE(inv_blur) && fabsf(cx) < 1e6f && fabsf(cy) < 1e6f &&
        hx_r >= 0.0f && hx_r < 1e6f && hy_r >= 0.0f && hy_r < 1e6f &&
        is_exact_int_f32(2.0f * cx) && is_exact_int_f32(2.0f * hx_r) &&
        is_exact_int_f32(2.0f * cy) && is_exact_int_f32(2.0f * hy_r) &&
        (rx1 - rx0) <= (int32_t)TILE_SIZE) {
        float L_f = cx - hx_r;
        float R_f = cx + hx_r;
        float T_f = cy - hy_r;
        float B_f = cy + hy_r;
        int32_t ext = fast_ceil_pos_i32(rad + blur);
        if (ext < 1) { ext = 1; }
        while (ext < (int32_t)CORNER_LUT_MAX_E && (((float)ext + 0.5f) - rad) < blur) {
            ext++;
        }
        if (is_exact_int_f32(L_f) && is_exact_int_f32(R_f) &&
            is_exact_int_f32(T_f) && is_exact_int_f32(B_f) &&
            ext <= (int32_t)CORNER_LUT_MAX_E && (((float)ext + 0.5f) - rad) >= blur) {
            const int32_t L = (int32_t)L_f;
            const int32_t R = (int32_t)R_f;
            const int32_t T = (int32_t)T_f;
            const int32_t B = (int32_t)B_f;
            const bool want_packed =
#if defined(__x86_64__) || defined(_M_X64)
                (simd->level == GPUI_SIMD_LEVEL_AVX512);
#else
                false;
#endif
            const sw_shadow_corner_lut_t *lut = get_shadow_corner_lut(
                cache, s->color_rgba, full_premul, rad, blur, inv_blur, (uint8_t)ext, want_packed);
            const bool has_cov = (skip_right > skip_left) && (skip_bottom > skip_top);

            /* 1. Middle vertical band [T, B): qy <= 0 => 100% y-invariant LUT 2D SIMD stamp! */
            int32_t mid_y0 = T > ry0 ? T : ry0;
            int32_t mid_y1 = B < ry1 ? B : ry1;
            if (mid_y1 > mid_y0) {
                int32_t cov_y0 = has_cov ? (skip_top > mid_y0 ? skip_top : mid_y0) : mid_y1;
                int32_t cov_y1 = has_cov ? (skip_bottom < mid_y1 ? skip_bottom : mid_y1) : mid_y1;
                if (cov_y0 > mid_y1) { cov_y0 = mid_y1; }
                if (cov_y1 < cov_y0) { cov_y1 = cov_y0; }

                const int32_t sub_bands[2][2] = { { mid_y0, cov_y0 }, { cov_y1, mid_y1 } };
                for (int bi = 0; bi < 2; ++bi) {
                    int32_t sy0 = sub_bands[bi][0];
                    int32_t sy1 = sub_bands[bi][1];
                    if (sy1 <= sy0) { continue; }
                    render_shadow_mid_band_clipped(
                        simd, lut, tgt->fb + ((size_t)(sy0 - oy) * stride),
                        stride, (size_t)(sy1 - sy0), L - ox, R - ox, ext, rx0 - ox, rx1 - ox);
                }
                if (cov_y1 > cov_y0) {
                    *pixels_shaded -= (uint64_t)(skip_right - skip_left) * (uint64_t)(cov_y1 - cov_y0);
                    const size_t crows = (size_t)(cov_y1 - cov_y0);
                    uint32_t *crow = tgt->fb + ((size_t)(cov_y0 - oy) * stride);
                    render_shadow_mid_band_clipped(simd, lut, crow, stride, crows, L - ox, R - ox, ext, rx0 - ox, skip_left - ox);
                    render_shadow_mid_band_clipped(simd, lut, crow, stride, crows, L - ox, R - ox, ext, skip_right - ox, rx1 - ox);
                }
            }

            /* 2. Top corner band [ry0, min(ry1, T)) and Bottom corner band [max(ry0, B), ry1) via LUT! */
            int32_t top_y0 = (T - ext) > ry0 ? (T - ext) : ry0;
            int32_t top_y1 = T < ry1 ? T : ry1;
            int32_t bot_y0 = B > ry0 ? B : ry0;
            int32_t bot_y1 = (B + ext) < ry1 ? (B + ext) : ry1;
            const int32_t bands[2][3] = {
                { top_y0, top_y1, 1 },
                { bot_y0, bot_y1, 0 },
            };
            for (int bi = 0; bi < 2; ++bi) {
                int32_t band_y0 = bands[bi][0];
                int32_t band_y1 = bands[bi][1];
                if (band_y1 <= band_y0) {
                    continue;
                }
                bool is_top = (bands[bi][2] != 0);
#if defined(__x86_64__) || defined(_M_X64)
                if (simd->level == GPUI_SIMD_LEVEL_AVX512 && lut->is_packed) {
                    gpui_shadow_lut_band_args_t sargs = {
                        .fb = tgt->fb,
                        .fb_stride = stride,
                        .rx0 = rx0 - ox,
                        .rx1 = rx1 - ox,
                        .by0 = band_y0 - oy,
                        .by1 = band_y1 - oy,
                        .anchor_y = (is_top ? T : B) - oy,
                        .is_top = is_top,
                        .L = L - ox,
                        .R = R - ox,
                        .ext = ext,
                        .lut_stride = CORNER_LUT_MAX_E,
                        .full_end = lut->full_end,
                        .nz_end = lut->nz_end,
                        .flat_col = lut->flat_col,
                        .left_packed = lut->data.black_packed.left,
                        .right_packed = lut->data.black_packed.right,
                    };
                    bool band_covered = has_cov && (band_y1 > skip_top) && (band_y0 < skip_bottom);
                    if (!band_covered) {
                        gpui_avx512_blend_shadow_black_lut_band_rgba8(&sargs);
                    } else {
                        int32_t cov_y0 = skip_top > band_y0 ? skip_top : band_y0;
                        int32_t cov_y1 = skip_bottom < band_y1 ? skip_bottom : band_y1;
                        if (cov_y0 > band_y0) {
                            sargs.rx0 = rx0 - ox; sargs.rx1 = rx1 - ox;
                            sargs.by0 = band_y0 - oy; sargs.by1 = cov_y0 - oy;
                            gpui_avx512_blend_shadow_black_lut_band_rgba8(&sargs);
                        }
                        if (cov_y1 > cov_y0) {
                            *pixels_shaded -= (uint64_t)(skip_right - skip_left) * (uint64_t)(cov_y1 - cov_y0);
                            sargs.by0 = cov_y0 - oy; sargs.by1 = cov_y1 - oy;
                            if (skip_left > rx0) {
                                sargs.rx0 = rx0 - ox; sargs.rx1 = skip_left - ox;
                                gpui_avx512_blend_shadow_black_lut_band_rgba8(&sargs);
                            }
                            if (rx1 > skip_right) {
                                sargs.rx0 = skip_right - ox; sargs.rx1 = rx1 - ox;
                                gpui_avx512_blend_shadow_black_lut_band_rgba8(&sargs);
                            }
                        }
                        if (band_y1 > cov_y1) {
                            sargs.rx0 = rx0 - ox; sargs.rx1 = rx1 - ox;
                            sargs.by0 = cov_y1 - oy; sargs.by1 = band_y1 - oy;
                            gpui_avx512_blend_shadow_black_lut_band_rgba8(&sargs);
                        }
                    }
                    continue;
                }
#endif
                for (int32_t y = band_y0; y < band_y1; ++y) {
                    int32_t dy = is_top ? ((T - 1) - y) : (y - B);
                    uint32_t *row = tgt->fb + ((size_t)(y - oy) * stride);
                    if (has_cov && y >= skip_top && y < skip_bottom) {
                        *pixels_shaded -= (uint64_t)(skip_right - skip_left);
                        render_shadow_lut_row_clipped(simd, lut, row, L - ox, R - ox, ext, dy, rx0 - ox, skip_left - ox);
                        render_shadow_lut_row_clipped(simd, lut, row, L - ox, R - ox, ext, dy, skip_right - ox, rx1 - ox);
                    } else {
                        render_shadow_lut_row_clipped(simd, lut, row, L - ox, R - ox, ext, dy, rx0 - ox, rx1 - ox);
                    }
                }
            }
            return;
        }
    }

    /* For qx <= 0, positive distance depends only on y. All negative
       distances have full coverage. Check both pixel centres to keep
       fractional bounds exact and leave the rounded corners scalar. */
    int32_t left = clamp_f_to_i32(cx - hx_r, rx0, rx1, true);
    int32_t right = clamp_f_to_i32(cx + hx_r, rx0, rx1, false);
    bool flat = right > left && fabsf((float)left + 0.5f - cx) <= hx_r &&
                fabsf((float)(right - 1) + 0.5f - cx) <= hx_r;

    const float max_d = gpui_nextup_f32(rad + blur);
    const float max_d2 = gpui_nextup_f32(max_d * max_d);
    const bool can_cull_out = GPUI_ISFINITE(max_d2) && ((max_d - rad) >= blur);
    const float cull_max_d2 = can_cull_out ? max_d2 : INFINITY;
    const float rad2 = rad * rad;
    const bool can_widen_in = (rad > 0.0f) && GPUI_ISFINITE(rad2);
    int32_t mid_left = clamp_f_to_i32(cx - hx, rx0, rx1, true);
    int32_t mid_right = clamp_f_to_i32(cx + hx, rx0, rx1, false);
    bool mid_ok = mid_right > mid_left && fabsf((float)mid_left + 0.5f - cx) <= hx &&
                  fabsf((float)(mid_right - 1) + 0.5f - cx) <= hx;
    const bool shadow_simd_base = can_cull_out && GPUI_ISFINITE(cx) && GPUI_ISFINITE(hx_r) &&
                                  GPUI_ISFINITE(blur) && GPUI_ISFINITE(inv_blur);

    /* OPT-15: Middle vertical band where qy <= 0 has a 100% y-invariant 1D shadow scanline.
     * Compute mid_src[] ONCE and stamp uncovered/covered sub-bands via 2D SIMD kernels! */
    int32_t mid_y0 = clamp_f_to_i32(cy - hy_r, ry0, ry1, true);
    int32_t mid_y1 = clamp_f_to_i32(cy + hy_r, ry0, ry1, false);
    bool has_mid_band = GPUI_ISFINITE(cx) && GPUI_ISFINITE(cy) &&
                        GPUI_ISFINITE(hx_r) && GPUI_ISFINITE(hy_r) &&
                        GPUI_ISFINITE(rad) && GPUI_ISFINITE(blur) && GPUI_ISFINITE(inv_blur) &&
                        (rx1 - rx0) <= (int32_t)TILE_SIZE && mid_y1 > mid_y0;
    if (has_mid_band) {
        while (mid_y0 < mid_y1 && !((fabsf(((float)mid_y0 + 0.5f) - cy) - hy_r) <= 0.0f)) {
            mid_y0++;
        }
        while (mid_y1 > mid_y0 && !((fabsf(((float)(mid_y1 - 1) + 0.5f) - cy) - hy_r) <= 0.0f)) {
            mid_y1--;
        }
        if ((mid_y1 - mid_y0) < 2) {
            has_mid_band = false;
        }
    }

    for (int32_t y = ry0; y < ry1; ++y) {
        if (has_mid_band && y == mid_y0) {
            uint32_t mid_src[TILE_SIZE];
            for (int32_t x = rx0; x < rx1; ++x) {
                float d = (fabsf(((float)x + 0.5f) - cx) - hx_r) - rad;
                mid_src[x - rx0] = shadow_color(s->color_rgba, d, blur, inv_blur);
            }
            const bool has_cov = (skip_right > skip_left) && (skip_bottom > skip_top);
            int32_t cov_y0 = has_cov ? (skip_top > mid_y0 ? skip_top : mid_y0) : mid_y1;
            int32_t cov_y1 = has_cov ? (skip_bottom < mid_y1 ? skip_bottom : mid_y1) : mid_y1;
            if (cov_y0 > mid_y1) { cov_y0 = mid_y1; }
            if (cov_y1 < cov_y0) { cov_y1 = cov_y0; }

            const int32_t bands[2][2] = { { mid_y0, cov_y0 }, { cov_y1, mid_y1 } };
            for (int bi = 0; bi < 2; ++bi) {
                int32_t sub_y0 = bands[bi][0];
                int32_t sub_y1 = bands[bi][1];
                if (sub_y1 <= sub_y0) { continue; }
                const size_t brows = (size_t)(sub_y1 - sub_y0);
                uint32_t *brow = tgt->fb + ((size_t)(sub_y0 - oy) * stride);
                if (mid_ok) {
                    int32_t sx0 = mid_left > rx0 ? mid_left : rx0;
                    int32_t sx1 = mid_right < rx1 ? mid_right : rx1;
                    if (sx1 > sx0) {
                        if (sx0 > rx0) {
                            blend_row_repeat_fast(simd, brow + (size_t)(rx0 - ox), stride, mid_src,
                                                  (size_t)(sx0 - rx0), brows);
                        }
                        blend_solid_rect_fast(simd, brow + (size_t)(sx0 - ox), stride,
                                              (size_t)(sx1 - sx0), brows, full_premul);
                        if (rx1 > sx1) {
                            blend_row_repeat_fast(simd, brow + (size_t)(sx1 - ox), stride, mid_src + (size_t)(sx1 - rx0),
                                                  (size_t)(rx1 - sx1), brows);
                        }
                    } else {
                        blend_row_repeat_fast(simd, brow + (size_t)(rx0 - ox), stride, mid_src,
                                              (size_t)(rx1 - rx0), brows);
                    }
                } else {
                    blend_row_repeat_fast(simd, brow + (size_t)(rx0 - ox), stride, mid_src,
                                          (size_t)(rx1 - rx0), brows);
                }
            }
            if (cov_y1 > cov_y0) {
                *pixels_shaded -= (uint64_t)(skip_right - skip_left) * (uint64_t)(cov_y1 - cov_y0);
                const size_t crows = (size_t)(cov_y1 - cov_y0);
                uint32_t *crow = tgt->fb + ((size_t)(cov_y0 - oy) * stride);
                if (skip_left > rx0) {
                    blend_row_repeat_fast(simd, crow + (size_t)(rx0 - ox), stride, mid_src,
                                          (size_t)(skip_left - rx0), crows);
                }
                if (rx1 > skip_right) {
                    blend_row_repeat_fast(simd, crow + (size_t)(skip_right - ox), stride, mid_src + (size_t)(skip_right - rx0),
                                          (size_t)(rx1 - skip_right), crows);
                }
            }
            y = mid_y1 - 1;
            continue;
        }

        uint32_t *row = tgt->fb + ((size_t)(y - oy) * stride);
        float py = (float)y + 0.5f;
        float qy = fabsf(py - cy) - hy_r;
        if (can_cull_out && qy >= max_d) {
            continue;
        }
        float my = qy > 0.0f ? qy : 0.0f;
        float my2 = my * my;
        const bool simd_safe = shadow_simd_base && GPUI_ISFINITE(qy) && GPUI_ISFINITE(my2);
        int32_t arc_x0 = rx0;
        int32_t arc_x1 = rx1;
        if (can_cull_out && qy > 0.0f) {
            float dx_out = hx_r + sqrtf(max_d2 - my2) + 1.0f;
            if (GPUI_ISFINITE(dx_out)) {
                arc_x0 = clamp_f_to_i32(cx - dx_out, rx0, rx1, false);
                arc_x1 = clamp_f_to_i32(cx + dx_out, rx0, rx1, true);
                if (arc_x1 <= arc_x0) {
                    continue;
                }
            }
        }
        bool covered = skip_right > skip_left && y >= skip_top && y < skip_bottom;
        if (covered) {
            *pixels_shaded -= (uint64_t)(skip_right - skip_left);
            if (skip_left > arc_x0) {
                int32_t end_l = skip_left < arc_x1 ? skip_left : arc_x1;
                rasterize_shadow_span_dispatch(simd, simd_safe, row + (size_t)(arc_x0 - ox), arc_x0, end_l,
                                               s->color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur, cull_max_d2);
            }
            if (arc_x1 > skip_right) {
                int32_t beg_r = skip_right > arc_x0 ? skip_right : arc_x0;
                rasterize_shadow_span_dispatch(simd, simd_safe, row + (size_t)(beg_r - ox), beg_r, arc_x1,
                                               s->color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur, cull_max_d2);
            }
            continue;
        }

        /* Determine widest exact constant-color SIMD span [simd_x0, simd_x1) for this row */
        int32_t simd_x0 = arc_x0, simd_x1 = arc_x0;
        uint32_t simd_col = full_premul;
        if (qy <= 0.0f && mid_ok) {
            /* Middle vertical band: entire card width |px - cx| <= hx has d <= 0 -> full_premul! */
            simd_x0 = mid_left > arc_x0 ? mid_left : arc_x0;
            simd_x1 = mid_right < arc_x1 ? mid_right : arc_x1;
        } else if (can_widen_in && qy > 0.0f && my < rad) {
            /* Inside rounded shadow core: |px - cx| <= hx_r + sqrt(rad^2 - my^2) has d <= 0 -> full_premul! */
            float dx_in = hx_r + sqrtf(rad2 - my2) - 1.0f;
            if (GPUI_ISFINITE(dx_in) && dx_in > 0.0f) {
                int32_t ix0 = clamp_f_to_i32(cx - dx_in, arc_x0, arc_x1, true);
                int32_t ix1 = clamp_f_to_i32(cx + dx_in, arc_x0, arc_x1, false);
                if (ix1 > ix0) {
                    float d_l = rounded_rect_sdf_row((float)ix0 + 0.5f, cx, hx_r, qy, my, my2, rad);
                    float d_r = rounded_rect_sdf_row((float)(ix1 - 1) + 0.5f, cx, hx_r, qy, my, my2, rad);
                    if (d_l <= 0.0f && d_r <= 0.0f) {
                        simd_x0 = ix0;
                        simd_x1 = ix1;
                    }
                }
            }
        } else if (flat) {
            simd_x0 = left > arc_x0 ? left : arc_x0;
            simd_x1 = right < arc_x1 ? right : arc_x1;
            if (simd_x1 > simd_x0) {
                float d = rounded_rect_sdf_row((float)left + 0.5f, cx, hx_r, qy, my, my2, rad);
                simd_col = shadow_color(s->color_rgba, d, blur, inv_blur);
            }
        }

        if (simd_x1 > simd_x0) {
            if (simd_x0 > arc_x0) {
                rasterize_shadow_span_dispatch(simd, simd_safe, row + (size_t)(arc_x0 - ox), arc_x0, simd_x0,
                                               s->color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur, cull_max_d2);
            }
            if (simd_col != 0U) {
                simd->blend_solid_rgba8(row + (size_t)(simd_x0 - ox), simd_col, (size_t)(simd_x1 - simd_x0));
            }
            if (arc_x1 > simd_x1) {
                rasterize_shadow_span_dispatch(simd, simd_safe, row + (size_t)(simd_x1 - ox), simd_x1, arc_x1,
                                               s->color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur, cull_max_d2);
            }
        } else {
            rasterize_shadow_span_dispatch(simd, simd_safe, row + (size_t)(arc_x0 - ox), arc_x0, arc_x1,
                                           s->color_rgba, cx, hx_r, qy, my, my2, rad, blur, inv_blur, cull_max_d2);
        }
    }
}

GPUI_INLINE uint32_t blend_sprite_swar(uint32_t dst, uint32_t src_rb, uint32_t src_ga, uint32_t eff_a) {
    uint32_t inv_a = 255U - eff_a;
    uint32_t s_rb = src_rb * eff_a + 0x00800080U;
    s_rb = ((s_rb + ((s_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t d_rb = (dst & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_rb = ((d_rb + ((d_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;

    uint32_t s_ga = src_ga * eff_a + 0x00800080U;
    s_ga = ((s_ga + ((s_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t d_ga = ((dst >> 8U) & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_ga = ((d_ga + ((d_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;

    return (s_rb + d_rb) | ((s_ga + d_ga) << 8U);
}

GPUI_INLINE uint32_t blend_premul_swar(uint32_t dst, uint32_t full_rb, uint32_t full_ga, uint32_t inv_a) {
    uint32_t d_rb = (dst & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_rb = ((d_rb + ((d_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    uint32_t d_ga = ((dst >> 8U) & 0x00FF00FFU) * inv_a + 0x00800080U;
    d_ga = ((d_ga + ((d_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
    return (full_rb + d_rb) | ((full_ga + d_ga) << 8U);
}

static void rasterize_sprite_tile(
    const sw_target_t *tgt,
    const gpui_mono_sprite_t *sp,
    const uint16_t *cmd_box,
    const uint8_t *atlas,
    uint32_t atlas_w,
    int32_t tx0,
    int32_t ty0,
    int32_t tx1,
    int32_t ty1,
    const gpui_simd_ops_t *simd,
    uint64_t *pixels_shaded) {
    int32_t rx0 = (int32_t)cmd_box[0] > tx0 ? (int32_t)cmd_box[0] : tx0;
    int32_t ry0 = (int32_t)cmd_box[1] > ty0 ? (int32_t)cmd_box[1] : ty0;
    int32_t rx1 = (int32_t)cmd_box[2] < tx1 ? (int32_t)cmd_box[2] : tx1;
    int32_t ry1 = (int32_t)cmd_box[3] < ty1 ? (int32_t)cmd_box[3] : ty1;
    if (rx1 <= rx0 || ry1 <= ry0) {
        return;
    }
    const uint32_t color = sp->color_rgba;
    const uint32_t sa = (color >> 24U) & 0xFFU;
    int32_t sx = fast_lround_f32(sp->bounds.x);
    int32_t sy = fast_lround_f32(sp->bounds.y);

    const size_t span_len = (size_t)(rx1 - rx0);
    const size_t rows = (size_t)(ry1 - ry0);
    const size_t fb_stride = tgt->stride;
    const size_t atlas_stride = atlas_w;
    uint32_t *dst_row = tgt->fb + ((size_t)(ry0 - tgt->off_y) * fb_stride) + (size_t)(rx0 - tgt->off_x);
    const uint8_t *src_row = atlas + (((size_t)sp->atlas_y + (size_t)(ry0 - sy)) * atlas_stride)
                             + (size_t)sp->atlas_x + (size_t)(rx0 - sx);
    *pixels_shaded += (uint64_t)span_len * (uint64_t)rows;

#if defined(__x86_64__) || defined(_M_X64)
    if (simd->level == GPUI_SIMD_LEVEL_AVX512) {
        gpui_avx512_blit_mono_sprite_rgba8(dst_row, fb_stride, src_row, atlas_stride, span_len, rows, color);
        return;
    }
    if (simd->level == GPUI_SIMD_LEVEL_AVX2 && span_len >= 4U) {
        gpui_avx2_blit_mono_sprite_rgba8(dst_row, fb_stride, src_row, atlas_stride, span_len, rows, color);
        return;
    }
#elif defined(__wasm_simd128__)
    if (simd->level == GPUI_SIMD_LEVEL_WASM128 && span_len >= 4U) {
        gpui_wasm128_blit_mono_sprite_rgba8(dst_row, fb_stride, src_row, atlas_stride, span_len, rows, color);
        return;
    }
#else
    (void)simd;
#endif

    const uint32_t src_rb = color & 0x00FF00FFU;
    const uint32_t src_ga = ((color >> 8U) & 0xFFU) | (255U << 16U);

    if (sa == 255U) {
        for (int32_t y = ry0; y < ry1; ++y) {
            for (size_t i = 0U; i < span_len; ++i) {
                uint8_t cov = src_row[i];
                if (cov == 0U) { continue; }
                if (cov == 255U) {
                    dst_row[i] = color;
                } else {
                    dst_row[i] = blend_sprite_swar(dst_row[i], src_rb, src_ga, (uint32_t)cov);
                }
            }
            if (y + 1 < ry1) {
                dst_row += fb_stride;
                src_row += atlas_stride;
            }
        }
    } else {
        const uint32_t full_inv_a = 255U - sa;
        uint32_t full_rb = src_rb * sa + 0x00800080U;
        full_rb = ((full_rb + ((full_rb >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
        uint32_t full_ga = src_ga * sa + 0x00800080U;
        full_ga = ((full_ga + ((full_ga >> 8U) & 0x00FF00FFU)) >> 8U) & 0x00FF00FFU;
        for (int32_t y = ry0; y < ry1; ++y) {
            for (size_t i = 0U; i < span_len; ++i) {
                uint8_t cov = src_row[i];
                if (cov == 0U) { continue; }
                if (cov == 255U) {
                    dst_row[i] = blend_premul_swar(dst_row[i], full_rb, full_ga, full_inv_a);
                } else {
                    uint32_t eff_a = div255_exact(sa * (uint32_t)cov);
                    if (eff_a != 0U) {
                        dst_row[i] = blend_sprite_swar(dst_row[i], src_rb, src_ga, eff_a);
                    }
                }
            }
            if (y + 1 < ry1) {
                dst_row += fb_stride;
                src_row += atlas_stride;
            }
        }
    }
}

static bool alloc_tile_buffers(gpui_renderer_t *r, uint32_t w, uint32_t h) {
    uint32_t tx = (w + TILE_SIZE - 1U) / TILE_SIZE;
    uint32_t ty = (h + TILE_SIZE - 1U) / TILE_SIZE;
    size_t grid = (size_t)tx * (size_t)ty;
    if (grid <= r->tile_grid_cap && r->tile_counts != nullptr &&
        r->tile_offsets != nullptr && r->tile_write != nullptr) {
        r->tiles_x = tx;
        r->tiles_y = ty;
        return true;
    }
    gpui_allocator_t b = r->backing;
    size_t counts_bytes = 0U;
    size_t offsets_bytes = 0U;
    if (gpui_ckd_mul_size(&counts_bytes, grid, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&offsets_bytes, grid + 1U, sizeof(uint32_t))) {
        return false;
    }
    uint32_t *new_counts = (uint32_t *)b.alloc(b.ctx, counts_bytes, GPUI_CACHE_LINE_SIZE);
    uint32_t *new_offsets = (uint32_t *)b.alloc(b.ctx, offsets_bytes, GPUI_CACHE_LINE_SIZE);
    uint32_t *new_write = (uint32_t *)b.alloc(b.ctx, counts_bytes, GPUI_CACHE_LINE_SIZE);
    if (new_counts == nullptr || new_offsets == nullptr || new_write == nullptr) {
        if (new_counts != nullptr) { b.free(b.ctx, new_counts, counts_bytes); }
        if (new_offsets != nullptr) { b.free(b.ctx, new_offsets, offsets_bytes); }
        if (new_write != nullptr) { b.free(b.ctx, new_write, counts_bytes); }
        return false;
    }
    if (r->tile_counts != nullptr) { b.free(b.ctx, r->tile_counts, r->tile_grid_cap * sizeof(uint32_t)); }
    if (r->tile_offsets != nullptr) { b.free(b.ctx, r->tile_offsets, (r->tile_grid_cap + 1U) * sizeof(uint32_t)); }
    if (r->tile_write != nullptr) { b.free(b.ctx, r->tile_write, r->tile_grid_cap * sizeof(uint32_t)); }
    r->tile_counts = new_counts;
    r->tile_offsets = new_offsets;
    r->tile_write = new_write;
    r->tile_grid_cap = grid;
    r->tiles_x = tx;
    r->tiles_y = ty;
    return true;
}

static bool ensure_tile_cmds_cap(gpui_renderer_t *r, size_t need) {
    if (need <= r->tile_cmds_cap) {
        return true;
    }
    size_t nc = r->tile_cmds_cap > 0U ? r->tile_cmds_cap * 2U : 131072U;
    while (nc < need) {
        if (nc > (SIZE_MAX >> 1U)) { return false; }
        nc *= 2U;
    }
    size_t nbytes = 0U;
    if (gpui_ckd_mul_size(&nbytes, nc, sizeof(uint32_t))) {
        return false;
    }
    uint32_t *nb = (uint32_t *)r->backing.alloc(r->backing.ctx, nbytes, GPUI_CACHE_LINE_SIZE);
    if (nb == nullptr) {
        return false;
    }
    if (r->tile_cmds != nullptr) {
        r->backing.free(r->backing.ctx, r->tile_cmds, r->tile_cmds_cap * sizeof(uint32_t));
    }
    r->tile_cmds = nb;
    r->tile_cmds_cap = nc;
    return true;
}

static bool ensure_cmd_ranges_cap(gpui_renderer_t *r, size_t need_cmds) {
    if (need_cmds <= r->cmd_ranges_cap) {
        return true;
    }
    size_t nc = r->cmd_ranges_cap > 0U ? r->cmd_ranges_cap * 2U : 32768U;
    while (nc < need_cmds) {
        if (nc > (SIZE_MAX >> 1U)) { return false; }
        nc *= 2U;
    }
    size_t elems = 0U;
    size_t nbytes = 0U;
    if (gpui_ckd_mul_size(&elems, nc, 4U) ||
        gpui_ckd_mul_size(&nbytes, elems, sizeof(uint16_t))) {
        return false;
    }
    uint16_t *nb = (uint16_t *)r->backing.alloc(r->backing.ctx, nbytes, GPUI_CACHE_LINE_SIZE);
    if (nb == nullptr) {
        return false;
    }
    if (r->cmd_ranges != nullptr) {
        r->backing.free(r->backing.ctx, r->cmd_ranges, r->cmd_ranges_cap * 4U * sizeof(uint16_t));
    }
    r->cmd_ranges = nb;
    r->cmd_ranges_cap = nc;
    return true;
}

#if GPUI_SW_PARALLEL
static void rasterize_tile_row(
    gpui_renderer_t *r,
    uint32_t ty,
    uint32_t tx_start,
    uint32_t tx_end,
    const gpui_scene_t *scene,
    uint32_t clear_premul,
    const uint8_t *glyph_atlas,
    uint32_t atlas_w,
    uint32_t atlas_h,
    const gpui_simd_ops_t *simd,
    sw_corner_cache_t *cache,
    bool has_opaque_cover,
    bool has_large_quad,
    uint32_t *out_drawn,
    uint32_t *out_skipped,
    uint64_t *out_pixels);

static void *sw_worker_main(void *arg) {
    sw_worker_arg_t *wa = (sw_worker_arg_t *)arg;
    gpui_renderer_t *r = wa->r;
    uint32_t slot = wa->slot;
    uint64_t seen_gen = 0U;

    for (;;) {
        pthread_mutex_lock(&r->pool_mu);
        while (!r->pool_stop && r->job_gen == seen_gen) {
            pthread_cond_wait(&r->pool_cv_work, &r->pool_mu);
        }
        if (r->pool_stop) {
            pthread_mutex_unlock(&r->pool_mu);
            break;
        }
        seen_gen = r->job_gen;
        const gpui_scene_t *scene = r->cur_scene;
        const gpui_simd_ops_t *simd = r->cur_simd;
        uint32_t clear_premul = r->cur_clear_premul;
        const uint8_t *atlas = r->cur_atlas;
        uint32_t atlas_w = r->cur_atlas_w;
        uint32_t atlas_h = r->cur_atlas_h;
        bool has_opaque_cover = r->cur_has_opaque_cover;
        bool has_large_quad = r->cur_has_large_quad;
        uint32_t tiles_x = r->tiles_x;
        uint32_t tiles_y = r->tiles_y;
        pthread_mutex_unlock(&r->pool_mu);

        sw_corner_cache_t *cache = (r->corner_caches != nullptr && slot < r->corner_cache_count)
            ? &r->corner_caches[slot] : nullptr;
        uint32_t drawn = 0U, skipped = 0U;
        uint64_t pixels = 0U;
        for (;;) {
            uint32_t ty = atomic_fetch_add_explicit(&r->next_tile_row, 1U, memory_order_relaxed);
            if (ty >= tiles_y) {
                break;
            }
            rasterize_tile_row(r, ty, 0U, tiles_x, scene, clear_premul, atlas, atlas_w, atlas_h, simd,
                               cache, has_opaque_cover, has_large_quad, &drawn, &skipped, &pixels);
        }
        r->slot_stats[slot].drawn = drawn;
        r->slot_stats[slot].skipped = skipped;
        r->slot_stats[slot].pixels_shaded = pixels;

        pthread_mutex_lock(&r->pool_mu);
        r->workers_finished += 1U;
        if (r->workers_finished == r->workers_active) {
            pthread_cond_signal(&r->pool_cv_done);
        }
        pthread_mutex_unlock(&r->pool_mu);
    }
    return nullptr;
}

static void sw_pool_init(gpui_renderer_t *r) {
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    uint32_t want = (ncpu > 1L) ? (uint32_t)(ncpu - 1L) : 0U;
    if (want > MAX_SW_WORKERS) { want = MAX_SW_WORKERS; }
    if (want == 0U) { return; }

    if (pthread_mutex_init(&r->pool_mu, nullptr) != 0) { return; }
    if (pthread_cond_init(&r->pool_cv_work, nullptr) != 0) {
        pthread_mutex_destroy(&r->pool_mu);
        return;
    }
    if (pthread_cond_init(&r->pool_cv_done, nullptr) != 0) {
        pthread_cond_destroy(&r->pool_cv_work);
        pthread_mutex_destroy(&r->pool_mu);
        return;
    }
    atomic_init(&r->next_tile_row, 0U);
    r->pool_ready = true;
    for (uint32_t i = 0U; i < want; ++i) {
        r->worker_args[i].r = r;
        r->worker_args[i].slot = i + 1U;
        if (pthread_create(&r->workers[i], nullptr, sw_worker_main, &r->worker_args[i]) == 0) {
            r->worker_count += 1U;
        } else {
            break;
        }
    }
}

static void sw_pool_shutdown(gpui_renderer_t *r) {
    if (!r->pool_ready) { return; }
    pthread_mutex_lock(&r->pool_mu);
    r->pool_stop = true;
    pthread_cond_broadcast(&r->pool_cv_work);
    pthread_mutex_unlock(&r->pool_mu);
    for (uint32_t i = 0U; i < r->worker_count; ++i) {
        (void)pthread_join(r->workers[i], nullptr);
    }
    pthread_cond_destroy(&r->pool_cv_done);
    pthread_cond_destroy(&r->pool_cv_work);
    pthread_mutex_destroy(&r->pool_mu);
    r->pool_ready = false;
    r->worker_count = 0U;
}
#endif

gpui_renderer_t *gpui_renderer_create(
    gpui_backend_kind_t preferred_backend,
    uint32_t width,
    uint32_t height,
    gpui_allocator_t backing) {
    if (width == 0U || height == 0U || width > MAX_RENDERER_DIM || height > MAX_RENDERER_DIM ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    /* Truthful backend contract: vk_renderer.c currently probes ICDs only; reject explicit Vulkan draw requests */
    if (preferred_backend == GPUI_BACKEND_VULKAN) {
        return nullptr;
    }
    size_t pixels = 0U;
    size_t fb_bytes = 0U;
    if (gpui_ckd_mul_size(&pixels, (size_t)width, (size_t)height) ||
        gpui_ckd_mul_size(&fb_bytes, pixels, sizeof(uint32_t))) {
        return nullptr;
    }
    gpui_renderer_t *r = (gpui_renderer_t *)backing.alloc(
        backing.ctx, sizeof(gpui_renderer_t), alignof(gpui_renderer_t));
    if (r == nullptr) {
        return nullptr;
    }
    memset(r, 0, sizeof(*r));
    r->backing = backing;
    r->width = width;
    r->height = height;
    r->fb_bytes = fb_bytes;
    r->device_state = DEV_HEALTHY;
    r->framebuffer = (uint32_t *)backing.alloc(backing.ctx, fb_bytes, GPUI_CACHE_LINE_SIZE);
    if (r->framebuffer == nullptr || !alloc_tile_buffers(r, width, height) ||
        !ensure_tile_cmds_cap(r, 131072U) || !ensure_cmd_ranges_cap(r, 32768U)) {
        gpui_renderer_destroy(r);
        return nullptr;
    }
    memset(r->framebuffer, 0, fb_bytes);
    {
        uint32_t cache_slots =
#if GPUI_SW_PARALLEL
            MAX_SW_WORKERS + 1U;
#else
            1U;
#endif
        size_t cache_bytes = 0U;
        if (!gpui_ckd_mul_size(&cache_bytes, (size_t)cache_slots, sizeof(sw_corner_cache_t))) {
            r->corner_caches = (sw_corner_cache_t *)backing.alloc(
                backing.ctx, cache_bytes, alignof(sw_corner_cache_t));
            if (r->corner_caches != nullptr) {
                memset(r->corner_caches, 0, cache_bytes);
                r->corner_cache_count = cache_slots;
            }
        }
    }
#if GPUI_SW_PARALLEL
    sw_pool_init(r);
#endif

    r->active_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    r->stats.active_backend = r->active_backend;
    snprintf(r->stats.backend_name, sizeof(r->stats.backend_name),
             "Tile-Based SIMD SW (%s)", gpui_simd_get()->name);
    return r;
}

void gpui_renderer_destroy(gpui_renderer_t *r) {
    if (r == nullptr) {
        return;
    }
#if GPUI_SW_PARALLEL
    sw_pool_shutdown(r);
#endif
    gpui_allocator_t b = r->backing;
    if (r->corner_caches != nullptr) {
        b.free(b.ctx, r->corner_caches, (size_t)r->corner_cache_count * sizeof(sw_corner_cache_t));
    }
    if (r->framebuffer != nullptr) { b.free(b.ctx, r->framebuffer, r->fb_bytes); }
    if (r->tile_counts != nullptr) { b.free(b.ctx, r->tile_counts, r->tile_grid_cap * sizeof(uint32_t)); }
    if (r->tile_offsets != nullptr) { b.free(b.ctx, r->tile_offsets, (r->tile_grid_cap + 1U) * sizeof(uint32_t)); }
    if (r->tile_write != nullptr) { b.free(b.ctx, r->tile_write, r->tile_grid_cap * sizeof(uint32_t)); }
    if (r->tile_cmds != nullptr) { b.free(b.ctx, r->tile_cmds, r->tile_cmds_cap * sizeof(uint32_t)); }
    if (r->cmd_ranges != nullptr) { b.free(b.ctx, r->cmd_ranges, r->cmd_ranges_cap * 4U * sizeof(uint16_t)); }
    b.free(b.ctx, r, sizeof(gpui_renderer_t));
}

gpui_status_t gpui_renderer_resize(gpui_renderer_t *r, uint32_t width, uint32_t height) {
    if (r == nullptr || width == 0U || height == 0U || width > MAX_RENDERER_DIM || height > MAX_RENDERER_DIM) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (r->device_state != DEV_HEALTHY) {
        return GPUI_ERR_DEVICE_LOST;
    }
    if (r->width == width && r->height == height) {
        return GPUI_OK;
    }
    size_t pixels = 0U;
    size_t fb_bytes = 0U;
    if (gpui_ckd_mul_size(&pixels, (size_t)width, (size_t)height) ||
        gpui_ckd_mul_size(&fb_bytes, pixels, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    uint32_t *nf = (uint32_t *)r->backing.alloc(r->backing.ctx, fb_bytes, GPUI_CACHE_LINE_SIZE);
    if (nf == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    if (!alloc_tile_buffers(r, width, height)) {
        r->backing.free(r->backing.ctx, nf, fb_bytes);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(nf, 0, fb_bytes);
    r->backing.free(r->backing.ctx, r->framebuffer, r->fb_bytes);
    r->framebuffer = nf;
    r->width = width;
    r->height = height;
    r->fb_bytes = fb_bytes;
    return GPUI_OK;
}

gpui_status_t gpui_renderer_simulate_device_loss(gpui_renderer_t *r) {
    if (r == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (r->device_state != DEV_HEALTHY) {
        return GPUI_ERR_INVALID_STATE;
    }
    r->device_state = DEV_LOST;
    return GPUI_OK;
}

gpui_status_t gpui_renderer_recover_device(gpui_renderer_t *r) {
    if (r == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (r->device_state != DEV_LOST) {
        return GPUI_ERR_INVALID_STATE;
    }
    r->device_state = DEV_RECOVERING;
    memset(r->framebuffer, 0, r->fb_bytes);
    r->device_state = DEV_HEALTHY;
    return GPUI_OK;
}

static bool tile_is_dirty(const gpui_scene_t *scene, int32_t tx0, int32_t ty0, int32_t tx1, int32_t ty1) {
    if (scene->full_redraw || scene->dirty_rect_count == 0U || scene->dirty_rect_count > 64U) {
        return true;
    }
    for (uint32_t i = 0U; i < scene->dirty_rect_count; ++i) {
        if (rect_intersects_tile(scene->dirty_rects[i], tx0, ty0, tx1, ty1)) {
            return true;
        }
    }
    return false;
}

GPUI_INLINE bool cmd_pixel_box(
    const gpui_scene_t *scene,
    const gpui_scene_cmd_t *cmd,
    int32_t fb_w,
    int32_t fb_h,
    const uint8_t *glyph_atlas,
    uint32_t atlas_w,
    uint32_t atlas_h,
    uint32_t *oix0,
    uint32_t *oiy0,
    uint32_t *oix1,
    uint32_t *oiy1) {
    if (cmd->kind == GPUI_PRIM_QUAD) {
        if (cmd->index >= scene->quad_count || scene->quads == nullptr) { return false; }
        const gpui_quad_t *q = &scene->quads[cmd->index];
        float x0f = q->bounds.x > q->clip.x ? q->bounds.x : q->clip.x;
        float y0f = q->bounds.y > q->clip.y ? q->bounds.y : q->clip.y;
        float bx1 = q->bounds.x + q->bounds.w;
        float cx1 = q->clip.x + q->clip.w;
        float by1 = q->bounds.y + q->bounds.h;
        float cy1 = q->clip.y + q->clip.h;
        float x1f = bx1 < cx1 ? bx1 : cx1;
        float y1f = by1 < cy1 ? by1 : cy1;
        int32_t ix0 = clamp_f_to_i32(x0f, 0, fb_w, false);
        int32_t iy0 = clamp_f_to_i32(y0f, 0, fb_h, false);
        int32_t ix1 = clamp_f_to_i32(x1f, 0, fb_w, true);
        int32_t iy1 = clamp_f_to_i32(y1f, 0, fb_h, true);
        if (ix1 <= ix0 || iy1 <= iy0) { return false; }
        *oix0 = (uint32_t)ix0; *oiy0 = (uint32_t)iy0;
        *oix1 = (uint32_t)ix1; *oiy1 = (uint32_t)iy1;
        return true;
    }
    if (cmd->kind == GPUI_PRIM_SHADOW) {
        if (cmd->index >= scene->shadow_count || scene->shadows == nullptr) { return false; }
        const gpui_shadow_t *s = &scene->shadows[cmd->index];
        if ((s->color_rgba >> 24U) == 0U) { return false; }
        float blur = (GPUI_ISFINITE(s->blur_radius) && s->blur_radius > 1.0f) ? s->blur_radius : 1.0f;
        float bx0 = s->bounds.x + s->offset_x - blur;
        float by0 = s->bounds.y + s->offset_y - blur;
        float bx1 = s->bounds.x + s->bounds.w + s->offset_x + blur;
        float by1 = s->bounds.y + s->bounds.h + s->offset_y + blur;
        int32_t ix0 = clamp_f_to_i32(bx0 > s->clip.x ? bx0 : s->clip.x, 0, fb_w, false);
        int32_t iy0 = clamp_f_to_i32(by0 > s->clip.y ? by0 : s->clip.y, 0, fb_h, false);
        int32_t ix1 = clamp_f_to_i32(bx1 < (s->clip.x + s->clip.w) ? bx1 : (s->clip.x + s->clip.w), 0, fb_w, true);
        int32_t iy1 = clamp_f_to_i32(by1 < (s->clip.y + s->clip.h) ? by1 : (s->clip.y + s->clip.h), 0, fb_h, true);
        if (ix1 <= ix0 || iy1 <= iy0) { return false; }
        *oix0 = (uint32_t)ix0; *oiy0 = (uint32_t)iy0;
        *oix1 = (uint32_t)ix1; *oiy1 = (uint32_t)iy1;
        return true;
    }
    if (cmd->kind == GPUI_PRIM_MONO_SPRITE) {
        if (cmd->index >= scene->sprite_count || scene->sprites == nullptr || glyph_atlas == nullptr) { return false; }
        const gpui_mono_sprite_t *sp = &scene->sprites[cmd->index];
        if (((sp->color_rgba >> 24U) & 0xFFU) == 0U || sp->atlas_w == 0U || sp->atlas_h == 0U ||
            (uint32_t)sp->atlas_x >= atlas_w || (uint32_t)sp->atlas_y >= atlas_h ||
            !GPUI_ISFINITE(sp->bounds.x) || !GPUI_ISFINITE(sp->bounds.y) ||
            sp->bounds.x < -65536.0f || sp->bounds.x > 65536.0f ||
            sp->bounds.y < -65536.0f || sp->bounds.y > 65536.0f) {
            return false;
        }
        int32_t sx = fast_lround_f32(sp->bounds.x);
        int32_t sy = fast_lround_f32(sp->bounds.y);
        int32_t clip_x0 = clamp_f_to_i32(sp->clip.x, 0, fb_w, false);
        int32_t clip_y0 = clamp_f_to_i32(sp->clip.y, 0, fb_h, false);
        int32_t clip_x1 = clamp_f_to_i32(sp->clip.x + sp->clip.w, 0, fb_w, true);
        int32_t clip_y1 = clamp_f_to_i32(sp->clip.y + sp->clip.h, 0, fb_h, true);
        int32_t ix0 = sx > clip_x0 ? sx : clip_x0;
        int32_t iy0 = sy > clip_y0 ? sy : clip_y0;
        int32_t end_x = sx + (int32_t)sp->atlas_w;
        int32_t end_y = sy + (int32_t)sp->atlas_h;
        int32_t ix1 = end_x < clip_x1 ? end_x : clip_x1;
        int32_t iy1 = end_y < clip_y1 ? end_y : clip_y1;
        int64_t max_rx1 = (int64_t)sx + (int64_t)(atlas_w - (uint32_t)sp->atlas_x);
        int64_t max_ry1 = (int64_t)sy + (int64_t)(atlas_h - (uint32_t)sp->atlas_y);
        if ((int64_t)ix1 > max_rx1) { ix1 = (int32_t)max_rx1; }
        if ((int64_t)iy1 > max_ry1) { iy1 = (int32_t)max_ry1; }
        if (ix0 < 0) { ix0 = 0; }
        if (iy0 < 0) { iy0 = 0; }
        if (ix1 > fb_w) { ix1 = fb_w; }
        if (iy1 > fb_h) { iy1 = fb_h; }
        if (ix1 <= ix0 || iy1 <= iy0) { return false; }
        *oix0 = (uint32_t)ix0; *oiy0 = (uint32_t)iy0;
        *oix1 = (uint32_t)ix1; *oiy1 = (uint32_t)iy1;
        return true;
    }
    return false;
}

static bool quad_covers_tile_flat(const gpui_quad_t *q, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    gpui_rect_f_t b = q->bounds, c = q->clip;
    float rad = q->corner_radius > 0.0f ? q->corner_radius : 0.0f;
    float bw = q->border_width > 0.0f ? q->border_width : 0.0f;
    bool sharp = (rad <= 0.01f && bw <= 0.01f);
    if (!(c.x <= (float)x0 && c.x + c.w >= (float)x1 &&
          c.y <= (float)y0 && c.y + c.h >= (float)y1)) {
        return false;
    }
    if (sharp) {
        return b.x <= (float)x0 && b.x + b.w >= (float)x1 &&
               b.y <= (float)y0 && b.y + b.h >= (float)y1;
    }
    return GPUI_ISFINITE(rad) && GPUI_ISFINITE(bw) &&
           b.x + bw + 1.0f <= (float)x0 && b.x + b.w - bw - 1.0f >= (float)x1 &&
           b.y + rad + bw + 1.0f <= (float)y0 && b.y + b.h - rad - bw - 1.0f >= (float)y1;
}

static void rasterize_tile_row(
    gpui_renderer_t *r,
    uint32_t ty,
    uint32_t tx_start,
    uint32_t tx_end,
    const gpui_scene_t *scene,
    uint32_t clear_premul,
    const uint8_t *glyph_atlas,
    uint32_t atlas_w,
    uint32_t atlas_h,
    const gpui_simd_ops_t *simd,
    sw_corner_cache_t *cache,
    bool has_opaque_cover,
    bool has_large_quad,
    uint32_t *out_drawn,
    uint32_t *out_skipped,
    uint64_t *out_pixels) {
    (void)atlas_h;
    int32_t fb_w = (int32_t)r->width;
    int32_t fb_h = (int32_t)r->height;
    uint32_t tiles_x = r->tiles_x;
    if (tx_end > tiles_x) { tx_end = tiles_x; }
    if (tx_start > tx_end) { tx_start = tx_end; }
    *out_skipped += tx_start + (tiles_x - tx_end);

    int32_t y0 = (int32_t)(ty * TILE_SIZE);
    int32_t y1 = (int32_t)((ty + 1U) * TILE_SIZE);
    if (y1 > fb_h) { y1 = fb_h; }
    size_t th = (size_t)(y1 - y0);
    uint32_t row_off = ty * tiles_x;
    const uint16_t *ranges = r->cmd_ranges;

    for (uint32_t tx = tx_start; tx < tx_end; ++tx) {
        int32_t x0 = (int32_t)(tx * TILE_SIZE);
        int32_t x1 = (int32_t)((tx + 1U) * TILE_SIZE);
        if (x1 > fb_w) { x1 = fb_w; }

        if (!tile_is_dirty(scene, x0, y0, x1, y1)) {
            *out_skipped += 1U;
            continue;
        }
        *out_drawn += 1U;

        uint32_t tile_id = row_off + tx;
        uint32_t start = r->tile_offsets[tile_id];
        uint32_t end = r->tile_offsets[tile_id + 1U];
        uint32_t fill = clear_premul;
        size_t tw = (size_t)(x1 - x0);

        /* OPT-14 / OPT-17: Back-to-front full-tile opaque quad occlusion culling.
         * Only scan when Pass 1 saw at least one opaque quad wide/tall enough to cover a tile. */
        bool occluded = false;
        if (has_opaque_cover) {
            for (uint32_t k = end; k > start; --k) {
                const gpui_scene_cmd_t *cmd = &scene->commands[r->tile_cmds[k - 1U]];
                if (cmd->kind == GPUI_PRIM_QUAD) {
                    const gpui_quad_t *q = &scene->quads[cmd->index];
                    if (((q->bg_rgba >> 24U) == 255U) && quad_covers_tile_flat(q, x0, y0, x1, y1)) {
                        fill = q->bg_rgba; /* Already premultiplied when alpha == 255 */
                        *out_pixels += tw * th;
                        start = k;
                        occluded = true;
                        break;
                    }
                }
            }
        }
        /* Otherwise fuse clear and the first translucent full-tile quad. */
        if (!occluded && has_large_quad && start < end) {
            const gpui_scene_cmd_t *first = &scene->commands[r->tile_cmds[start]];
            if (first->kind == GPUI_PRIM_QUAD) {
                const gpui_quad_t *q = &scene->quads[first->index];
                if (quad_covers_tile_flat(q, x0, y0, x1, y1)) {
                    fill = blend_pixel_premul(clear_premul, gpui_rgba8_premultiply(q->bg_rgba));
                    *out_pixels += tw * th;
                    ++start;
                }
            }
        }

        sw_target_t tgt;
        uint32_t *tile_dst = r->framebuffer + (size_t)y0 * r->width + (size_t)x0;
#if !defined(__wasm__)
        /* Use the worker-local tile buffer for dense native tiles. The
         * WASM dashboard and table trials favor direct writes (#203). */
        const bool is_full = scene->full_redraw || scene->dirty_rect_count == 0U ||
                             scene->dirty_rect_count > 64U;
        const uint32_t scratch_min = is_full ? 3U : 16U;
        const bool use_scratch = (cache != nullptr) && (r->width >= 1024U) &&
                                 ((end - start) >= scratch_min);
        if (use_scratch) {
            tgt.fb = cache->tile_buf;
            tgt.stride = TILE_SIZE;
            tgt.off_x = x0;
            tgt.off_y = y0;
            fill_rect_fast(simd, cache->tile_buf, TILE_SIZE, tw, th, fill);
        } else
#endif
        {
            tgt.fb = r->framebuffer;
            tgt.stride = r->width;
            tgt.off_x = 0;
            tgt.off_y = 0;
#if defined(__wasm__) && !defined(__wasm_simd128__)
            if (tw == TILE_SIZE) {
                for (int32_t y = y0; y < y1; ++y) {
                    overwrite_tile_row(r->framebuffer + (size_t)y * r->width + (size_t)x0, fill);
                }
            } else {
                fill_rect_fast(simd, tile_dst, r->width, tw, th, fill);
            }
#else
            fill_rect_fast(simd, tile_dst, r->width, tw, th, fill);
#endif
        }

        for (uint32_t k = start; k < end; ++k) {
            uint32_t ci = r->tile_cmds[k];
            const gpui_scene_cmd_t *cmd = &scene->commands[ci];
            const uint16_t *cmd_box = &ranges[(size_t)ci * 4U];
            if (cmd->kind == GPUI_PRIM_QUAD) {
                rasterize_quad_tile(&tgt, &scene->quads[cmd->index], cmd_box, x0, y0, x1, y1, simd, cache, out_pixels);
            } else if (cmd->kind == GPUI_PRIM_SHADOW) {
                const gpui_scene_cmd_t *next = k + 1U < end ? &scene->commands[r->tile_cmds[k + 1U]] : nullptr;
                const gpui_quad_t *cover = next && next->kind == GPUI_PRIM_QUAD ? &scene->quads[next->index] : nullptr;
                rasterize_shadow_tile(&tgt, &scene->shadows[cmd->index], cover, cmd_box, x0, y0, x1, y1, simd, cache, out_pixels);
            } else if (cmd->kind == GPUI_PRIM_MONO_SPRITE) {
                rasterize_sprite_tile(&tgt, &scene->sprites[cmd->index], cmd_box, glyph_atlas, atlas_w, x0, y0, x1, y1, simd, out_pixels);
            }
        }

#if !defined(__wasm__)
        if (use_scratch) {
            const size_t fb_stride = r->width;
            /* At the bottom edge, advancing tile_dst after the last row
             * would form an out-of-range pointer for nonzero x0. */
            if (tw == TILE_SIZE) {
                for (size_t ry = 0U; ry < th; ++ry) {
                    memcpy(tile_dst + ry * fb_stride, cache->tile_buf + ry * TILE_SIZE,
                           TILE_SIZE * sizeof(uint32_t));
                }
            } else {
                const size_t row_bytes = tw * sizeof(uint32_t);
                for (size_t ry = 0U; ry < th; ++ry) {
                    memcpy(tile_dst + ry * fb_stride, cache->tile_buf + ry * TILE_SIZE,
                           row_bytes);
                }
            }
        }
#endif
    }
}

gpui_status_t gpui_renderer_render(
    gpui_renderer_t *r,
    const gpui_scene_t *scene,
    uint32_t clear_rgba,
    const uint8_t *glyph_atlas,
    uint32_t atlas_w,
    uint32_t atlas_h) {
    if (r == nullptr || scene == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (r->device_state != DEV_HEALTHY) {
        return GPUI_ERR_DEVICE_LOST;
    }

    uint64_t t0 = gpui_time_now_ns();
    const gpui_simd_ops_t *simd = gpui_simd_get();
    uint32_t clear_premul = gpui_rgba8_premultiply(clear_rgba);

    uint32_t tiles_x = r->tiles_x;
    uint32_t tiles_y = r->tiles_y;
    size_t num_tiles = (size_t)tiles_x * (size_t)tiles_y;
    int32_t fb_w = (int32_t)r->width;
    int32_t fb_h = (int32_t)r->height;

    /* OPT-14: Compute dirty-rect bounding tile box once so dirty-rect frames
     * cull off-region commands in Pass 1 and skip clean tile rows/columns in O(1).
     * Guard dirty_rect_count <= 64U to match gpui_scene_t::dirty_rects[64] (Audit MEDIUM-3). */
    bool has_dirty = (!scene->full_redraw && scene->dirty_rect_count > 0U && scene->dirty_rect_count <= 64U);
    uint32_t dtx0 = 0U, dty0 = 0U, dtx1 = tiles_x - 1U, dty1 = tiles_y - 1U;
    bool dirty_any = true;
    if (has_dirty) {
        dirty_any = false;
        uint32_t ux0 = tiles_x, uy0 = tiles_y, ux1 = 0U, uy1 = 0U;
        for (uint32_t i = 0U; i < scene->dirty_rect_count; ++i) {
            gpui_rect_f_t dr = scene->dirty_rects[i];
            if (!GPUI_ISFINITE(dr.x) || !GPUI_ISFINITE(dr.y) ||
                !GPUI_ISFINITE(dr.w) || !GPUI_ISFINITE(dr.h) ||
                !(dr.w > 0.0f) || !(dr.h > 0.0f)) {
                continue;
            }
            float drx1 = dr.x + dr.w;
            float dry1 = dr.y + dr.h;
            if (!(drx1 > dr.x) || !(dry1 > dr.y)) {
                continue;
            }
            int32_t ix0 = clamp_f_to_i32(dr.x, 0, fb_w, false);
            int32_t iy0 = clamp_f_to_i32(dr.y, 0, fb_h, false);
            int32_t ix1 = clamp_f_to_i32(drx1, 0, fb_w, true);
            int32_t iy1 = clamp_f_to_i32(dry1, 0, fb_h, true);
            if (ix1 <= ix0 || iy1 <= iy0) {
                continue;
            }
            uint32_t rx0 = (uint32_t)ix0 / TILE_SIZE;
            uint32_t ry0 = (uint32_t)iy0 / TILE_SIZE;
            uint32_t rx1 = (uint32_t)(ix1 - 1) / TILE_SIZE;
            uint32_t ry1 = (uint32_t)(iy1 - 1) / TILE_SIZE;
            if (rx1 >= tiles_x) { rx1 = tiles_x - 1U; }
            if (ry1 >= tiles_y) { ry1 = tiles_y - 1U; }
            if (!dirty_any) {
                ux0 = rx0; uy0 = ry0; ux1 = rx1; uy1 = ry1;
                dirty_any = true;
            } else {
                if (rx0 < ux0) { ux0 = rx0; }
                if (ry0 < uy0) { uy0 = ry0; }
                if (rx1 > ux1) { ux1 = rx1; }
                if (ry1 > uy1) { uy1 = ry1; }
            }
        }
        dtx0 = ux0; dty0 = uy0; dtx1 = ux1; dty1 = uy1;
    }

    uint32_t drawn = 0U;
    uint32_t skipped = 0U;
    uint64_t pixels_shaded = 0U;

    if (!dirty_any) {
        skipped = (uint32_t)num_tiles;
        uint64_t t1 = gpui_time_now_ns();
        r->stats.frames_rendered += 1U;
        r->stats.last_draw_calls = scene->batch_count;
        r->stats.last_tiles_drawn = 0U;
        r->stats.last_tiles_skipped = skipped;
        r->stats.last_pixels_shaded = 0U;
        r->stats.last_render_ms = (double)(t1 - t0) / 1e6;
        return GPUI_OK;
    }

    /* Pass 1: Count commands intersecting active tiles & cache clipped pixel boxes once (O(T + C)) */
    if (has_dirty) {
        for (uint32_t ty = dty0; ty <= dty1; ++ty) {
            uint32_t row_off = ty * tiles_x;
            for (uint32_t tx = dtx0; tx <= dtx1; ++tx) {
                r->tile_counts[row_off + tx] = 0U;
            }
        }
    } else {
        memset(r->tile_counts, 0, num_tiles * sizeof(uint32_t));
    }

    const uint32_t rem_w = r->width % TILE_SIZE;
    const uint32_t rem_h = r->height % TILE_SIZE;
    const float min_tile_w = (float)(rem_w != 0U ? rem_w : TILE_SIZE) - 0.01f;
    const float min_tile_h = (float)(rem_h != 0U ? rem_h : TILE_SIZE) - 0.01f;
    bool has_opaque_cover = false;
    bool has_large_quad = false;

    uint64_t total_refs = 0U;
    if (scene->commands != nullptr && scene->cmd_count > 0U) {
        if (!ensure_cmd_ranges_cap(r, (size_t)scene->cmd_count)) {
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        uint16_t *ranges = r->cmd_ranges;
        for (uint32_t ci = 0U; ci < scene->cmd_count; ++ci) {
            const gpui_scene_cmd_t *cmd = &scene->commands[ci];
            uint32_t ix0 = 0U, iy0 = 0U, ix1 = 0U, iy1 = 0U;
            if (!cmd_pixel_box(scene, cmd, fb_w, fb_h, glyph_atlas, atlas_w, atlas_h, &ix0, &iy0, &ix1, &iy1)) {
                ranges[(size_t)ci * 4U] = UINT16_MAX;
                continue;
            }
            uint32_t tx0 = ix0 / TILE_SIZE;
            uint32_t ty0 = iy0 / TILE_SIZE;
            uint32_t tx1 = (ix1 - 1U) / TILE_SIZE;
            uint32_t ty1 = (iy1 - 1U) / TILE_SIZE;
            if (tx1 >= tiles_x) { tx1 = tiles_x - 1U; }
            if (ty1 >= tiles_y) { ty1 = tiles_y - 1U; }
            if (has_dirty) {
                if (tx1 < dtx0 || tx0 > dtx1 || ty1 < dty0 || ty0 > dty1) {
                    ranges[(size_t)ci * 4U] = UINT16_MAX;
                    continue;
                }
                if (tx0 < dtx0) { tx0 = dtx0; }
                if (tx1 > dtx1) { tx1 = dtx1; }
                if (ty0 < dty0) { ty0 = dty0; }
                if (ty1 > dty1) { ty1 = dty1; }
            }
            if (cmd->kind == GPUI_PRIM_QUAD) {
                const gpui_quad_t *q = &scene->quads[cmd->index];
                if (q->bounds.w >= min_tile_w && q->bounds.h >= min_tile_h) {
                    has_large_quad = true;
                    if ((q->bg_rgba >> 24U) == 255U) {
                        has_opaque_cover = true;
                    }
                }
            }
            uint16_t *box = &ranges[(size_t)ci * 4U];
            box[0] = (uint16_t)ix0;
            box[1] = (uint16_t)iy0;
            box[2] = (uint16_t)ix1;
            box[3] = (uint16_t)iy1;
            total_refs += (uint64_t)(tx1 - tx0 + 1U) * (uint64_t)(ty1 - ty0 + 1U);
            for (uint32_t ty = ty0; ty <= ty1; ++ty) {
                uint32_t row_off = ty * tiles_x;
                for (uint32_t tx = tx0; tx <= tx1; ++tx) {
                    r->tile_counts[row_off + tx] += 1U;
                }
            }
        }
    }

    if (total_refs > (uint64_t)UINT32_MAX || total_refs > (uint64_t)SIZE_MAX) {
        return GPUI_ERR_OVERFLOW;
    }

    /* Prefix sum into CSR offsets */
    uint32_t acc = 0U;
    if (has_dirty) {
        for (uint32_t ty = dty0; ty <= dty1; ++ty) {
            uint32_t row_off = ty * tiles_x;
            for (uint32_t tx = dtx0; tx <= dtx1; ++tx) {
                uint32_t tid = row_off + tx;
                r->tile_offsets[tid] = acc;
                r->tile_write[tid] = acc;
                acc += r->tile_counts[tid];
            }
            r->tile_offsets[row_off + dtx1 + 1U] = acc;
        }
    } else {
        for (size_t t = 0U; t < num_tiles; ++t) {
            r->tile_offsets[t] = acc;
            r->tile_write[t] = acc;
            acc += r->tile_counts[t];
        }
        r->tile_offsets[num_tiles] = acc;
    }

    if (total_refs > 0U) {
        if (!ensure_tile_cmds_cap(r, (size_t)total_refs)) {
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        /* Pass 2: Bin command indices from cached pixel boxes (4-shift tile derivation) */
        const uint16_t *ranges = r->cmd_ranges;
        if (has_dirty) {
            for (uint32_t ci = 0U; ci < scene->cmd_count; ++ci) {
                const uint16_t *box = &ranges[(size_t)ci * 4U];
                uint16_t ix0 = box[0];
                if (ix0 == UINT16_MAX) {
                    continue;
                }
                uint32_t tx0 = (uint32_t)ix0 / TILE_SIZE;
                uint32_t ty0 = (uint32_t)box[1] / TILE_SIZE;
                uint32_t tx1 = (uint32_t)(box[2] - 1U) / TILE_SIZE;
                uint32_t ty1 = (uint32_t)(box[3] - 1U) / TILE_SIZE;
                if (tx0 < dtx0) { tx0 = dtx0; }
                if (tx1 > dtx1) { tx1 = dtx1; }
                if (ty0 < dty0) { ty0 = dty0; }
                if (ty1 > dty1) { ty1 = dty1; }
                for (uint32_t ty = ty0; ty <= ty1; ++ty) {
                    uint32_t row_off = ty * tiles_x;
                    for (uint32_t tx = tx0; tx <= tx1; ++tx) {
                        uint32_t tile_id = row_off + tx;
                        r->tile_cmds[r->tile_write[tile_id]++] = ci;
                    }
                }
            }
        } else {
            for (uint32_t ci = 0U; ci < scene->cmd_count; ++ci) {
                const uint16_t *box = &ranges[(size_t)ci * 4U];
                uint16_t ix0 = box[0];
                if (ix0 == UINT16_MAX) {
                    continue;
                }
                uint32_t tx0 = (uint32_t)ix0 / TILE_SIZE;
                uint32_t ty0 = (uint32_t)box[1] / TILE_SIZE;
                uint32_t tx1 = (uint32_t)(box[2] - 1U) / TILE_SIZE;
                uint32_t ty1 = (uint32_t)(box[3] - 1U) / TILE_SIZE;
                if (tx1 >= tiles_x) { tx1 = tiles_x - 1U; }
                if (ty1 >= tiles_y) { ty1 = tiles_y - 1U; }
                for (uint32_t ty = ty0; ty <= ty1; ++ty) {
                    uint32_t row_off = ty * tiles_x;
                    for (uint32_t tx = tx0; tx <= tx1; ++tx) {
                        uint32_t tile_id = row_off + tx;
                        r->tile_cmds[r->tile_write[tile_id]++] = ci;
                    }
                }
            }
        }
    }

    /* Pass 3: Rasterize ONLY dirty tiles using ONLY their binned commands
     * (dynamic parallel tile-row dispatch for non-trivial full frames; zero-wakeup inline for dirty/empty frames) */
    sw_corner_cache_t *main_cache = (r->corner_caches != nullptr && r->corner_cache_count > 0U)
        ? &r->corner_caches[0] : nullptr;
#if GPUI_SW_PARALLEL
    bool use_parallel = (r->worker_count > 0U && tiles_y >= 4U && !has_dirty && total_refs >= 64U);
    if (use_parallel) {
        pthread_mutex_lock(&r->pool_mu);
        r->cur_scene = scene;
        r->cur_simd = simd;
        r->cur_clear_premul = clear_premul;
        r->cur_atlas = glyph_atlas;
        r->cur_atlas_w = atlas_w;
        r->cur_atlas_h = atlas_h;
        r->cur_has_opaque_cover = has_opaque_cover;
        r->cur_has_large_quad = has_large_quad;
        r->workers_active = r->worker_count;
        r->workers_finished = 0U;
        atomic_store_explicit(&r->next_tile_row, 0U, memory_order_relaxed);
        r->job_gen += 1U;
        pthread_cond_broadcast(&r->pool_cv_work);
        pthread_mutex_unlock(&r->pool_mu);

        for (;;) {
            uint32_t ty = atomic_fetch_add_explicit(&r->next_tile_row, 1U, memory_order_relaxed);
            if (ty >= tiles_y) {
                break;
            }
            rasterize_tile_row(r, ty, 0U, tiles_x, scene, clear_premul, glyph_atlas, atlas_w, atlas_h, simd,
                               main_cache, has_opaque_cover, has_large_quad, &drawn, &skipped, &pixels_shaded);
        }

        pthread_mutex_lock(&r->pool_mu);
        while (r->workers_finished < r->workers_active) {
            pthread_cond_wait(&r->pool_cv_done, &r->pool_mu);
        }
        pthread_mutex_unlock(&r->pool_mu);

        for (uint32_t i = 1U; i <= r->worker_count; ++i) {
            drawn += r->slot_stats[i].drawn;
            skipped += r->slot_stats[i].skipped;
            pixels_shaded += r->slot_stats[i].pixels_shaded;
        }
    } else
#endif
    {
        if (has_dirty) {
            skipped += dty0 * tiles_x;
            for (uint32_t ty = dty0; ty <= dty1; ++ty) {
                rasterize_tile_row(r, ty, dtx0, dtx1 + 1U, scene, clear_premul, glyph_atlas, atlas_w, atlas_h, simd,
                                   main_cache, has_opaque_cover, has_large_quad, &drawn, &skipped, &pixels_shaded);
            }
            skipped += (tiles_y - 1U - dty1) * tiles_x;
        } else {
            for (uint32_t ty = 0U; ty < tiles_y; ++ty) {
                rasterize_tile_row(r, ty, 0U, tiles_x, scene, clear_premul, glyph_atlas, atlas_w, atlas_h, simd,
                                   main_cache, has_opaque_cover, has_large_quad, &drawn, &skipped, &pixels_shaded);
            }
        }
    }

    uint64_t t1 = gpui_time_now_ns();
    r->stats.frames_rendered += 1U;
    r->stats.last_draw_calls = scene->batch_count;
    r->stats.last_tiles_drawn = drawn;
    r->stats.last_tiles_skipped = skipped;
    r->stats.last_pixels_shaded = pixels_shaded;
    r->stats.last_render_ms = (double)(t1 - t0) / 1e6;
    return GPUI_OK;
}

const uint32_t *gpui_renderer_framebuffer(const gpui_renderer_t *r, uint32_t *out_w, uint32_t *out_h) {
    if (r == nullptr || r->device_state != DEV_HEALTHY) {
        return nullptr;
    }
    if (out_w != nullptr) { *out_w = r->width; }
    if (out_h != nullptr) { *out_h = r->height; }
    return r->framebuffer;
}

uint64_t gpui_renderer_framebuffer_hash(const gpui_renderer_t *r) {
    if (r == nullptr || r->framebuffer == nullptr) {
        return 0U;
    }
    return gpui_hash_bytes(r->framebuffer, r->fb_bytes);
}

gpui_render_stats_t gpui_renderer_stats(const gpui_renderer_t *r) {
    gpui_render_stats_t s = {0};
    if (r != nullptr) {
        s = r->stats;
    }
    return s;
}

uint64_t gpui_framebuffer_diff(
    const uint32_t *a,
    const uint32_t *b,
    uint32_t width,
    uint32_t height,
    uint8_t channel_tolerance) {
    if (a == nullptr || b == nullptr) {
        return (uint64_t)width * (uint64_t)height;
    }
    uint64_t diffs = 0U;
    size_t n = (size_t)width * (size_t)height;
    for (size_t i = 0U; i < n; ++i) {
        uint32_t pa = a[i];
        uint32_t pb = b[i];
        if (pa == pb) {
            continue;
        }
        bool exceeds = false;
        for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
            int32_t ca = (int32_t)((pa >> shift) & 0xFFU);
            int32_t cb = (int32_t)((pb >> shift) & 0xFFU);
            int32_t d = ca > cb ? (ca - cb) : (cb - ca);
            if (d > (int32_t)channel_tolerance) {
                exceeds = true;
                break;
            }
        }
        if (exceeds) {
            diffs += 1U;
        }
    }
    return diffs;
}

gpui_status_t gpui_renderer_save_png(const gpui_renderer_t *r, const char *filepath) {
    if (r == nullptr || filepath == nullptr || r->framebuffer == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
#if GPUI_HAS_LIBPNG
    FILE *fp = fopen(filepath, "wb");
    if (!fp) {
        return GPUI_ERR_IO;
    }
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) {
        fclose(fp);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_write_struct(&png, nullptr);
        fclose(fp);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return GPUI_ERR_IO;
    }
    png_init_io(png, fp);
    png_set_IHDR(
        png, info, r->width, r->height, 8,
        PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
        PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);

    for (uint32_t y = 0U; y < r->height; ++y) {
        const uint8_t *row_ptr = (const uint8_t *)(r->framebuffer + ((size_t)y * r->width));
        png_write_row(png, (png_const_bytep)row_ptr);
    }
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
    return GPUI_OK;
#else
    FILE *fp = fopen(filepath, "wb");
    if (!fp) {
        return GPUI_ERR_IO;
    }
    fprintf(fp, "P6\n%u %u\n255\n", r->width, r->height);
    for (size_t i = 0U; i < (size_t)r->width * (size_t)r->height; ++i) {
        uint32_t p = r->framebuffer[i];
        uint8_t rgb[3] = {(uint8_t)(p & 0xFFU), (uint8_t)((p >> 8U) & 0xFFU), (uint8_t)((p >> 16U) & 0xFFU)};
        (void)fwrite(rgb, 1U, 3U, fp);
    }
    fclose(fp);
    return GPUI_OK;
#endif
}
