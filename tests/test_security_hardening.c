#include "gpui/gpui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEC_CHECK(c) do { if (!(c)) { fprintf(stderr, "SECURITY CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); abort(); } } while (0)

static int cmp_u32_rows(uint32_t row_a, uint32_t row_b, uint32_t col_idx, void *ctx) {
    (void)col_idx;
    const uint32_t *vals = (const uint32_t *)ctx;
    if (vals[row_a] < vals[row_b]) return -1;
    if (vals[row_a] > vals[row_b]) return 1;
    return 0;
}

static void test_focus_ring(void) {
    gpui_focus_ring_init(nullptr);
    gpui_focus_ring_begin_frame(nullptr);
    SEC_CHECK(gpui_focus_ring_register(nullptr, 1U) == GPUI_ERR_INVALID_ARG);
    SEC_CHECK(gpui_focus_ring_current(nullptr) == 0U);
    SEC_CHECK(!gpui_focus_ring_is_focused(nullptr, 1U));
    SEC_CHECK(gpui_focus_ring_next(nullptr) == 0U);
    SEC_CHECK(gpui_focus_ring_prev(nullptr) == 0U);

    gpui_focus_ring_t ring;
    gpui_focus_ring_init(&ring);
    const uint64_t target = UINT64_C(0x10000000A); /* Same low bits as 10. */
    SEC_CHECK(gpui_focus_ring_register(&ring, 10U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, 30U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_next(&ring) == 10U);
    SEC_CHECK(gpui_focus_ring_next(&ring) == target);

    /* Rebuild in place, then move the focused item to the end. */
    gpui_focus_ring_begin_frame(&ring);
    SEC_CHECK(gpui_focus_ring_register(&ring, 10U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(gpui_focus_ring_register(&ring, 0U) == GPUI_ERR_INVALID_ARG);
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, 30U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_is_focused(&ring, target));
    gpui_focus_ring_begin_frame(&ring);
    SEC_CHECK(gpui_focus_ring_register(&ring, 30U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, 10U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_current(&ring) == target);
    SEC_CHECK(gpui_focus_ring_next(&ring) == 30U);
    SEC_CHECK(gpui_focus_ring_prev(&ring) == target);
    SEC_CHECK(gpui_focus_ring_prev(&ring) == 10U);

    /* Removing the target leaves no focused replacement. */
    gpui_focus_ring_begin_frame(&ring);
    SEC_CHECK(gpui_focus_ring_register(&ring, 30U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(!gpui_focus_ring_is_focused(&ring, 10U));
    SEC_CHECK(gpui_focus_ring_prev(&ring) == target);
    SEC_CHECK(gpui_focus_ring_register(&ring, 10U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_current(&ring) == target);

    gpui_focus_ring_begin_frame(&ring);
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(!gpui_focus_ring_is_focused(&ring, 0U));
    SEC_CHECK(gpui_focus_ring_next(&ring) == 0U);
    SEC_CHECK(gpui_focus_ring_prev(&ring) == 0U);
    gpui_focus_ring_begin_frame(&ring);
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(gpui_focus_ring_next(&ring) == target);

    /* The last slot must still be available when restoring focus. */
    gpui_focus_ring_begin_frame(&ring);
    for (uint64_t id = 1U; id < GPUI_FOCUS_RING_MAX; ++id) {
        SEC_CHECK(gpui_focus_ring_register(&ring, id) == GPUI_OK);
    }
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, GPUI_FOCUS_RING_MAX) == GPUI_ERR_CAPACITY_EXCEEDED);
    SEC_CHECK(gpui_focus_ring_current(&ring) == target);
    SEC_CHECK(gpui_focus_ring_next(&ring) == 1U);
    SEC_CHECK(gpui_focus_ring_prev(&ring) == target);

    /* A full frame without the old target must reject its late return. */
    gpui_focus_ring_begin_frame(&ring);
    for (uint64_t id = 1U; id <= GPUI_FOCUS_RING_MAX; ++id) {
        SEC_CHECK(gpui_focus_ring_register(&ring, id) == GPUI_OK);
    }
    SEC_CHECK(gpui_focus_ring_register(&ring, target) == GPUI_ERR_CAPACITY_EXCEEDED);
    SEC_CHECK(gpui_focus_ring_current(&ring) == 0U);
    SEC_CHECK(gpui_focus_ring_next(&ring) == 1U);
    SEC_CHECK(gpui_focus_ring_prev(&ring) == GPUI_FOCUS_RING_MAX);

    /* Repeated IDs restore the first occurrence and retain both stops. */
    gpui_focus_ring_begin_frame(&ring);
    SEC_CHECK(gpui_focus_ring_register(&ring, GPUI_FOCUS_RING_MAX) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, 10U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, GPUI_FOCUS_RING_MAX) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_register(&ring, 30U) == GPUI_OK);
    SEC_CHECK(gpui_focus_ring_next(&ring) == 10U);
    SEC_CHECK(gpui_focus_ring_next(&ring) == GPUI_FOCUS_RING_MAX);
    SEC_CHECK(gpui_focus_ring_prev(&ring) == 10U);
}

int main(void) {
    gpui_allocator_t sys = gpui_allocator_system();

    /* 1. Checked arithmetic overflow rejection */
    size_t out = 0U;
    SEC_CHECK(gpui_ckd_add_size(&out, SIZE_MAX, 1U) == true);
    SEC_CHECK(gpui_ckd_mul_size(&out, SIZE_MAX / 2U + 2U, 2U) == true);
    SEC_CHECK(gpui_align_up_checked(&out, SIZE_MAX - 8U, 64U) == true);

    /* 2. Inline fast-path arena bounds + overflow rejection */
    gpui_arena_t arena;
    SEC_CHECK(gpui_arena_init(&arena, 128U * 1024U, 64U * 1024U) == GPUI_OK);
    void *p1 = gpui_arena_alloc_fast(&arena, 64U, 16U);
    void *p2 = gpui_arena_alloc_fast(&arena, 64U, 16U);
    SEC_CHECK(p1 != nullptr && p2 != nullptr && p2 != p1);
    SEC_CHECK(((uintptr_t)p1 & 15U) == 0U && ((uintptr_t)p2 & 15U) == 0U);
    SEC_CHECK(gpui_arena_alloc_fast(&arena, SIZE_MAX, 16U) == nullptr);
    SEC_CHECK(gpui_arena_alloc_fast(&arena, 64U, 3U) == nullptr); /* Non-power-of-two align */
    gpui_arena_reset_fast(&arena);
    SEC_CHECK(arena.offset == 0U);
    gpui_arena_destroy(&arena);

    /* 3. Slab double-free & misaligned pointer rejection */
    gpui_slab_t *slab = gpui_slab_create(64U, 64U, 16U, sys);
    SEC_CHECK(slab != nullptr);
    uint8_t *s1 = (uint8_t *)gpui_slab_alloc(slab);
    SEC_CHECK(s1 != nullptr);
    SEC_CHECK(gpui_slab_free(slab, s1 + 8U) == GPUI_ERR_INVALID_ARG); /* Misaligned rejected */
    SEC_CHECK(gpui_slab_free(slab, s1) == GPUI_OK);
    SEC_CHECK(gpui_slab_free(slab, s1) == GPUI_ERR_INVALID_STATE); /* Double-free caught */
    gpui_slab_destroy(slab);

    /* 4. EntityStore SBO (<=128B zero-malloc) + Heap (>128B) + Type-ID confusion + Secure Zero */
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_allocator_t da = gpui_debug_allocator_as_base(dbg);
    gpui_entity_store_t *es = gpui_entity_store_create(64U, da);
    SEC_CHECK(es != nullptr);
    uint64_t allocs_before = gpui_debug_allocator_stats(dbg).total_allocs;

    uint64_t secret_small[8] = {0xDEADBEEFCAFEBABEULL, 42ULL, 99ULL, 7ULL, 1ULL, 2ULL, 3ULL, 4ULL};
    gpui_handle_t h_small = GPUI_HANDLE_INVALID;
    SEC_CHECK(gpui_entity_create(es, 101U, sizeof(secret_small), secret_small, nullptr, nullptr, &h_small) == GPUI_OK);
    /* SBO: 64-byte entity MUST incur ZERO heap allocations! */
    SEC_CHECK(gpui_debug_allocator_stats(dbg).total_allocs == allocs_before);
    /* Type-ID confusion guard */
    SEC_CHECK(gpui_entity_get(es, h_small, 999U) == nullptr);
    const uint64_t *rd_small = (const uint64_t *)gpui_entity_get(es, h_small, 101U);
    SEC_CHECK(rd_small != nullptr && rd_small[0] == 0xDEADBEEFCAFEBABEULL);

    /* Large entity (>128B) transparently spills to allocator */
    uint8_t large_buf[256];
    memset(large_buf, 0x5A, sizeof(large_buf));
    gpui_handle_t h_large = GPUI_HANDLE_INVALID;
    SEC_CHECK(gpui_entity_create(es, 202U, sizeof(large_buf), large_buf, nullptr, nullptr, &h_large) == GPUI_OK);
    SEC_CHECK(gpui_debug_allocator_stats(dbg).total_allocs == allocs_before + 1U);
    const uint8_t *rd_large = (const uint8_t *)gpui_entity_get(es, h_large, 202U);
    SEC_CHECK(rd_large != nullptr && rd_large[255] == 0x5A);

    SEC_CHECK(gpui_entity_destroy(es, h_small) == GPUI_OK);
    /* Stale handle UAF rejected */
    SEC_CHECK(gpui_entity_get(es, h_small, 101U) == nullptr);
    SEC_CHECK(gpui_entity_destroy(es, h_small) == GPUI_ERR_INVALID_HANDLE);
    SEC_CHECK(gpui_entity_destroy(es, h_large) == GPUI_OK);
    gpui_entity_store_destroy(es);
    SEC_CHECK(gpui_debug_allocator_stats(dbg).live_allocs == 0U);
    gpui_debug_allocator_destroy(dbg);

    /* 5. Secure zero verification */
    uint8_t secret[32];
    memset(secret, 0xAA, sizeof(secret));
    gpui_secure_zero(secret, sizeof(secret));
    for (size_t i = 0U; i < sizeof(secret); ++i) {
        SEC_CHECK(secret[i] == 0U);
    }

    /* 6. DataTable O(N log N) worst-case Heapsort (zero heap allocs) */
    gpui_table_column_t cols[2] = {
        {.title = "ID", .width = 80.0f, .min_width = 40.0f, .fixed = false, .sort_asc = true},
        {.title = "Score", .width = 120.0f, .min_width = 60.0f, .fixed = false, .sort_asc = true},
    };
    uint32_t vals[8] = {50U, 10U, 90U, 30U, 70U, 20U, 80U, 40U};
    gpui_data_table_t tbl;
    SEC_CHECK(gpui_table_init(&tbl, cols, 2U, 8U, 28.0f, 300.0f, sys) == GPUI_OK);
    SEC_CHECK(gpui_table_sort(&tbl, 1U, true, cmp_u32_rows, vals) == GPUI_OK);
    for (size_t i = 1U; i < 8U; ++i) {
        SEC_CHECK(vals[tbl.row_order[i - 1U]] <= vals[tbl.row_order[i]]);
    }
    SEC_CHECK(gpui_table_sort(&tbl, 1U, false, cmp_u32_rows, vals) == GPUI_OK);
    for (size_t i = 1U; i < 8U; ++i) {
        SEC_CHECK(vals[tbl.row_order[i - 1U]] >= vals[tbl.row_order[i]]);
    }
    gpui_table_destroy(&tbl);

    /* 7. Command Palette Fuzzy Scorer & Keyboard Focus Ring */
    int32_t sc_good = gpui_kit_fuzzy_score("odc", "OpenDesignCanvas");
    int32_t sc_weak = gpui_kit_fuzzy_score("odc", "xoxdxc");
    int32_t sc_miss = gpui_kit_fuzzy_score("zzz", "OpenDesignCanvas");
    SEC_CHECK(sc_good > sc_weak && sc_weak >= 0 && sc_miss == -1);

    test_focus_ring();

    /* 8. Layout NaN/Inf sanitization safety */
    gpui_layout_engine_t *le = gpui_layout_create(8U, sys);
    gpui_layout_style_t bad = gpui_layout_style_default();
    bad.width = NAN;
    bad.height = INFINITY;
    bad.margin.left = NAN;
    gpui_layout_id_t rid = 0U;
    SEC_CHECK(gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &bad, &rid) == GPUI_OK);
    SEC_CHECK(gpui_layout_compute(le, rid, 800.0f, 600.0f) == GPUI_OK);
    gpui_rect_f_t rr = gpui_layout_get_rect(le, rid);
    SEC_CHECK(GPUI_ISFINITE(rr.x) && GPUI_ISFINITE(rr.y) && GPUI_ISFINITE(rr.w) && GPUI_ISFINITE(rr.h));
    gpui_layout_destroy(le);

    /* 9. RFC 8259 JSON string control-character escaping */
    {
        char jbuf[128];
        gpui_strbuf_t jsb;
        gpui_sb_init(&jsb, jbuf, sizeof(jbuf));
        gpui_sb_json_esc(&jsb, "a\"b\\c\bd\fe\nf\rg\th\x01\x1fZ");
        SEC_CHECK(strcmp(jbuf, "a\\\"b\\\\c\\bd\\fe\\nf\\rg\\th\\u0001\\u001fZ") == 0);
    }

    printf("[test_security_hardening] PASS (overflow, SBO zero-malloc, UAF, double-free, heapsort, fuzzy, focus-ring, json-esc)\n");
    return 0;
}
