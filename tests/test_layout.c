#include "gpui/layout.h"
#include "test_framework.h"

static void test_flexbox_and_grid(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_layout_engine_t *le = gpui_layout_create(64U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(le != nullptr);

    gpui_layout_style_t root_s = gpui_layout_style_default();
    root_s.flex_dir = GPUI_FLEX_ROW;
    root_s.gap_x = 10.0f;
    root_s.padding = (gpui_edges_t){10.0f, 10.0f, 10.0f, 10.0f};
    gpui_layout_id_t root = 0U, c1 = 0U, c2 = 0U;
    TEST_ASSERT(gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &root_s, &root) == GPUI_OK);

    gpui_layout_style_t s1 = gpui_layout_style_default();
    s1.width = 100.0f;
    TEST_ASSERT(gpui_layout_add_node(le, root, &s1, &c1) == GPUI_OK);

    gpui_layout_style_t s2 = gpui_layout_style_default();
    s2.flex_grow = 1.0f;
    TEST_ASSERT(gpui_layout_add_node(le, root, &s2, &c2) == GPUI_OK);

    TEST_ASSERT(gpui_layout_compute(le, root, 400.0f, 200.0f) == GPUI_OK);
    gpui_rect_f_t r1 = gpui_layout_get_rect(le, c1);
    gpui_rect_f_t r2 = gpui_layout_get_rect(le, c2);
    TEST_ASSERT_NEAR_F(r1.x, 10.0f, 0.01f);
    TEST_ASSERT_NEAR_F(r1.w, 100.0f, 0.01f);
    TEST_ASSERT_NEAR_F(r1.h, 180.0f, 0.01f);
    TEST_ASSERT_NEAR_F(r2.x, 120.0f, 0.01f);
    TEST_ASSERT_NEAR_F(r2.w, 270.0f, 0.01f);

    /* Second compute with identical constraints -> 0 nodes recomputed! */
    TEST_ASSERT(gpui_layout_compute(le, root, 400.0f, 200.0f) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_computed_nodes, 0U);
    TEST_ASSERT(gpui_layout_stats(le).last_pruned_subtrees >= 1U);

    gpui_layout_destroy(le);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_incremental_dirty_pruning_100k(void) {
    gpui_allocator_t a = gpui_allocator_system();
    const uint32_t TOTAL = 100001U;
    gpui_layout_engine_t *le = gpui_layout_create(TOTAL, a);
    TEST_ASSERT(le != nullptr);

    gpui_layout_style_t root_s = gpui_layout_style_default();
    root_s.flex_dir = GPUI_FLEX_COL;
    gpui_layout_id_t root = 0U;
    TEST_ASSERT(gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &root_s, &root) == GPUI_OK);

    /* 100 groups of 999 leaves = 100,000 child nodes */
    gpui_layout_id_t sample_leaf = 0U;
    for (uint32_t g = 0U; g < 100U; ++g) {
        gpui_layout_style_t gs = gpui_layout_style_default();
        gs.height = 40.0f;
        gpui_layout_id_t grp = 0U;
        TEST_ASSERT(gpui_layout_add_node(le, root, &gs, &grp) == GPUI_OK);
        for (uint32_t i = 0U; i < 999U; ++i) {
            gpui_layout_style_t ls = gpui_layout_style_default();
            ls.width = 20.0f;
            gpui_layout_id_t leaf = 0U;
            TEST_ASSERT(gpui_layout_add_node(le, grp, &ls, &leaf) == GPUI_OK);
            if (g == 50U && i == 500U) {
                sample_leaf = leaf;
            }
        }
    }

    TEST_ASSERT(gpui_layout_compute(le, root, 1920.0f, 1080.0f) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_computed_nodes, TOTAL);

    /* Mutate ONE leaf: only its parent group (~1000 nodes) should recompute, 99 groups pruned! */
    gpui_layout_style_t mod = gpui_layout_style_default();
    mod.width = 35.0f;
    TEST_ASSERT(gpui_layout_set_style(le, sample_leaf, &mod) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 1920.0f, 1080.0f) == GPUI_OK);
    gpui_layout_stats_t st = gpui_layout_stats(le);
    printf("  100K incremental edit: computed=%llu pruned=%llu\n",
           (unsigned long long)st.last_computed_nodes, (unsigned long long)st.last_pruned_subtrees);
    TEST_ASSERT(st.last_computed_nodes <= 1050U);
    TEST_ASSERT(st.last_pruned_subtrees >= 99U);

    gpui_layout_destroy(le);
}

int main(void) {
    printf("=== test_layout ===\n");
    RUN_TEST(test_flexbox_and_grid);
    RUN_TEST(test_incremental_dirty_pruning_100k);
    TEST_SUMMARY();
}
