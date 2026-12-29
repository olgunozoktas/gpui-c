#include "gpui/memory.h"
#include "gpui/simd.h"
#include "bench_common.h"

#include <string.h>

static const char *level_tag(gpui_simd_level_t lv) {
    switch (lv) {
        case GPUI_SIMD_LEVEL_SCALAR: return "Scalar";
        case GPUI_SIMD_LEVEL_SSE42: return "SSE4.2";
        case GPUI_SIMD_LEVEL_AVX2: return "AVX2";
        case GPUI_SIMD_LEVEL_AVX512: return "AVX512";
        case GPUI_SIMD_LEVEL_NEON: return "NEON";
        case GPUI_SIMD_LEVEL_WASM128: return "WASM128";
    }
    return "Other";
}

int main(void) {
    const size_t PIXELS = 1920U * 1080U;
    const size_t RECTS = 100000U;
    const size_t RUNS = 100U;
    double samples[100];

    gpui_allocator_t alloc = gpui_allocator_system();
    const size_t RECTS_ALLOC = (RECTS + 63U) & ~(size_t)63U;
    uint32_t *fb = (uint32_t *)alloc.alloc(alloc.ctx, PIXELS * sizeof(uint32_t), 64U);
    float *rx = (float *)alloc.alloc(alloc.ctx, RECTS_ALLOC * sizeof(float), 64U);
    float *ry = (float *)alloc.alloc(alloc.ctx, RECTS_ALLOC * sizeof(float), 64U);
    float *rw = (float *)alloc.alloc(alloc.ctx, RECTS_ALLOC * sizeof(float), 64U);
    float *rh = (float *)alloc.alloc(alloc.ctx, RECTS_ALLOC * sizeof(float), 64U);
    uint8_t *mask = (uint8_t *)alloc.alloc(alloc.ctx, RECTS_ALLOC, 64U);
    uint8_t *utf8 = (uint8_t *)alloc.alloc(alloc.ctx, 1024U * 1024U, 64U);
    memset(fb, 0x40, PIXELS * sizeof(uint32_t));
    memset(utf8, 'A', 1024U * 1024U);
    for (size_t i = 0U; i < RECTS; ++i) {
        rx[i] = (float)(i % 1920U);
        ry[i] = (float)(i % 1080U);
        rw[i] = 48.0f;
        rh[i] = 32.0f;
    }

    uint32_t solid = gpui_rgba8_premultiply(gpui_rgba8(59U, 130U, 246U, 140U));
    const gpui_simd_level_t levels[] = {
        GPUI_SIMD_LEVEL_SCALAR, GPUI_SIMD_LEVEL_SSE42, GPUI_SIMD_LEVEL_AVX2, GPUI_SIMD_LEVEL_AVX512, GPUI_SIMD_LEVEL_NEON
    };

    for (size_t li = 0U; li < 5U; ++li) {
        if (!gpui_simd_level_supported(levels[li])) { continue; }
        const gpui_simd_ops_t *ops = gpui_simd_get_for_level(levels[li]);
        char label[64];

        /* 1080p Alpha Blend */
        for (size_t w = 0U; w < 5U; ++w) { ops->blend_solid_rgba8(fb, solid, PIXELS); }
        for (size_t r = 0U; r < RUNS; ++r) {
            uint64_t t0 = gpui_time_now_ns();
            ops->blend_solid_rgba8(fb, solid, PIXELS);
            uint64_t t1 = gpui_time_now_ns();
            bench_do_not_optimize_u64(fb[r]);
            samples[r] = (double)(t1 - t0) / 1e3;
        }
        snprintf(label, sizeof(label), "SIMD Blend 1080p [%s]", level_tag(ops->level));
        bench_print(label, bench_compute_stats(samples, RUNS));

        /* 100K SoA Hit Test */
        for (size_t w = 0U; w < 5U; ++w) { ops->hit_test_rects_soa(rx, ry, rw, rh, RECTS, 500.0f, 500.0f, mask); }
        for (size_t r = 0U; r < RUNS; ++r) {
            uint64_t t0 = gpui_time_now_ns();
            ops->hit_test_rects_soa(rx, ry, rw, rh, RECTS, 500.0f, 500.0f, mask);
            uint64_t t1 = gpui_time_now_ns();
            bench_do_not_optimize_u64(mask[r]);
            samples[r] = (double)(t1 - t0) / 1e3;
        }
        snprintf(label, sizeof(label), "SIMD HitTest 100K [%s]", level_tag(ops->level));
        bench_print(label, bench_compute_stats(samples, RUNS));

        /* 1MB UTF-8 Validate */
        for (size_t w = 0U; w < 5U; ++w) { (void)ops->validate_utf8(utf8, 1024U * 1024U); }
        for (size_t r = 0U; r < RUNS; ++r) {
            uint64_t t0 = gpui_time_now_ns();
            bool ok = ops->validate_utf8(utf8, 1024U * 1024U);
            uint64_t t1 = gpui_time_now_ns();
            bench_do_not_optimize_u64(ok ? 1U : 0U);
            samples[r] = (double)(t1 - t0) / 1e3;
        }
        snprintf(label, sizeof(label), "SIMD UTF-8 1MB [%s]", level_tag(ops->level));
        bench_print(label, bench_compute_stats(samples, RUNS));
    }

    alloc.free(alloc.ctx, fb, PIXELS * sizeof(uint32_t));
    alloc.free(alloc.ctx, rx, RECTS_ALLOC * sizeof(float));
    alloc.free(alloc.ctx, ry, RECTS_ALLOC * sizeof(float));
    alloc.free(alloc.ctx, rw, RECTS_ALLOC * sizeof(float));
    alloc.free(alloc.ctx, rh, RECTS_ALLOC * sizeof(float));
    alloc.free(alloc.ctx, mask, RECTS_ALLOC);
    alloc.free(alloc.ctx, utf8, 1024U * 1024U);
    return 0;
}
