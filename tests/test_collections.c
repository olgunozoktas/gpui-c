#include "gpui/collections.h"
#include "test_framework.h"

static void test_swiss_hashmap_stress(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_hashmap_t *m = gpui_hashmap_create(16U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(m != nullptr);

    for (uint64_t i = 1U; i <= 5000U; ++i) {
        TEST_ASSERT(gpui_hashmap_put(m, i * 2654435761ULL, i * 10ULL) == GPUI_OK);
    }
    TEST_ASSERT_EQ_U64(gpui_hashmap_len(m), 5000U);

    for (uint64_t i = 1U; i <= 5000U; ++i) {
        uint64_t v = 0U;
        TEST_ASSERT(gpui_hashmap_get(m, i * 2654435761ULL, &v));
        TEST_ASSERT_EQ_U64(v, i * 10ULL);
    }

    /* Delete half -> exercise tombstones & rehash reuse */
    for (uint64_t i = 1U; i <= 2500U; ++i) {
        uint64_t old = 0U;
        TEST_ASSERT(gpui_hashmap_remove(m, i * 2654435761ULL, &old));
        TEST_ASSERT_EQ_U64(old, i * 10ULL);
    }
    TEST_ASSERT_EQ_U64(gpui_hashmap_len(m), 2500U);

    for (uint64_t i = 2501U; i <= 5000U; ++i) {
        uint64_t v = 0U;
        TEST_ASSERT(gpui_hashmap_get(m, i * 2654435761ULL, &v));
        TEST_ASSERT_EQ_U64(v, i * 10ULL);
    }

    gpui_hashmap_destroy(m);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_sparse_set(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_sparse_set_t s;
    TEST_ASSERT(gpui_sparse_set_init(&s, 256U, gpui_debug_allocator_as_base(dbg)) == GPUI_OK);

    TEST_ASSERT(gpui_sparse_set_insert(&s, 10U) == GPUI_OK);
    TEST_ASSERT(gpui_sparse_set_insert(&s, 200U) == GPUI_OK);
    TEST_ASSERT(gpui_sparse_set_insert(&s, 42U) == GPUI_OK);
    TEST_ASSERT(gpui_sparse_set_contains(&s, 200U));
    TEST_ASSERT_EQ_U64(s.count, 3U);

    TEST_ASSERT(gpui_sparse_set_remove(&s, 200U));
    TEST_ASSERT(!gpui_sparse_set_contains(&s, 200U));
    TEST_ASSERT(gpui_sparse_set_contains(&s, 42U));
    TEST_ASSERT_EQ_U64(s.count, 2U);

    gpui_sparse_set_destroy(&s);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_uniform_fenwick_build(void) {
    const double heights[] = {0.0, 0.0625, 24.5, 65536.0, 0.1, 65537.0};
    for (size_t h = 0; h < sizeof heights / sizeof heights[0]; ++h) {
        gpui_fenwick_t ft;
        TEST_ASSERT(gpui_fenwick_init(&ft, 513, heights[h], gpui_allocator_system()) == GPUI_OK);
        double reference[514] = {0};
        for (size_t i = 1; i <= 513; ++i) { reference[i] = heights[h]; }
        for (size_t i = 1; i <= 513; ++i) {
            size_t parent = i + (i & (~i + 1U));
            if (parent <= 513) { reference[parent] += reference[i]; }
            TEST_ASSERT(ft.tree[i] == reference[i]);
            TEST_ASSERT(gpui_fenwick_get(&ft, i - 1) == heights[h]);
        }
        gpui_fenwick_destroy(&ft);
    }
}

static void test_fenwick_1m_variable_heights(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_fenwick_t ft;
    const size_t N = 1000000U;
    TEST_ASSERT(gpui_fenwick_init(&ft, N, 24.0, gpui_debug_allocator_as_base(dbg)) == GPUI_OK);
    TEST_ASSERT(fabs(gpui_fenwick_total(&ft) - 24000000.0) < 1e-3);

    /* Change heights of several items */
    TEST_ASSERT(gpui_fenwick_set(&ft, 0U, 100.0) == GPUI_OK);
    TEST_ASSERT(gpui_fenwick_set(&ft, 500000U, 120.0) == GPUI_OK);
    TEST_ASSERT(fabs(gpui_fenwick_prefix_sum(&ft, 1U) - 100.0) < 1e-6);
    TEST_ASSERT_EQ_U64(gpui_fenwick_find_offset(&ft, 50.0), 0U);
    TEST_ASSERT_EQ_U64(gpui_fenwick_find_offset(&ft, 100.0), 1U);
    TEST_ASSERT_EQ_U64(gpui_fenwick_find_offset(&ft, 100.0 + 24.0 * 499999.0 + 50.0), 500000U);

    gpui_fenwick_destroy(&ft);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_spsc_mpsc_tla_conformance(void) {
    /* Conformance check with specs/tla/SpscMpscQueue.tla (Capacity=4, FIFO, bounds) */
    gpui_allocator_t a = gpui_allocator_system();
    gpui_spsc_queue_t *sq = gpui_spsc_create(4U, a);
    TEST_ASSERT(sq != nullptr);
    uintptr_t out = 0U;
    TEST_ASSERT(!gpui_spsc_pop(sq, &out));
    for (uintptr_t i = 1U; i <= 4U; ++i) {
        TEST_ASSERT(gpui_spsc_push(sq, i));
    }
    TEST_ASSERT(!gpui_spsc_push(sq, 5U)); /* Bounded NoOverflow */
    for (uintptr_t i = 1U; i <= 4U; ++i) {
        TEST_ASSERT(gpui_spsc_pop(sq, &out));
        TEST_ASSERT_EQ_U64(out, i); /* StrictFIFODequeued */
    }
    TEST_ASSERT(!gpui_spsc_pop(sq, &out)); /* NoUnderflow */
    gpui_spsc_destroy(sq);

    gpui_mpsc_queue_t *mq = gpui_mpsc_create(4U, a);
    TEST_ASSERT(mq != nullptr);
    for (uintptr_t i = 10U; i < 14U; ++i) {
        TEST_ASSERT(gpui_mpsc_push(mq, i));
    }
    TEST_ASSERT(!gpui_mpsc_push(mq, 99U));
    for (uintptr_t i = 10U; i < 14U; ++i) {
        TEST_ASSERT(gpui_mpsc_pop(mq, &out));
        TEST_ASSERT_EQ_U64(out, i);
    }
    gpui_mpsc_destroy(mq);
}

int main(void) {
    printf("=== test_collections ===\n");
    RUN_TEST(test_swiss_hashmap_stress);
    RUN_TEST(test_sparse_set);
    RUN_TEST(test_uniform_fenwick_build);
    RUN_TEST(test_fenwick_1m_variable_heights);
    RUN_TEST(test_spsc_mpsc_tla_conformance);
    TEST_SUMMARY();
}
