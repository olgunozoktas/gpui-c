#include "gpui/text.h"
#include "test_framework.h"

static void test_piece_table_edits_and_undo(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_piece_table_t *pt = gpui_piece_table_create("Hello World", 11U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(pt != nullptr);

    TEST_ASSERT(gpui_piece_table_insert(pt, 5U, " GPUI-C", 7U) == GPUI_OK);
    char buf[64] = {0};
    size_t n = gpui_piece_table_read(pt, 0U, buf, sizeof(buf) - 1U);
    buf[n] = '\0';
    TEST_ASSERT(strcmp(buf, "Hello GPUI-C World") == 0);

    TEST_ASSERT(gpui_piece_table_delete(pt, 5U, 7U) == GPUI_OK);
    n = gpui_piece_table_read(pt, 0U, buf, sizeof(buf) - 1U);
    buf[n] = '\0';
    TEST_ASSERT(strcmp(buf, "Hello World") == 0);

    TEST_ASSERT(gpui_piece_table_undo(pt) == GPUI_OK);
    n = gpui_piece_table_read(pt, 0U, buf, sizeof(buf) - 1U);
    buf[n] = '\0';
    TEST_ASSERT(strcmp(buf, "Hello GPUI-C World") == 0);

    TEST_ASSERT(gpui_piece_table_redo(pt) == GPUI_OK);
    n = gpui_piece_table_read(pt, 0U, buf, sizeof(buf) - 1U);
    buf[n] = '\0';
    TEST_ASSERT(strcmp(buf, "Hello World") == 0);

    gpui_piece_table_destroy(pt);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_piece_table_1m_lines(void) {
    /* Build 1,000,000-line document and verify O(1)/fast edit & line lookup */
    const size_t LINES = 1000000U;
    const size_t LINE_LEN = 12U; /* "line_000000\n" */
    size_t total = LINES * LINE_LEN;
    char *doc = (char *)malloc(total);
    TEST_ASSERT(doc != nullptr);
    for (size_t i = 0U; i < LINES; ++i) {
        memcpy(doc + i * LINE_LEN, "line_000000\n", LINE_LEN);
    }

    gpui_piece_table_t *pt = gpui_piece_table_create(doc, total, gpui_allocator_system());
    free(doc);
    TEST_ASSERT(pt != nullptr);
    TEST_ASSERT_EQ_U64(gpui_piece_table_line_count(pt), LINES + 1U);

    /* Insert at middle (line 500,000) */
    size_t mid_off = 500000U * LINE_LEN;
    TEST_ASSERT(gpui_piece_table_insert(pt, mid_off, "EDITED_MID_LINE\n", 16U) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_piece_table_line_count(pt), LINES + 2U);

    char line_out[64] = {0};
    size_t ln_len = gpui_piece_table_get_line(pt, 500000U, line_out, sizeof(line_out) - 1U);
    line_out[ln_len] = '\0';
    TEST_ASSERT(strcmp(line_out, "EDITED_MID_LINE") == 0);

    gpui_piece_table_destroy(pt);
}

static void test_harfbuzz_freetype_fribidi_shaping(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_text_engine_t *te = gpui_text_engine_create(512U, 512U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(te != nullptr);
    (void)gpui_text_load_font(te, nullptr, 16.0f);

    const gpui_shaped_run_t *run_ltr = nullptr;
    TEST_ASSERT(gpui_text_shape(te, "Hello, GPUI-C! fi fl", 20U, 16.0f, &run_ltr) == GPUI_OK);
    TEST_ASSERT(run_ltr != nullptr && run_ltr->glyph_count > 0U && run_ltr->total_width > 10.0f);
    TEST_ASSERT(!run_ltr->is_rtl);

    /* Second identical shape call MUST hit shaping cache */
    const gpui_shaped_run_t *run_cached = nullptr;
    TEST_ASSERT(gpui_text_shape(te, "Hello, GPUI-C! fi fl", 20U, 16.0f, &run_cached) == GPUI_OK);
    TEST_ASSERT(gpui_text_stats(te).shape_cache_hits >= 1U);

    /* RTL Arabic text check via FriBidi */
    const char *rtl_text = "مرحبا بالعالم";
    const gpui_shaped_run_t *run_rtl = nullptr;
    TEST_ASSERT(gpui_text_shape(te, rtl_text, strlen(rtl_text), 16.0f, &run_rtl) == GPUI_OK);
    TEST_ASSERT(run_rtl != nullptr);
#if GPUI_HAS_FRIBIDI
    TEST_ASSERT(run_rtl->is_rtl);
#endif

    /* Invalid UTF-8 rejected */
    const char bad_utf8[3] = {(char)0xFF, (char)0xFE, 0};
    TEST_ASSERT(gpui_text_shape(te, bad_utf8, 2U, 16.0f, &run_ltr) == GPUI_ERR_INVALID_UTF8);

    gpui_text_stats_t st = gpui_text_stats(te);
    printf("  Text backends: FreeType=%d HarfBuzz=%d FriBidi=%d | Atlas glyphs=%u\n",
           st.using_freetype, st.using_harfbuzz, st.using_fribidi, st.atlas_glyph_count);

    gpui_text_engine_destroy(te);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static void test_shape_cache_edits_and_font_changes(void) {
    gpui_text_engine_t *te = gpui_text_engine_create(512U, 512U, gpui_allocator_system());
    TEST_ASSERT(te != nullptr);
    (void)gpui_text_load_font(te, nullptr, 16.0f);
    const gpui_shaped_run_t *run = nullptr;
    char line[] = "a1";
    TEST_ASSERT(gpui_text_shape(te, line, 2U, 16.0f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(run->glyph_count, 2U);
    gpui_glyph_metrics_t small = run->glyphs[0].atlas_entry;
    uint32_t digit = run->glyphs[1].glyph_id;
    TEST_ASSERT(gpui_text_shape(te, "a1", 2U, 16.0f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_text_stats(te).shape_cache_hits, 1U);

    /* Identical pointer and length do not imply identical or valid bytes. */
    line[1] = (char)0xff;
    TEST_ASSERT(gpui_text_shape(te, line, 2U, 16.0f, &run) == GPUI_ERR_INVALID_UTF8);
    line[1] = '2';
    TEST_ASSERT(gpui_text_shape(te, line, 2U, 16.0f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_text_stats(te).shape_cache_misses, 2U);
    TEST_ASSERT(run->glyphs[1].glyph_id != digit);

    /* Change size, then use a new line to fetch the original glyph from the map. */
    TEST_ASSERT(gpui_text_shape(te, line, 2U, 32.0f, &run) == GPUI_OK);
    TEST_ASSERT(run->glyphs[0].atlas_entry.advance_x > small.advance_x);
    TEST_ASSERT(gpui_text_shape(te, "a3", 2U, 16.0f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(run->glyphs[0].atlas_entry.atlas_x, small.atlas_x);
    TEST_ASSERT_NEAR_F(run->glyphs[0].atlas_entry.advance_x, small.advance_x, 0.001f);

    if (gpui_text_load_font(te, nullptr, 16.0f) == GPUI_OK) {
        TEST_ASSERT(gpui_text_shape(te, "a3", 2U, 16.0f, &run) == GPUI_OK);
        TEST_ASSERT_EQ_U64(gpui_text_stats(te).atlas_glyph_count, 2U);
    }
    /* Nearly identical requests can straddle a pixel-size boundary. */
    TEST_ASSERT(gpui_text_shape(te, "M", 1U, 16.49f, &run) == GPUI_OK);
    uint64_t misses = gpui_text_stats(te).glyph_cache_misses;
    TEST_ASSERT(gpui_text_shape(te, "M", 1U, 16.51f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_text_stats(te).glyph_cache_misses, misses + 1U);
    TEST_ASSERT_NEAR_F(run->line_height, 16.51f * 1.25f, 0.001f);
    const char *unicode = "aβ";
    TEST_ASSERT(gpui_text_shape(te, unicode, strlen(unicode), 16.0f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(run->glyph_count, 2U);
    TEST_ASSERT(gpui_text_shape(te, unicode, strlen(unicode), 16.0f, &run) == GPUI_OK);
    TEST_ASSERT(gpui_text_shape(te, unicode, strlen(unicode) - 1U, 16.0f, &run) == GPUI_ERR_INVALID_UTF8);
    gpui_text_engine_destroy(te);
}

int main(void) {
    printf("=== test_text ===\n");
    RUN_TEST(test_piece_table_edits_and_undo);
    RUN_TEST(test_piece_table_1m_lines);
    RUN_TEST(test_harfbuzz_freetype_fribidi_shaping);
    RUN_TEST(test_shape_cache_edits_and_font_changes);
    TEST_SUMMARY();
}
