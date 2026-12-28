#include "gpui/gpui.h"

#include <stdio.h>

int main(void) {
    /* Stress driver: 100,000 layout nodes + 1,000,000 virtualized list items */
    gpui_layout_engine_t *le = gpui_layout_create(100001U, gpui_allocator_system());
    gpui_layout_style_t root_s = gpui_layout_style_default();
    root_s.flex_dir = GPUI_FLEX_COL;
    gpui_layout_id_t root = 0U;
    (void)gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &root_s, &root);

    gpui_layout_id_t target = 0U;
    for (uint32_t g = 0U; g < 100U; ++g) {
        gpui_layout_style_t gs = gpui_layout_style_default();
        gs.height = 32.0f;
        gpui_layout_id_t grp = 0U;
        (void)gpui_layout_add_node(le, root, &gs, &grp);
        for (uint32_t i = 0U; i < 999U; ++i) {
            gpui_layout_style_t ls = gpui_layout_style_default();
            ls.width = 16.0f;
            gpui_layout_id_t leaf = 0U;
            (void)gpui_layout_add_node(le, grp, &ls, &leaf);
            if (g == 42U && i == 42U) {
                target = leaf;
            }
        }
    }

    uint64_t t0 = gpui_time_now_ns();
    (void)gpui_layout_compute(le, root, 3840.0f, 2160.0f);
    uint64_t t1 = gpui_time_now_ns();

    gpui_layout_style_t mod = gpui_layout_style_default();
    mod.width = 24.0f;
    (void)gpui_layout_set_style(le, target, &mod);
    uint64_t t2 = gpui_time_now_ns();
    (void)gpui_layout_compute(le, root, 3840.0f, 2160.0f);
    uint64_t t3 = gpui_time_now_ns();

    gpui_virtual_list_t vl;
    (void)gpui_vlist_init(&vl, 1000000U, 28.0, 1080.0f, 5U, gpui_allocator_system());
    uint64_t t4 = gpui_time_now_ns();
    gpui_vlist_scroll_to(&vl, 14000000.0);
    gpui_visible_range_t vr = gpui_vlist_visible_range(&vl);
    uint64_t t5 = gpui_time_now_ns();

    printf("100K layout full: %.3f ms | incremental 1-node edit: %.4f ms (pruned=%llu)\n",
           (double)(t1 - t0) / 1e6, (double)(t3 - t2) / 1e6,
           (unsigned long long)gpui_layout_stats(le).last_pruned_subtrees);
    printf("1M virtual list scroll+query: %.4f us (visible=[%zu..%zu))\n",
           (double)(t5 - t4) / 1e3, vr.start_index, vr.end_index);

    gpui_vlist_destroy(&vl);
    gpui_layout_destroy(le);
    return 0;
}
