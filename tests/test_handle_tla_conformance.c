#include "gpui/handle.h"
#include "test_framework.h"

/*
 * Direct conformance test against specs/tla/GenerationalHandle.tla:
 *   MaxSlots = 3, MaxGen = 3
 * Verifies: NoUseAfterFree, LiveHandlesAlwaysValid, NoDoubleFree,
 *           RetiredNeverReused, and Tag Isolation.
 */
static void test_tla_generational_handle_conformance(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_slot_map_t *sm = gpui_slot_map_create(3U, sizeof(uint64_t), GPUI_TAG_ENTITY, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(sm != nullptr);
    gpui_slot_map_set_max_gen_for_test(sm, 3U);

    gpui_handle_t issued[16];
    size_t issued_n = 0U;

    /* Cycle slot 0 through generations 1 -> 2 -> 3 -> Retired */
    for (uint32_t gen = 1U; gen <= 3U; ++gen) {
        uint64_t val = 100ULL + gen;
        gpui_handle_t h = GPUI_HANDLE_INVALID;
        TEST_ASSERT(gpui_slot_map_insert(sm, &val, &h) == GPUI_OK);
        TEST_ASSERT(gpui_slot_map_is_valid(sm, h));
        TEST_ASSERT_EQ_U64(gpui_handle_gen(h), gen);
        TEST_ASSERT_EQ_U64(*(const uint64_t *)gpui_slot_map_get(sm, h), val);

        /* Verify every previously freed handle remains invalid (NoUseAfterFree) */
        for (size_t k = 0U; k < issued_n; ++k) {
            TEST_ASSERT(!gpui_slot_map_is_valid(sm, issued[k]));
            TEST_ASSERT(gpui_slot_map_get(sm, issued[k]) == nullptr);
            TEST_ASSERT(gpui_slot_map_remove(sm, issued[k]) == GPUI_ERR_INVALID_HANDLE);
        }

        TEST_ASSERT(gpui_slot_map_remove(sm, h) == GPUI_OK);
        /* Double free must fail */
        TEST_ASSERT(gpui_slot_map_remove(sm, h) == GPUI_ERR_INVALID_HANDLE);
        TEST_ASSERT(!gpui_slot_map_is_valid(sm, h));
        issued[issued_n++] = h;
    }

    /* Slot 0 is now permanently retired; only 2 slots remain usable */
    TEST_ASSERT_EQ_U64(gpui_slot_map_retired_count(sm), 1U);
    gpui_handle_t a = 0U, b = 0U, c = 0U;
    uint64_t v = 42ULL;
    TEST_ASSERT(gpui_slot_map_insert(sm, &v, &a) == GPUI_OK);
    TEST_ASSERT(gpui_slot_map_insert(sm, &v, &b) == GPUI_OK);
    TEST_ASSERT(gpui_slot_map_insert(sm, &v, &c) == GPUI_ERR_CAPACITY_EXCEEDED);

    /* Wrong type tag must be rejected */
    gpui_handle_t forged = gpui_handle_pack(gpui_handle_index(a), gpui_handle_gen(a), GPUI_TAG_TEXTURE);
    TEST_ASSERT(!gpui_slot_map_is_valid(sm, forged));

    gpui_slot_map_destroy(sm);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    printf("=== test_handle_tla_conformance ===\n");
    RUN_TEST(test_tla_generational_handle_conformance);
    TEST_SUMMARY();
}
