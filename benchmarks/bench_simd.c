#include "gpui/simd.h"
#include "bench_common.h"

#include <string.h>

int main(void) {
    const size_t PIXELS = 1920U * 1080U;
    const size_t RECTS = 100000U;
    const size_t RUNS = 100U;
    double samples[100];

    const size_t RECTS_ALLOC = (RECTS + 63U) & ~(size_t)63U;
    uint32_t *fb = (uint32_t *)aligned_alloc(64U, PIXELS * sizeof(uint32_t));
    float *rx = (float *)aligned_alloc(64U, RECTS_ALLOC * sizeof(float));
    float *ry = (float *)aligned_alloc(64U, RECTS_ALLOC * sizeof(float));
    float *rw = (float *)aligned_alloc(64U, RECTS_ALLOC * sizeof(float));
    float *rh = (float *)aligned_alloc(64U, RECTS_ALLOC * sizeof(float));
    uint8_t *mask = (uint8_t *)aligned_alloc(64U, RECTS_ALLOC);
    uint8_t *utf8 = (uint8_t *)aligned_alloc(64U, 1024U * 1024U);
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
        GPUI_SIMD_LEVEL_SCALAR, GPUI_SIMD_LEVEL_SSE42, GPUI_SIMD_LEVEL_AVX2, GPUI_SIMD_LEVEL_AVX512
    };

    for (size_t li = 0U; li < 4U; ++li) {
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
        snprintf(label, sizeof(label), "SIMD Blend 1080p [%s]", ops->level == 0 ? "Scalar" : ops->level == 1 ? "SSE4.2" : ops->level == 2 ? "AVX2" : "AVX512");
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
        snprintf(label, sizeof(label), "SIMD HitTest 100K [%s]", ops->level == 0 ? "Scalar" : ops->level == 1 ? "SSE4.2" : ops->level == 2 ? "AVX2" : "AVX512");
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
        snprintf(label, sizeof(label), "SIMD UTF-8 1MB [%s]", ops->level == 0 ? "Scalar" : ops->level == 1 ? "SSE4.2" : ops->level == 2 ? "AVX2" : "AVX512");
        bench_print(label, bench_compute_stats(samples, RUNS));
    }

    free(fb); free(rx); free(ry); free(rw); free(rh); free(mask); free(utf8);
    return 0;
}
