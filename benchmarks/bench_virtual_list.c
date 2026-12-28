#include "gpui/kit.h"
#include "bench_common.h"

int main(void) {
    const size_t ITEMS = 1000000U;
    const size_t RUNS = 500U;
    double samples[500];

    gpui_virtual_list_t vl;
    (void)gpui_vlist_init(&vl, ITEMS, 28.0, 1080.0f, 5U, gpui_allocator_system());

    /* Random variable heights across 10,000 items */
    for (size_t i = 0U; i < 10000U; ++i) {
        (void)gpui_vlist_set_item_height(&vl, i * 97U, 24.0 + (double)(i % 60U));
    }

    /* Scroll + visible range query over 1,000,000 variable-height items */
    for (size_t w = 0U; w < 20U; ++w) {
        gpui_vlist_scroll_to(&vl, (double)(w * 10000U));
        (void)gpui_vlist_visible_range(&vl);
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        double off = (double)((r * 137191U) % 25000000U);
        uint64_t t0 = gpui_time_now_ns();
        gpui_vlist_scroll_to(&vl, off);
        gpui_visible_range_t vr = gpui_vlist_visible_range(&vl);
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64(vr.start_index + vr.end_index);
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("VirtualList: 1M var-height scroll", bench_compute_stats(samples, RUNS));

    /* Dynamic item height mutation O(log N) */
    for (size_t w = 0U; w < 20U; ++w) {
        (void)gpui_vlist_set_item_height(&vl, (w * 1997U) % ITEMS, 30.0);
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        size_t idx = (r * 1997U) % ITEMS;
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_vlist_set_item_height(&vl, idx, 32.0 + (double)(r & 31U));
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64((uint64_t)gpui_fenwick_total(&vl.heights));
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("VirtualList: 1M height update O(logN)", bench_compute_stats(samples, RUNS));

    gpui_vlist_destroy(&vl);
    return 0;
}
