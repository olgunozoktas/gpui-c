#include "gpui/layout.h"
#include "bench_common.h"

static void run_layout_scale(uint32_t groups, uint32_t leaves_per_group, const char *tag) {
    const uint32_t total = 1U + groups + groups * leaves_per_group;
    gpui_layout_engine_t *le = gpui_layout_create(total, gpui_allocator_system());

    gpui_layout_style_t root_s = gpui_layout_style_default();
    root_s.flex_dir = GPUI_FLEX_COL;
    gpui_layout_id_t root = 0U;
    (void)gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &root_s, &root);

    gpui_layout_id_t target = 0U;
    for (uint32_t g = 0U; g < groups; ++g) {
        gpui_layout_style_t gs = gpui_layout_style_default();
        gs.height = 36.0f;
        gpui_layout_id_t grp = 0U;
        (void)gpui_layout_add_node(le, root, &gs, &grp);
        for (uint32_t i = 0U; i < leaves_per_group; ++i) {
            gpui_layout_style_t ls = gpui_layout_style_default();
            ls.width = 24.0f;
            gpui_layout_id_t leaf = 0U;
            (void)gpui_layout_add_node(le, grp, &ls, &leaf);
            if (g == groups / 2U && i == leaves_per_group / 2U) {
                target = leaf;
            }
        }
    }

    const size_t RUNS = 100U;
    double samples[100];
    char label[64];

    /* Full recompute (force root dirty each iteration) */
    for (size_t w = 0U; w < 5U; ++w) {
        (void)gpui_layout_mark_dirty(le, root);
        (void)gpui_layout_compute(le, root, 1920.0f, 1080.0f);
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        (void)gpui_layout_compute(le, root, 1920.0f + (float)(r & 1U), 1080.0f);
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_layout_compute(le, root, 1920.0f + (float)((r + 1U) & 1U), 1080.0f);
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64((uint64_t)gpui_layout_get_rect(le, target).x);
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    snprintf(label, sizeof(label), "Layout FULL %s", tag);
    bench_print(label, bench_compute_stats(samples, RUNS));

    /* Incremental single-leaf mutation */
    (void)gpui_layout_compute(le, root, 1920.0f, 1080.0f);
    for (size_t w = 0U; w < 5U; ++w) {
        gpui_layout_style_t mod = gpui_layout_style_default();
        mod.width = 24.0f + (float)(w & 7U);
        (void)gpui_layout_set_style(le, target, &mod);
        (void)gpui_layout_compute(le, root, 1920.0f, 1080.0f);
    }
    for (size_t r = 0U; r < RUNS; ++r) {
        gpui_layout_style_t mod = gpui_layout_style_default();
        mod.width = 24.0f + (float)(r & 7U);
        (void)gpui_layout_set_style(le, target, &mod);
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_layout_compute(le, root, 1920.0f, 1080.0f);
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64((uint64_t)gpui_layout_get_rect(le, target).w);
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    snprintf(label, sizeof(label), "Layout INCR 1-node %s", tag);
    bench_print(label, bench_compute_stats(samples, RUNS));

    gpui_layout_destroy(le);
}

int main(void) {
    run_layout_scale(20U, 50U, "1K nodes");
    run_layout_scale(100U, 100U, "10K nodes");
    run_layout_scale(200U, 500U, "100K nodes");
    return 0;
}
