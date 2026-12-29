#include "gpui/memory.h"
#include "test_framework.h"

static void test_arena_vmem_and_rewind(void) {
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 4U * 1024U * 1024U, 8192U) == GPUI_OK);
    TEST_ASSERT(arena.reserved >= 4U * 1024U * 1024U);
    TEST_ASSERT(arena.committed >= 8192U);

    size_t m0 = gpui_arena_mark(&arena);
    void *p1 = gpui_arena_alloc(&arena, 128U, 64U);
    TEST_ASSERT(p1 != nullptr);
    TEST_ASSERT(((uintptr_t)p1 & 63U) == 0U);

    /* Force lazy OS page commit past initial 8KiB */
    uint8_t *big = (uint8_t *)gpui_arena_alloc(&arena, 200U * 1024U, 64U);
    TEST_ASSERT(big != nullptr);
    big[0] = 0xAAU;
    big[200U * 1024U - 1U] = 0x55U;
    TEST_ASSERT(arena.committed >= 200U * 1024U);

    gpui_arena_rewind(&arena, m0);
    TEST_ASSERT_EQ_U64(arena.offset, 0U);
    TEST_ASSERT(arena.peak_offset >= 200U * 1024U);

    char *s = gpui_arena_strdup(&arena, "gpui-c", 6U);
    TEST_ASSERT(s != nullptr && strcmp(s, "gpui-c") == 0);

    /* Overflow check */
    TEST_ASSERT(gpui_arena_alloc(&arena, SIZE_MAX - 8U, 64U) == nullptr);
    TEST_ASSERT(gpui_arena_alloc(&arena, 64U, 3U) == nullptr); /* non-pow2 align */
    gpui_arena_destroy(&arena);
}

static void test_arena_fast_alignment_and_limits(void) {
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init_with_allocator(&arena, 128U, gpui_allocator_system()) == GPUI_OK);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 0U, 0U) == arena.base);
    TEST_ASSERT_EQ_U64(arena.offset, 1U);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, SIZE_MAX, 16U) == nullptr);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 113U, 16U) == nullptr);
    TEST_ASSERT_EQ_U64(arena.offset, 1U);
    TEST_ASSERT_EQ_U64(arena.peak_offset, 1U);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 16U, 16U) == arena.base + 16U);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 96U, 16U) == arena.base + 32U);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 1U, 1U) == nullptr);
    TEST_ASSERT_EQ_U64(arena.offset, 128U);
    gpui_arena_reset_fast(&arena);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 16U, 16U) == arena.base);
    TEST_ASSERT_EQ_U64(arena.peak_offset, 128U);
    gpui_arena_destroy(&arena);

    size_t page = gpui_vmem_page_size();
    TEST_ASSERT(gpui_arena_init(&arena, 2U * page, page) == GPUI_OK);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, page - 1U, 1U) == arena.base);
    uint8_t *second = gpui_arena_alloc_fast(&arena, page, 16U);
    TEST_ASSERT(second == arena.base + page);
    second[page - 1U] = 0xABU;
    TEST_ASSERT_EQ_U64(arena.committed, 2U * page);
    TEST_ASSERT_EQ_U64(arena.peak_offset, 2U * page);
    TEST_ASSERT(gpui_arena_alloc_fast(&arena, 1U, 1U) == nullptr);
    TEST_ASSERT_EQ_U64(arena.offset, 2U * page);
    gpui_arena_destroy(&arena);
}

static void test_double_buffered_frame_arena(void) {
    gpui_frame_arena_t fa;
    TEST_ASSERT(gpui_frame_arena_init(&fa, 1024U * 1024U, 16384U) == GPUI_OK);
    uint32_t *f0 = (uint32_t *)gpui_arena_alloc(gpui_frame_arena_current(&fa), 4096U, 64U);
    TEST_ASSERT(f0 != nullptr);
    f0[0] = 0x12345678U;

    gpui_frame_arena_flip(&fa);
    /* Previous frame's data remains readable while current frame resets cleanly */
    TEST_ASSERT_EQ_U64(f0[0], 0x12345678U);
    TEST_ASSERT_EQ_U64(gpui_frame_arena_current(&fa)->offset, 0U);
    TEST_ASSERT(gpui_frame_arena_previous(&fa)->offset >= 4096U);

    gpui_frame_arena_destroy(&fa);
}

static void test_slab_and_double_free_guard(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_allocator_t a = gpui_debug_allocator_as_base(dbg);

    gpui_slab_t *slab = gpui_slab_create(48U, 16U, 32U, a);
    TEST_ASSERT(slab != nullptr);

    void *ptrs[32];
    for (size_t i = 0U; i < 32U; ++i) {
        ptrs[i] = gpui_slab_alloc(slab);
        TEST_ASSERT(ptrs[i] != nullptr);
        TEST_ASSERT(((uintptr_t)ptrs[i] & 15U) == 0U);
    }
    TEST_ASSERT(gpui_slab_alloc(slab) == nullptr); /* Full */
    TEST_ASSERT_EQ_U64(gpui_slab_live_count(slab), 32U);

    TEST_ASSERT(gpui_slab_free(slab, ptrs[10]) == GPUI_OK);
    /* Double-free must be rejected cleanly */
    TEST_ASSERT(gpui_slab_free(slab, ptrs[10]) == GPUI_ERR_INVALID_STATE);
    /* Misaligned / out-of-range pointer rejected */
    TEST_ASSERT(gpui_slab_free(slab, (uint8_t *)ptrs[1] + 1) == GPUI_ERR_INVALID_ARG);

    for (size_t i = 0U; i < 32U; ++i) {
        if (i != 10U) {
            TEST_ASSERT(gpui_slab_free(slab, ptrs[i]) == GPUI_OK);
        }
    }
    TEST_ASSERT_EQ_U64(gpui_slab_live_count(slab), 0U);
    gpui_slab_destroy(slab);

    gpui_alloc_stats_t st = gpui_debug_allocator_stats(dbg);
    TEST_ASSERT_EQ_U64(st.live_allocs, 0U);
    TEST_ASSERT_EQ_U64(st.live_bytes, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_debug_allocator_fault_injection_and_limit(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(1024U);
    gpui_allocator_t a = gpui_debug_allocator_as_base(dbg);

    void *p1 = a.alloc(a.ctx, 512U, 16U);
    TEST_ASSERT(p1 != nullptr);
    /* Exceeding 1024-byte memory limit fails gracefully */
    TEST_ASSERT(a.alloc(a.ctx, 600U, 16U) == nullptr);
    a.free(a.ctx, p1, 512U);

    /* Fault injection countdown */
    gpui_debug_allocator_set_fail_after(dbg, 1U);
    void *p2 = a.alloc(a.ctx, 64U, 16U);
    TEST_ASSERT(p2 != nullptr);
    TEST_ASSERT(a.alloc(a.ctx, 64U, 16U) == nullptr);
    gpui_debug_allocator_clear_fail(dbg);
    a.free(a.ctx, p2, 64U);

    gpui_alloc_stats_t st = gpui_debug_allocator_stats(dbg);
    TEST_ASSERT_EQ_U64(st.live_allocs, 0U);
    TEST_ASSERT_EQ_U64(st.failed_allocs, 2U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_string_interner(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_interner_t *in = gpui_interner_create(64U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(in != nullptr);

    gpui_symbol_t s1 = gpui_intern(in, "button.primary", 14U);
    gpui_symbol_t s2 = gpui_intern(in, "button.primary", 14U);
    gpui_symbol_t s3 = gpui_intern(in, "button.danger", 13U);
    TEST_ASSERT(s1 != GPUI_SYMBOL_INVALID);
    TEST_ASSERT_EQ_U64(s1, s2);
    TEST_ASSERT(s1 != s3);

    size_t len = 0U;
    const char *r = gpui_intern_resolve(in, s1, &len);
    TEST_ASSERT(r != nullptr && len == 14U && strcmp(r, "button.primary") == 0);
    TEST_ASSERT_EQ_U64(gpui_interner_count(in), 2U);

    gpui_interner_destroy(in);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    printf("=== test_memory ===\n");
    RUN_TEST(test_arena_vmem_and_rewind);
    RUN_TEST(test_arena_fast_alignment_and_limits);
    RUN_TEST(test_double_buffered_frame_arena);
    RUN_TEST(test_slab_and_double_free_guard);
    RUN_TEST(test_debug_allocator_fault_injection_and_limit);
    RUN_TEST(test_string_interner);
    TEST_SUMMARY();
}
