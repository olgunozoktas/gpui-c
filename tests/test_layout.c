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

static void test_flex_resize_constraints(void) {
    gpui_layout_engine_t *le = gpui_layout_create(4U, gpui_allocator_system());
    TEST_ASSERT(le != nullptr);
    gpui_layout_id_t root, first, second;
    gpui_layout_style_t container = gpui_layout_style_default();
    container.gap_x = 3.0f;
    gpui_layout_style_t item = gpui_layout_style_default();
    item.width = 25.0f;
    TEST_ASSERT(gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &container, &root) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(le, root, &item, &first) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(le, root, &item, &second) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 100.0f, 40.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 30.0f, 40.0f) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_computed_nodes, 1U);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_cache_hits, 2U);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_pruned_subtrees, 2U);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, root).w, 30.0f, 0.001f);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).x, 28.0f, 0.001f);

    /* Cross-axis stretch, independent layouts and dirty siblings invalidate reuse. */
    TEST_ASSERT(gpui_layout_compute(le, root, 100.0f, 60.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).h, 60.0f, 0.001f);
    TEST_ASSERT(gpui_layout_compute(le, second, 10.0f, 10.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 120.0f, 60.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).x, 28.0f, 0.001f);
    item.width = 30.0f;
    TEST_ASSERT(gpui_layout_set_style(le, first, &item) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 130.0f, 60.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).x, 33.0f, 0.001f);

    container.justify_content = GPUI_JUSTIFY_END;
    TEST_ASSERT(gpui_layout_set_style(le, root, &container) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 130.0f, 60.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 140.0f, 60.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).x, 115.0f, 0.001f);

    /* In a column the main axis is height. An auto child needs the remaining space. */
    container.flex_dir = GPUI_FLEX_COL;
    container.justify_content = GPUI_JUSTIFY_START;
    item.height = 10.0f;
    TEST_ASSERT(gpui_layout_set_style(le, root, &container) == GPUI_OK);
    TEST_ASSERT(gpui_layout_set_style(le, first, &item) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 140.0f, 60.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 140.0f, 80.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).h, 70.0f, 0.001f);
    TEST_ASSERT(gpui_layout_set_style(le, second, &item) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 140.0f, 80.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 140.0f, 100.0f) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_cache_hits, 2U);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).y, 10.0f, 0.001f);
    gpui_layout_destroy(le);
}

static void test_independent_subtree_invalidates_ancestors(void) {
    gpui_layout_engine_t *le = gpui_layout_create(4U, gpui_allocator_system());
    TEST_ASSERT(le != nullptr);
    gpui_layout_id_t root, group, first, second;
    gpui_layout_style_t item = gpui_layout_style_default();
    item.width = 25.0f;
    TEST_ASSERT(gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, nullptr, &root) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(le, root, nullptr, &group) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(le, group, &item, &first) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(le, group, &item, &second) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 100.0f, 40.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, second, 25.0f, 10.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).x, 0.0f, 0.001f);
    TEST_ASSERT(gpui_layout_compute(le, root, 100.0f, 40.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).x, 25.0f, 0.001f);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, second).h, 40.0f, 0.001f);
    TEST_ASSERT(gpui_layout_compute(le, root, 100.0f, 40.0f) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_layout_stats(le).last_computed_nodes, 0U);
    gpui_layout_destroy(le);
}

static void test_contiguous_vs_interleaved_differential(void) {
    /* Compare a contiguous-leaf tree (takes OPT-07 streaming fast path) against an
       equivalent tree whose leaves are interleaved across two groups (non-contiguous
       linked-list path) across multiple resizes, alignments, and late grandchild insertion. */
    gpui_layout_engine_t *a = gpui_layout_create(64U, gpui_allocator_system());
    gpui_layout_engine_t *b = gpui_layout_create(64U, gpui_allocator_system());
    TEST_ASSERT(a != nullptr && b != nullptr);

    gpui_layout_style_t col = gpui_layout_style_default();
    col.flex_dir = GPUI_FLEX_COL;
    gpui_layout_style_t row_grow = gpui_layout_style_default();
    row_grow.flex_grow = 1.0f;

    gpui_layout_id_t ra, rb, ga1, ga2, gb1, gb2;
    TEST_ASSERT(gpui_layout_add_node(a, GPUI_LAYOUT_INVALID, &col, &ra) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(b, GPUI_LAYOUT_INVALID, &col, &rb) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(a, ra, &row_grow, &ga1) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(b, rb, &row_grow, &gb1) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(b, rb, &row_grow, &gb2) == GPUI_OK);

    gpui_layout_id_t la1[6], la2[6], lb1[6], lb2[6];
    for (uint32_t i = 0U; i < 6U; ++i) {
        gpui_layout_style_t ls = gpui_layout_style_default();
        ls.flex_grow = (float)(i + 1U);
        TEST_ASSERT(gpui_layout_add_node(a, ga1, &ls, &la1[i]) == GPUI_OK);
    }
    TEST_ASSERT(gpui_layout_add_node(a, ra, &row_grow, &ga2) == GPUI_OK);
    for (uint32_t i = 0U; i < 6U; ++i) {
        gpui_layout_style_t ls = gpui_layout_style_default();
        ls.flex_grow = (float)(6U - i);
        TEST_ASSERT(gpui_layout_add_node(a, ga2, &ls, &la2[i]) == GPUI_OK);
    }
    /* Interleave children in B so neither gb1 nor gb2 has contiguous child IDs */
    for (uint32_t i = 0U; i < 6U; ++i) {
        gpui_layout_style_t ls1 = gpui_layout_style_default();
        ls1.flex_grow = (float)(i + 1U);
        gpui_layout_style_t ls2 = gpui_layout_style_default();
        ls2.flex_grow = (float)(6U - i);
        TEST_ASSERT(gpui_layout_add_node(b, gb1, &ls1, &lb1[i]) == GPUI_OK);
        TEST_ASSERT(gpui_layout_add_node(b, gb2, &ls2, &lb2[i]) == GPUI_OK);
    }

    const float sizes[3][2] = {{1200.0f, 800.0f}, {1440.0f, 920.0f}, {960.0f, 640.0f}};
    for (size_t s = 0U; s < 3U; ++s) {
        TEST_ASSERT(gpui_layout_compute(a, ra, sizes[s][0], sizes[s][1]) == GPUI_OK);
        TEST_ASSERT(gpui_layout_compute(b, rb, sizes[s][0], sizes[s][1]) == GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_layout_stats(a).last_computed_nodes, gpui_layout_stats(b).last_computed_nodes);
        for (uint32_t i = 0U; i < 6U; ++i) {
            gpui_rect_f_t r1a = gpui_layout_get_rect(a, la1[i]);
            gpui_rect_f_t r1b = gpui_layout_get_rect(b, lb1[i]);
            gpui_rect_f_t r2a = gpui_layout_get_rect(a, la2[i]);
            gpui_rect_f_t r2b = gpui_layout_get_rect(b, lb2[i]);
            TEST_ASSERT_NEAR_F(r1a.x, r1b.x, 1e-4f);
            TEST_ASSERT_NEAR_F(r1a.y, r1b.y, 1e-4f);
            TEST_ASSERT_NEAR_F(r1a.w, r1b.w, 1e-4f);
            TEST_ASSERT_NEAR_F(r1a.h, r1b.h, 1e-4f);
            TEST_ASSERT_NEAR_F(r2a.x, r2b.x, 1e-4f);
            TEST_ASSERT_NEAR_F(r2a.y, r2b.y, 1e-4f);
            TEST_ASSERT_NEAR_F(r2a.w, r2b.w, 1e-4f);
            TEST_ASSERT_NEAR_F(r2a.h, r2b.h, 1e-4f);
        }
    }

    /* Late grandchild insertion into la1[2] must invalidate ga1's contiguous-leaf flag cleanly */
    gpui_layout_id_t gca, gcb;
    gpui_layout_style_t gcs = gpui_layout_style_default();
    gcs.width = 40.0f;
    gcs.height = 20.0f;
    TEST_ASSERT(gpui_layout_add_node(a, la1[2], &gcs, &gca) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(b, lb1[2], &gcs, &gcb) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(a, ra, 1000.0f, 700.0f) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(b, rb, 1000.0f, 700.0f) == GPUI_OK);
    gpui_rect_f_t rga = gpui_layout_get_rect(a, gca);
    gpui_rect_f_t rgb = gpui_layout_get_rect(b, gcb);
    TEST_ASSERT_NEAR_F(rga.x, rgb.x, 1e-4f);
    TEST_ASSERT_NEAR_F(rga.y, rgb.y, 1e-4f);
    TEST_ASSERT_NEAR_F(rga.w, 40.0f, 1e-4f);
    TEST_ASSERT_NEAR_F(rga.h, 20.0f, 1e-4f);

    gpui_layout_destroy(a);
    gpui_layout_destroy(b);
}

int main(void) {
    printf("=== test_layout ===\n");
    RUN_TEST(test_flexbox_and_grid);
    RUN_TEST(test_incremental_dirty_pruning_100k);
    RUN_TEST(test_flex_resize_constraints);
    RUN_TEST(test_independent_subtree_invalidates_ancestors);
    RUN_TEST(test_contiguous_vs_interleaved_differential);
    TEST_SUMMARY();
}
