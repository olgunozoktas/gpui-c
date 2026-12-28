#include "gpui/gpui.h"
#include "../bench_common.h"

int main(void) {
    printf("=== GPUI-C Matching Head-to-Head Benchmarks (GCC 13 -O3 -DNDEBUG) ===\n");
    gpui_allocator_t sys = gpui_allocator_system();

    /* 2. GPUI-C EntityStore create+destroy 10K * 64B (generational inline store) */
    {
        gpui_entity_store_t *es = gpui_entity_store_create(10000U, sys);
        gpui_handle_t *handles = (gpui_handle_t *)malloc(10000U * sizeof(gpui_handle_t));
        uint64_t payload[8] = {0};
        double samples[100];
        for (size_t w = 0U; w < 5U; ++w) {
            for (size_t i = 0U; i < 10000U; ++i) {
                payload[0] = i;
                (void)gpui_entity_create(es, 1U, sizeof(payload), payload, nullptr, nullptr, &handles[i]);
            }
            for (size_t i = 0U; i < 10000U; ++i) { (void)gpui_entity_destroy(es, handles[i]); }
        }
        for (size_t r = 0U; r < 100U; ++r) {
            uint64_t t0 = gpui_time_now_ns();
            for (size_t i = 0U; i < 10000U; ++i) {
                payload[0] = i;
                (void)gpui_entity_create(es, 1U, sizeof(payload), payload, nullptr, nullptr, &handles[i]);
            }
            bench_do_not_optimize_u64(handles[9999]);
            for (size_t i = 0U; i < 10000U; ++i) { (void)gpui_entity_destroy(es, handles[i]); }
            uint64_t t1 = gpui_time_now_ns();
            samples[r] = (double)(t1 - t0) / 1e3;
        }
        bench_print("GPUI-C EntityStore 10K*64B+destroy", bench_compute_stats(samples, 100U));
        free(handles);
        gpui_entity_store_destroy(es);
    }
    return 0;
}
