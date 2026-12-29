#include "gpui/memory.h"
#include "bench_common.h"
#include <string.h>

int main(void) {
    const size_t RUNS = 200U;
    const size_t OBJECTS = 10000U;
    double samples[200];

    /* 1. System malloc/free baseline (10K x 64B allocations + free) */
    void *ptrs[10000];
    for (size_t w = 0U; w < 10U; ++w) {
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = malloc(64U); }
        for (size_t i = 0U; i < OBJECTS; ++i) { free(ptrs[i]); }
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        uint64_t t0 = gpui_time_now_ns();
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = malloc(64U); }
        bench_do_not_optimize_ptr(ptrs[OBJECTS - 1U]);
        for (size_t i = 0U; i < OBJECTS; ++i) { free(ptrs[i]); }
        uint64_t t1 = gpui_time_now_ns();
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Allocator: glibc malloc/free 10K*64B", bench_compute_stats(samples, RUNS));

    /* 2. GPUI-C Bump Arena (ABI call) + O(1) Reset */
    gpui_arena_t arena;
    (void)gpui_arena_init(&arena, 8U * 1024U * 1024U, 2U * 1024U * 1024U);
    for (size_t w = 0U; w < 10U; ++w) {
        gpui_arena_reset(&arena);
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = gpui_arena_alloc(&arena, 64U, 16U); }
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        uint64_t t0 = gpui_time_now_ns();
        gpui_arena_reset(&arena);
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = gpui_arena_alloc(&arena, 64U, 16U); }
        bench_do_not_optimize_ptr(ptrs[OBJECTS - 1U]);
        uint64_t t1 = gpui_time_now_ns();
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Allocator: GPUI Arena (ABI) 10K*64B", bench_compute_stats(samples, RUNS));

    /* 2b. GPUI-C Bump Arena Fast (Inline checked fast path) + O(1) Reset */
    for (size_t w = 0U; w < 10U; ++w) {
        gpui_arena_reset_fast(&arena);
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = gpui_arena_alloc_fast(&arena, 64U, 16U); }
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        uint64_t t0 = gpui_time_now_ns();
        gpui_arena_reset_fast(&arena);
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = gpui_arena_alloc_fast(&arena, 64U, 16U); }
        bench_do_not_optimize_ptr(ptrs[OBJECTS - 1U]);
        uint64_t t1 = gpui_time_now_ns();
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Allocator: GPUI Arena Fast 10K*64B", bench_compute_stats(samples, RUNS));
    /* Match the Rust [u64; 8] alignment and observe only the last pointer. */
    for (unsigned zero = 0; zero < 2; ++zero) {
        for (size_t r = 0; r < RUNS + 10U; ++r) {
            uint64_t t0 = gpui_time_now_ns();
            gpui_arena_reset_fast(&arena);
            void *last = nullptr;
            for (size_t i = 0; i < OBJECTS; ++i) {
                last = gpui_arena_alloc_fast(&arena, 64U, 8U);
                if (GPUI_UNLIKELY(!last)) { return EXIT_FAILURE; }
                if (zero) { memset(last, 0, 64U); }
            }
            bench_do_not_optimize_ptr(last);
            uint64_t t1 = gpui_time_now_ns();
            if (r >= 10U) { samples[r - 10U] = (double)(t1 - t0) / 1e3; }
        }
        bench_print(zero ? "Arena initialized 10K*64B" : "Arena raw 10K*64B",
                    bench_compute_stats(samples, RUNS));
    }
    gpui_arena_destroy(&arena);

    /* 3. GPUI-C Slab Allocator */
    gpui_slab_t *slab = gpui_slab_create(64U, 64U, OBJECTS, gpui_allocator_system());
    for (size_t w = 0U; w < 10U; ++w) {
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = gpui_slab_alloc(slab); }
        for (size_t i = 0U; i < OBJECTS; ++i) { (void)gpui_slab_free(slab, ptrs[i]); }
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        uint64_t t0 = gpui_time_now_ns();
        for (size_t i = 0U; i < OBJECTS; ++i) { ptrs[i] = gpui_slab_alloc(slab); }
        bench_do_not_optimize_ptr(ptrs[OBJECTS - 1U]);
        for (size_t i = 0U; i < OBJECTS; ++i) { (void)gpui_slab_free(slab, ptrs[i]); }
        uint64_t t1 = gpui_time_now_ns();
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Allocator: GPUI Slab 10K*64B+free", bench_compute_stats(samples, RUNS));
    gpui_slab_destroy(slab);
    return 0;
}
