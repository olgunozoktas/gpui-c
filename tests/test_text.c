#include "gpui/text.h"
#include "gpui/kit.h"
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

static void check_ui_mask_fallback(gpui_text_engine_t *te) {
    /* Dotless i and g breve are baked in. U+1F600 shares the '?' mask. */
    const char sample[] = "iW\xc4\xb1\xc4\x9f\xf0\x9f\x98\x80?";
    const gpui_shaped_run_t *run = nullptr;
    TEST_ASSERT(gpui_text_shape(te, sample, sizeof(sample) - 1U, 16.0f, &run) == GPUI_OK);
    TEST_ASSERT(run && run->glyph_count == 6U);
    const gpui_shaped_glyph_t *g = run->glyphs;
    TEST_ASSERT(g[0].x_advance < g[1].x_advance);
    TEST_ASSERT_EQ_U64(g[2].glyph_id, 0x131U);
    TEST_ASSERT_EQ_U64(g[3].glyph_id, 0x11fU);
    TEST_ASSERT_EQ_U64(g[4].glyph_id, '?');
    TEST_ASSERT_EQ_U64(g[5].cluster, 10U);
    TEST_ASSERT_EQ_U64(g[4].atlas_entry.atlas_x, g[5].atlas_entry.atlas_x);
    TEST_ASSERT_EQ_U64(g[4].atlas_entry.atlas_y, g[5].atlas_entry.atlas_y);
    TEST_ASSERT_EQ_U64(gpui_text_stats(te).atlas_glyph_count, 5U);

    uint32_t w, h;
    const uint8_t *pixels = gpui_text_atlas_pixels(te, &w, &h);
    TEST_ASSERT(pixels != nullptr);
    for (uint32_t i = 0U; i < 5U; ++i) {
        const gpui_glyph_metrics_t *m = &g[i].atlas_entry;
        TEST_ASSERT(m->atlas_x + m->width <= w && m->atlas_y + m->height <= h);
        bool antialiased = false;
        for (uint32_t y = 0U; y < m->height; ++y) {
            const uint8_t *row = pixels + (m->atlas_y + y) * w + m->atlas_x;
            for (uint32_t x = 0U; x < m->width; ++x) {
                if (row[x] > 0U && row[x] < 255U) { antialiased = true; }
            }
        }
        TEST_ASSERT(antialiased);
    }
}

static float texel(const uint8_t *src, uint32_t stride, const gpui_glyph_metrics_t *glyph, int x, int y) {
    if (x < 0 || y < 0 || x >= glyph->width || y >= glyph->height) return 0;
    return src[(glyph->atlas_y + (size_t)y) * stride + glyph->atlas_x + (size_t)x];
}

/* Compare a scaled glyph to independent bilinear sampling of its baked
 * atlas entry. Exercise skipped rows, overlapping rows and chunk tails. */
static void test_scaled_masks(void) {
    gpui_text_engine_t *te = gpui_text_engine_create(512U, 512U, gpui_allocator_system());
    TEST_ASSERT(te);
    const float sizes[] = {9.0f, 26.0f, 96.0f, 155.5f};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        const gpui_shaped_run_t *run = nullptr;
        TEST_ASSERT(gpui_text_shape(te, "W", 1, i ? 18.0f : 12.0f, &run) == GPUI_OK);
        gpui_glyph_metrics_t base = run->glyphs[0].atlas_entry;
        TEST_ASSERT(gpui_text_shape(te, "W", 1, sizes[i], &run) == GPUI_OK);
        gpui_glyph_metrics_t out = run->glyphs[0].atlas_entry;
        TEST_ASSERT(out.width && out.height && (i < 2 || out.width > 64));
        uint32_t stride, height;
        const uint8_t *atlas = gpui_text_atlas_pixels(te, &stride, &height);
        TEST_ASSERT(atlas && out.atlas_y + out.height <= height && out.atlas_x + out.width <= stride);
        for (int y = 0; y < out.height; ++y) {
            float v = ((float)y + 0.5f) * base.height / out.height - 0.5f;
            int iy = (int)floorf(v);
            float dy = v - (float)iy;
            for (int x = 0; x < out.width; ++x) {
                float u = ((float)x + 0.5f) * base.width / out.width - 0.5f;
                int ix = (int)floorf(u);
                float dx = u - (float)ix;
                float a = (1 - dx) * texel(atlas, stride, &base, ix, iy) +
                          dx * texel(atlas, stride, &base, ix + 1, iy);
                float b = (1 - dx) * texel(atlas, stride, &base, ix, iy + 1) +
                          dx * texel(atlas, stride, &base, ix + 1, iy + 1);
                float expected = (1 - dy) * a + dy * b;
                TEST_ASSERT(fabsf(expected - texel(atlas, stride, &out, x, y)) <= 0.5001f);
            }
        }
    }
    gpui_text_engine_destroy(te);
}

static void test_ui_mask_fallback(void) {
    gpui_text_engine_t *te = gpui_text_engine_create(128U, 128U, gpui_allocator_system());
    TEST_ASSERT(te != nullptr);
    check_ui_mask_fallback(te);
#if GPUI_HAS_FREETYPE
    /* Populate the system face caches if a font is installed. */
    if (gpui_text_load_font(te, nullptr, 16.0f) == GPUI_OK) {
        const gpui_shaped_run_t *run = nullptr;
        TEST_ASSERT(gpui_text_shape(te, "iW", 2U, 16.0f, &run) == GPUI_OK);
    }
    TEST_ASSERT(gpui_text_load_font(te, "gpui-missing-font.ttf", 16.0f) == GPUI_ERR_IO);
    TEST_ASSERT_EQ_U64(gpui_text_stats(te).atlas_glyph_count, 0U);
    check_ui_mask_fallback(te);
#endif
    gpui_text_engine_destroy(te);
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

static void test_character_mapping_and_atlas_exhaustion(void) {
    gpui_text_engine_t *te = gpui_text_engine_create(64U, 64U, gpui_allocator_system());
    TEST_ASSERT(te != nullptr);
    (void)gpui_text_load_font(te, nullptr, 16.0f);
    const gpui_shaped_run_t *run = nullptr;
    const char *sample = " Çç";
    TEST_ASSERT(gpui_text_shape(te, sample, strlen(sample), 16.0f, &run) == GPUI_OK);
    TEST_ASSERT_EQ_U64(run->glyph_count, 3U);
    TEST_ASSERT_EQ_U64(run->glyphs[0].atlas_entry.width, 0U);
    TEST_ASSERT(run->glyphs[0].x_advance > 0.0f);
    TEST_ASSERT(run->glyphs[1].glyph_id != run->glyphs[2].glyph_id);
    TEST_ASSERT_EQ_U64(run->glyphs[2].cluster, 3U);

    /* Every large glyph that cannot fit must retain its advance without
       exposing another glyph's pixels from the atlas origin. */
    TEST_ASSERT(gpui_text_shape(te, "MWAB", 4U, 64.0f, &run) == GPUI_OK);
    bool exhausted = false;
    for (uint32_t i = 0U; i < run->glyph_count; ++i) {
        const gpui_glyph_metrics_t *m = &run->glyphs[i].atlas_entry;
        TEST_ASSERT(run->glyphs[i].x_advance > 0.0f);
        if (m->width == 0U) {
            TEST_ASSERT_EQ_U64(m->height, 0U);
            exhausted = true;
        } else {
            TEST_ASSERT(m->atlas_x > 0U && m->atlas_y > 0U);
            TEST_ASSERT(m->atlas_x + m->width <= 64U && m->atlas_y + m->height <= 64U);
        }
    }
    TEST_ASSERT(exhausted);
    gpui_text_engine_destroy(te);
}

static void paint_split_line(gpui_window_t *win, void *ctx) {
    gpui_theme_t theme = gpui_kit_theme_dark();
    gpui_widget_ctx_t widget = {.win = win, .theme = &theme};
    gpui_editor_paint(&widget, ctx, (gpui_rect_f_t){0, 0, 320, 60});
}

static void test_editor_split_utf8_prefix(void) {
    char line[257];
    memset(line, 'x', 254U);
    memcpy(line + 254U, "€", 3U);
    gpui_code_editor_t editor;
    TEST_ASSERT(gpui_editor_init(&editor, line, sizeof(line), gpui_allocator_system()) == GPUI_OK);
    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.max_entities = 64U;
    cfg.max_layout_nodes = 64U;
    gpui_app_t *app = gpui_app_create(&cfg);
    TEST_ASSERT(app != nullptr);
    gpui_window_desc_t desc = {.platform = GPUI_PLATFORM_HEADLESS, .width = 320U, .height = 60U};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win != nullptr);
    gpui_window_set_render_cb(win, paint_split_line, &editor);
    TEST_ASSERT(gpui_window_step_frame(win, 0U, nullptr) == GPUI_OK);
    /* The four-character gutter alone cannot account for these sprites. */
    TEST_ASSERT(gpui_window_scene(win)->sprite_count > 4U);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    gpui_editor_destroy(&editor);
}

int main(void) {
    printf("=== test_text ===\n");
    RUN_TEST(test_piece_table_edits_and_undo);
    RUN_TEST(test_piece_table_1m_lines);
    RUN_TEST(test_ui_mask_fallback);
    RUN_TEST(test_scaled_masks);
    RUN_TEST(test_harfbuzz_freetype_fribidi_shaping);
    RUN_TEST(test_shape_cache_edits_and_font_changes);
    RUN_TEST(test_character_mapping_and_atlas_exhaustion);
    RUN_TEST(test_editor_split_utf8_prefix);
    TEST_SUMMARY();
}
