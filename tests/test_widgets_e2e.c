#include "gpui/gpui.h"
#include "test_framework.h"

typedef struct demo_ui_state {
    gpui_theme_t theme;
    gpui_a11y_tree_t a11y;
    gpui_data_table_t table;
    gpui_code_editor_t editor;
    gpui_dock_tree_t dock;
    bool checkbox_val;
    bool switch_val;
    bool accordion_open;
    float slider_val;
    uint32_t active_tab;
    uint32_t click_count;
    float ptr_x;
    float ptr_y;
    bool ptr_clicked;
    bool ptr_down;
} demo_ui_state_t;

static void render_demo_ui(gpui_window_t *win, void *user_ctx) {
    demo_ui_state_t *st = (demo_ui_state_t *)user_ctx;
    gpui_a11y_begin_frame(&st->a11y);

    gpui_widget_ctx_t ctx = {
        .win = win,
        .theme = &st->theme,
        .a11y = &st->a11y,
        .pointer_x = st->ptr_x,
        .pointer_y = st->ptr_y,
        .pointer_down = st->ptr_down,
        .pointer_just_clicked = st->ptr_clicked,
    };

    gpui_dock_layout(&st->dock, (gpui_rect_f_t){16.0f, 16.0f, 768.0f, 568.0f});
    gpui_dock_paint(&ctx, &st->dock);

    if (gpui_kit_button(&ctx, 10ULL, (gpui_rect_f_t){30.0f, 60.0f, 140.0f, 36.0f}, "Run Action", GPUI_BTN_PRIMARY, false)) {
        st->click_count += 1U;
    }
    (void)gpui_kit_checkbox(&ctx, 11ULL, (gpui_rect_f_t){30.0f, 108.0f, 180.0f, 28.0f}, "Enable SIMD", &st->checkbox_val);
    (void)gpui_kit_switch(&ctx, 12ULL, (gpui_rect_f_t){30.0f, 144.0f, 180.0f, 28.0f}, "Dark Mode", &st->switch_val);
    (void)gpui_kit_slider(&ctx, 13ULL, (gpui_rect_f_t){30.0f, 182.0f, 180.0f, 24.0f}, 0.0f, 100.0f, &st->slider_val);
    gpui_kit_progress(&ctx, 14ULL, (gpui_rect_f_t){30.0f, 218.0f, 180.0f, 10.0f}, st->slider_val / 100.0f);

    static const char *const kTabs[] = {"Overview", "Metrics", "Logs"};
    (void)gpui_kit_tabs(&ctx, 20ULL, (gpui_rect_f_t){280.0f, 54.0f, 300.0f, 34.0f}, kTabs, 3U, &st->active_tab);
    (void)gpui_kit_accordion_header(&ctx, 30ULL, (gpui_rect_f_t){280.0f, 98.0f, 300.0f, 32.0f}, "Details", &st->accordion_open);
    gpui_kit_badge(&ctx, (gpui_rect_f_t){600.0f, 58.0f, 90.0f, 24.0f}, "120 Hz", st->theme.accent_success, st->theme.accent_primary_fg);

    gpui_table_paint_chrome(&ctx, &st->table, (gpui_rect_f_t){280.0f, 140.0f, 480.0f, 200.0f});
    gpui_editor_paint(&ctx, &st->editor, (gpui_rect_f_t){280.0f, 354.0f, 480.0f, 210.0f});
    gpui_kit_toast(&ctx, (gpui_rect_f_t){30.0f, 520.0f, 220.0f, 40.0f}, "0 steady-state allocs", st->theme.accent_primary);
}

static void test_e2e_widgets_zero_steady_alloc_and_idle_skip(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);

    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.allocator = alloc;
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    gpui_app_t *app = gpui_app_create(&cfg);
    TEST_ASSERT(app != nullptr);

    gpui_window_desc_t wd = {
        .title = "GPUI-C E2E Test",
        .width = 800U,
        .height = 600U,
        .scale_factor = 1.0f,
        .target_hz = 120U,
        .platform = GPUI_PLATFORM_HEADLESS,
    };
    gpui_window_t *win = gpui_window_create(app, &wd);
    TEST_ASSERT(win != nullptr);

    demo_ui_state_t st = {0};
    st.theme = gpui_kit_theme_dark();
    st.slider_val = 65.0f;
    TEST_ASSERT(gpui_a11y_init(&st.a11y, 128U, alloc) == GPUI_OK);

    gpui_table_column_t cols[3] = {
        {.title = "ID", .width = 100.0f, .min_width = 60.0f},
        {.title = "Name", .width = 180.0f, .min_width = 80.0f},
        {.title = "Latency", .width = 120.0f, .min_width = 80.0f},
    };
    /* 100,000 virtual rows in DataTable */
    TEST_ASSERT(gpui_table_init(&st.table, cols, 3U, 100000U, 24.0f, 168.0f, alloc) == GPUI_OK);
    TEST_ASSERT(gpui_editor_init(&st.editor, "int main(void) {\n    return 0;\n}\n", 33U, alloc) == GPUI_OK);
    gpui_dock_init(&st.dock, 1U, "Controls");
    uint32_t right_leaf = 0U;
    TEST_ASSERT(gpui_dock_split(&st.dock, 0U, GPUI_SPLIT_HORIZONTAL, 0.32f, 2U, "Workspace", &right_leaf) == GPUI_OK);

    gpui_window_set_render_cb(win, render_demo_ui, &st);

    /* Frame 1: warm up font/glyph/shape caches */
    bool rendered = false;
    TEST_ASSERT(gpui_window_step_frame(win, st.theme.bg_canvas, &rendered) == GPUI_OK);
    TEST_ASSERT(rendered);

    /* Idle frame (not dirty): MUST NOT re-render! */
    TEST_ASSERT(gpui_window_step_frame(win, st.theme.bg_canvas, &rendered) == GPUI_OK);
    TEST_ASSERT(!rendered);

    /* Click primary button & verify interaction + ZERO steady-state heap allocations! */
    st.ptr_x = 80.0f;
    st.ptr_y = 75.0f;
    st.ptr_clicked = true;
    gpui_window_invalidate(win);
    gpui_debug_allocator_reset_frame_counters(dbg);
    TEST_ASSERT(gpui_window_step_frame(win, st.theme.bg_canvas, &rendered) == GPUI_OK);
    TEST_ASSERT(rendered);
    TEST_ASSERT_EQ_U64(st.click_count, 1U);

    gpui_alloc_stats_t frame_st = gpui_debug_allocator_stats(dbg);
    printf("  Steady-state frame heap allocs: %llu (bytes=%llu)\n",
           (unsigned long long)frame_st.frame_allocs, (unsigned long long)frame_st.frame_bytes);
    TEST_ASSERT_EQ_U64(frame_st.frame_allocs, 0U);

    /* Verify A11y tree captured widgets */
    const gpui_a11y_node_t *btn_a11y = gpui_a11y_find(&st.a11y, 10ULL);
    TEST_ASSERT(btn_a11y != nullptr && btn_a11y->role == GPUI_A11Y_BUTTON);

    /* Save golden PNG screenshot to portable path */
    const char *golden_dir = getenv("GPUI_GOLDEN_DIR");
    char png_path[256];
    if (golden_dir != nullptr && golden_dir[0] != '\0') {
        snprintf(png_path, sizeof(png_path), "%s/e2e_dashboard.png", golden_dir);
    } else {
        snprintf(png_path, sizeof(png_path), "/tmp/gpui_c_e2e_dashboard.png");
    }
    TEST_ASSERT(gpui_renderer_save_png(gpui_window_renderer(win), png_path) == GPUI_OK);

    /* Verify button A11y focused flag reflects click immediately */
    TEST_ASSERT(btn_a11y->focused);

    gpui_editor_destroy(&st.editor);
    gpui_table_destroy(&st.table);
    gpui_a11y_destroy(&st.a11y);
    gpui_window_destroy(win);
    gpui_app_destroy(app);

    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

static uint32_t g_action_fired = 0U;
static void test_action_handler(gpui_action_id_t action, void *ctx) {
    uint32_t *out = (uint32_t *)ctx;
    *out += action;
}

static void test_events_coalescing_and_keymap(void) {
    gpui_allocator_t alloc = gpui_allocator_system();
    gpui_event_queue_t *eq = gpui_event_queue_create(16U, alloc);
    TEST_ASSERT(eq != nullptr);

    for (int i = 0; i < 5; ++i) {
        gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_MOVE, .x = (float)i * 10.0f, .y = 20.0f};
        TEST_ASSERT(gpui_event_push(eq, &ev) == GPUI_OK);
    }
    TEST_ASSERT_EQ_U64(gpui_event_pending_count(eq), 1U);
    TEST_ASSERT_EQ_U64(gpui_event_coalesced_count(eq), 4U);

    gpui_event_t scroll1 = {.kind = GPUI_EVENT_SCROLL, .delta_x = 1.5f, .delta_y = 3.0f};
    gpui_event_t scroll2 = {.kind = GPUI_EVENT_SCROLL, .delta_x = 2.5f, .delta_y = -1.0f};
    TEST_ASSERT(gpui_event_push(eq, &scroll1) == GPUI_OK);
    TEST_ASSERT(gpui_event_push(eq, &scroll2) == GPUI_OK);
    TEST_ASSERT_EQ_U64(gpui_event_pending_count(eq), 2U);

    gpui_event_t popped = {0};
    TEST_ASSERT(gpui_event_pop(eq, &popped));
    TEST_ASSERT_NEAR_F(popped.x, 40.0f, 1e-4f);
    TEST_ASSERT(gpui_event_pop(eq, &popped));
    TEST_ASSERT_NEAR_F(popped.delta_x, 4.0f, 1e-4f);
    TEST_ASSERT_NEAR_F(popped.delta_y, 2.0f, 1e-4f);
    gpui_event_queue_destroy(eq);

    gpui_keymap_t *km = gpui_keymap_create(8U, alloc);
    TEST_ASSERT(km != nullptr);
    g_action_fired = 0U;
    TEST_ASSERT(gpui_keymap_bind(km, 83U, GPUI_MOD_CTRL, 42U, test_action_handler, &g_action_fired) == GPUI_OK);
    TEST_ASSERT(gpui_keymap_dispatch(km, 83U, GPUI_MOD_CTRL));
    TEST_ASSERT(!gpui_keymap_dispatch(km, 83U, GPUI_MOD_ALT));
    TEST_ASSERT_EQ_U64(g_action_fired, 42U);
    gpui_keymap_destroy(km);
}

static void test_animations_and_nan_guards(void) {
    TEST_ASSERT_NEAR_F(gpui_ease_eval(GPUI_EASE_LINEAR, 0.5f), 0.5f, 1e-4f);
    TEST_ASSERT_NEAR_F(gpui_ease_eval(GPUI_EASE_LINEAR, NAN), 0.0f, 1e-4f);
    TEST_ASSERT_NEAR_F(gpui_ease_eval(GPUI_EASE_IN_OUT_CUBIC, 0.0f), 0.0f, 1e-4f);
    TEST_ASSERT_NEAR_F(gpui_ease_eval(GPUI_EASE_IN_OUT_CUBIC, 1.0f), 1.0f, 1e-4f);
    TEST_ASSERT_NEAR_F(gpui_ease_eval(GPUI_EASE_OUT_EXPO, 1.0f), 1.0f, 1e-4f);

    gpui_spring_state_t sp = {
        .position = 0.0f, .velocity = 0.0f, .target = 100.0f,
        .stiffness = 220.0f, .damping = 24.0f, .settled = false,
    };
    gpui_spring_step(&sp, NAN); /* Must ignore NaN safely */
    TEST_ASSERT_NEAR_F(sp.position, 0.0f, 1e-4f);
    for (int i = 0; i < 300; ++i) {
        gpui_spring_step(&sp, 1.0f / 120.0f);
    }
    TEST_ASSERT(sp.settled);
    TEST_ASSERT_NEAR_F(sp.position, 100.0f, 0.1f);
}

static void test_regression_audit_fixes(void) {
    gpui_allocator_t alloc = gpui_allocator_system();

    /* 1. Arena alignment > 64 bytes */
    gpui_arena_t arena;
    TEST_ASSERT(gpui_arena_init(&arena, 1024U * 1024U, 65536U) == GPUI_OK);
    (void)gpui_arena_alloc(&arena, 13U, 1U);
    void *p256 = gpui_arena_alloc(&arena, 32U, 256U);
    TEST_ASSERT(p256 != nullptr && (((uintptr_t)p256) & 255U) == 0U);
    gpui_arena_destroy(&arena);

    /* 2. Editor UTF-8 multi-byte backspace */
    gpui_code_editor_t ed;
    TEST_ASSERT(gpui_editor_init(&ed, "A", 1U, alloc) == GPUI_OK);
    ed.cursor_offset = 1U;
    const char utf8_seq[] = "\xC3\xA7\xF0\x9F\x9A\x80"; /* ç🚀 (2 + 4 bytes) */
    TEST_ASSERT(gpui_editor_insert_text(&ed, utf8_seq, sizeof(utf8_seq) - 1U) == GPUI_OK);
    TEST_ASSERT_EQ_U64(ed.cursor_offset, 7U);
    TEST_ASSERT(gpui_editor_backspace(&ed) == GPUI_OK); /* Deletes 4-byte 🚀 */
    TEST_ASSERT_EQ_U64(ed.cursor_offset, 3U);
    TEST_ASSERT(gpui_editor_backspace(&ed) == GPUI_OK); /* Deletes 2-byte ç */
    TEST_ASSERT_EQ_U64(ed.cursor_offset, 1U);
    gpui_editor_destroy(&ed);

    /* 3. VirtualList scroll re-clamp after item height shrinks */
    gpui_virtual_list_t vl;
    TEST_ASSERT(gpui_vlist_init(&vl, 10U, 100.0, 200.0f, 0U, alloc) == GPUI_OK);
    gpui_vlist_scroll_to(&vl, 800.0);
    TEST_ASSERT_NEAR_F((float)vl.scroll_offset, 800.0f, 1e-3f);
    for (size_t i = 0U; i < 10U; ++i) {
        TEST_ASSERT(gpui_vlist_set_item_height(&vl, i, 20.0) == GPUI_OK);
    }
    TEST_ASSERT_NEAR_F((float)vl.scroll_offset, 0.0f, 1e-3f);
    gpui_vlist_destroy(&vl);

    /* 4. Layout Grid + DISPLAY_NONE */
    gpui_layout_engine_t *le = gpui_layout_create(16U, alloc);
    gpui_layout_style_t root_s = gpui_layout_style_default();
    root_s.display = GPUI_DISPLAY_GRID;
    root_s.grid_cols = 2U;
    root_s.gap_x = 10.0f;
    root_s.gap_y = 10.0f;
    gpui_layout_id_t root = 0U, c1 = 0U, c2 = 0U, c3 = 0U;
    TEST_ASSERT(gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &root_s, &root) == GPUI_OK);
    gpui_layout_style_t cs = gpui_layout_style_default();
    cs.height = 40.0f;
    TEST_ASSERT(gpui_layout_add_node(le, root, &cs, &c1) == GPUI_OK);
    gpui_layout_style_t hidden_s = cs;
    hidden_s.display = GPUI_DISPLAY_NONE;
    TEST_ASSERT(gpui_layout_add_node(le, root, &hidden_s, &c2) == GPUI_OK);
    TEST_ASSERT(gpui_layout_add_node(le, root, &cs, &c3) == GPUI_OK);
    TEST_ASSERT(gpui_layout_compute(le, root, 210.0f, 200.0f) == GPUI_OK);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, c1).w, 100.0f, 0.1f);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, c2).w, 0.0f, 0.1f);
    TEST_ASSERT_NEAR_F(gpui_layout_get_rect(le, c3).x, 110.0f, 0.1f);
    gpui_layout_destroy(le);

    /* 5. SIMD non-ASCII UTF-8 resumable scan across all supported levels */
    uint8_t utf8_mixed[256];
    memset(utf8_mixed, 'a', sizeof(utf8_mixed));
    utf8_mixed[17] = 0xC3U; utf8_mixed[18] = 0xA9U; /* é */
    utf8_mixed[129] = 0xE2U; utf8_mixed[130] = 0x82U; utf8_mixed[131] = 0xACU; /* € */
    const gpui_simd_level_t levels[] = {
        GPUI_SIMD_LEVEL_SCALAR, GPUI_SIMD_LEVEL_SSE42, GPUI_SIMD_LEVEL_AVX2, GPUI_SIMD_LEVEL_AVX512
    };
    for (size_t i = 0U; i < 4U; ++i) {
        if (!gpui_simd_level_supported(levels[i])) { continue; }
        const gpui_simd_ops_t *ops = gpui_simd_get_for_level(levels[i]);
        TEST_ASSERT(ops->validate_utf8(utf8_mixed, sizeof(utf8_mixed)));
        utf8_mixed[200] = 0xFFU;
        TEST_ASSERT(!ops->validate_utf8(utf8_mixed, sizeof(utf8_mixed)));
        utf8_mixed[200] = 'a';
    }

    /* 6. Renderer NaN/huge quad + device-loss strict state machine */
    gpui_renderer_t *r = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 128U, 128U, alloc);
    TEST_ASSERT(r != nullptr);
    TEST_ASSERT(gpui_renderer_stats(r).active_backend == GPUI_BACKEND_SOFTWARE_SIMD);
    gpui_arena_t sc_arena;
    TEST_ASSERT(gpui_arena_init(&sc_arena, 1024U * 1024U, 65536U) == GPUI_OK);
    gpui_scene_t sc = {0};
    TEST_ASSERT(gpui_scene_begin(&sc, &sc_arena, 128.0f, 128.0f, 16U, 4U) == GPUI_OK);
    gpui_quad_t bad_q = {.bounds = {NAN, -1e30f, 1e30f, 50.0f}, .bg_rgba = 0xFFFFFFFFU};
    TEST_ASSERT(gpui_scene_push_quad(&sc, &bad_q) == GPUI_OK);
    gpui_scene_finish(&sc);
    TEST_ASSERT(gpui_renderer_render(r, &sc, 0xFF000000U, nullptr, 0U, 0U) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_simulate_device_loss(r) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_render(r, &sc, 0xFF000000U, nullptr, 0U, 0U) == GPUI_ERR_DEVICE_LOST);
    TEST_ASSERT(gpui_renderer_recover_device(r) == GPUI_OK);
    TEST_ASSERT(gpui_renderer_render(r, &sc, 0xFF000000U, nullptr, 0U, 0U) == GPUI_OK);
    gpui_arena_destroy(&sc_arena);
    gpui_renderer_destroy(r);

    /* 7. Multi-window reactive epoch & safe teardown ordering */
    gpui_app_config_t acfg = gpui_app_config_default();
    acfg.worker_threads = 1U;
    gpui_app_t *app = gpui_app_create(&acfg);
    gpui_window_desc_t wd = {.title = "W1", .width = 128U, .height = 128U, .scale_factor = 1.0f, .target_hz = 60U, .platform = GPUI_PLATFORM_HEADLESS};
    gpui_window_t *w1 = gpui_window_create(app, &wd);
    gpui_window_t *w2 = gpui_window_create(app, &wd);
    bool r1 = false, r2 = false;
    TEST_ASSERT(gpui_window_step_frame(w1, 0xFF000000U, &r1) == GPUI_OK && r1);
    TEST_ASSERT(gpui_window_step_frame(w2, 0xFF000000U, &r2) == GPUI_OK && r2);
    gpui_node_id_t src = 0U;
    TEST_ASSERT(gpui_reactive_add_node(gpui_app_reactive(app), nullptr, nullptr, &src) == GPUI_OK);
    TEST_ASSERT(gpui_reactive_mark_dirty(gpui_app_reactive(app), src) == GPUI_OK);
    TEST_ASSERT(gpui_window_step_frame(w1, 0xFF000000U, &r1) == GPUI_OK && r1);
    TEST_ASSERT(gpui_window_step_frame(w2, 0xFF000000U, &r2) == GPUI_OK && r2);
    gpui_window_destroy(w1);
    gpui_window_destroy(w2);
    gpui_app_destroy(app);

    /* 8. Borrow-free SWAR newline count (\n followed by \v must not false-positive or underflow) */
    const char swar_trap[] = "aaaaaaaaa\n\v\v\v\v\v\v\v";
    gpui_piece_table_t *pt = gpui_piece_table_create(swar_trap, sizeof(swar_trap) - 1U, alloc);
    TEST_ASSERT(pt != nullptr);
    TEST_ASSERT_EQ_U64(gpui_piece_table_line_count(pt), 2U); /* Exactly 1 '\n' -> 2 lines */
    TEST_ASSERT(gpui_piece_table_insert(pt, 9U, "X", 1U) == GPUI_OK); /* Splits right before '\n' */
    TEST_ASSERT_EQ_U64(gpui_piece_table_line_count(pt), 2U);
    gpui_piece_table_destroy(pt);

    /* 9. OOM-atomic gpui_renderer_resize preserves intact renderer state */
    gpui_debug_allocator_t *oom_dbg = gpui_debug_allocator_create(1024U * 1024U);
    gpui_allocator_t oom_alloc = gpui_debug_allocator_as_base(oom_dbg);
    gpui_renderer_t *r_oom = gpui_renderer_create(GPUI_BACKEND_SOFTWARE_SIMD, 128U, 128U, oom_alloc);
    TEST_ASSERT(r_oom != nullptr);
    TEST_ASSERT(gpui_renderer_resize(r_oom, 4096U, 4096U) == GPUI_ERR_OUT_OF_MEMORY);
    gpui_arena_t oom_arena;
    TEST_ASSERT(gpui_arena_init(&oom_arena, 65536U, 65536U) == GPUI_OK);
    gpui_scene_t oom_sc = {0};
    TEST_ASSERT(gpui_scene_begin(&oom_sc, &oom_arena, 128.0f, 128.0f, 8U, 4U) == GPUI_OK);
    gpui_scene_finish(&oom_sc);
    TEST_ASSERT(gpui_renderer_render(r_oom, &oom_sc, 0xFF112233U, nullptr, 0U, 0U) == GPUI_OK);
    gpui_arena_destroy(&oom_arena);
    gpui_renderer_destroy(r_oom);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(oom_dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(oom_dbg);
}

static void test_restore_list_anchor(void) {
    gpui_virtual_list_t vl;
    TEST_ASSERT(gpui_vlist_init(&vl, 64, 24, 120, 3, gpui_allocator_system()) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 40, 3.5) == GPUI_OK);
    TEST_ASSERT(vl.scroll_offset == 963.5);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 40, (double)NAN) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 40, -1.0) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 64, 0) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 40, 24) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(vl.scroll_offset == 963.5);
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 2, 35.5) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 40, 3.5) == GPUI_OK);
    TEST_ASSERT(vl.scroll_offset == 975.0);
    size_t index;
    double offset;
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 40 && offset == 3.5);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 63, 1) == GPUI_OK);
    TEST_ASSERT(vl.scroll_offset == gpui_fenwick_total(&vl.heights) - 120);
    gpui_vlist_destroy(&vl);
}

static void test_fractional_row_boundary(void) {
    gpui_virtual_list_t vl;
    TEST_ASSERT(gpui_vlist_init(&vl, 100, 0.1, 1.0f, 0, gpui_allocator_system()) == GPUI_OK);
    for (size_t row = 1; row < 90; ++row) {
        double boundary = gpui_fenwick_prefix_sum(&vl.heights, row);
        gpui_vlist_scroll_to(&vl, boundary);
        size_t index;
        double offset;
        TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
        TEST_ASSERT(index == row && offset == 0.0);
        TEST_ASSERT(gpui_vlist_visible_range(&vl).start_index == row);
        TEST_ASSERT(gpui_fenwick_find_offset(&vl.heights, nextafter(boundary, 0.0)) == row - 1);
    }
    gpui_vlist_destroy(&vl);
}

static void test_virtual_list_logical_scroll_top(void) {
    gpui_virtual_list_t vl;
    size_t index = 99U;
    double offset = -1.0;
    TEST_ASSERT(gpui_vlist_init(&vl, 0U, 30.0, 12.0f, 5U, gpui_allocator_system()) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(nullptr, &index, &offset) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, nullptr, &offset) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, nullptr) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_ERR_NOT_FOUND);
    TEST_ASSERT(index == 99U && offset == -1.0);
    gpui_vlist_destroy(&vl);

    TEST_ASSERT(gpui_vlist_init(&vl, 16U, 30.0, 12.0f, 5U, gpui_allocator_system()) == GPUI_OK);
    const double below = nextafter(90.0, 0.0);
    gpui_vlist_scroll_to(&vl, below);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 2U && offset == below - 60.0);
    gpui_vlist_scroll_to(&vl, 90.0);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 3U && offset == 0.0);
    const double above = nextafter(90.0, 100.0);
    gpui_vlist_scroll_to(&vl, above);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 3U && offset == above - 90.0);
    gpui_vlist_scroll_to(&vl, 89.75);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 2U && offset == 29.75);
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 0U, 12.5) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 3U && offset == 17.25);
    gpui_vlist_scroll_to(&vl, 999.0);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 15U && offset == 18.0);
    vl.scroll_offset = (double)NAN;
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(index == 15U && offset == 18.0);
    gpui_vlist_destroy(&vl);
}

static void test_virtual_list_range_vs_linear(void) {
    /* Include powers of two and truncated right subtrees. Quarter-pixel
     * heights make exact boundary comparisons independent of rounding. */
    const size_t counts[] = {1U, 31U, 32U, 33U, 257U};
    const uint32_t overscans[] = {0U, 3U, UINT32_MAX};
    for (size_t c = 0U; c < sizeof(counts) / sizeof(counts[0]); ++c) {
        const size_t n = counts[c];
        gpui_virtual_list_t vl;
        TEST_ASSERT(gpui_vlist_init(&vl, n, 8.0, 7.5f, 0U, gpui_allocator_system()) == GPUI_OK);
        double prefix[258];
        for (size_t k = 0U; k < 500U; ++k) {
            size_t row = (k * 53U) % n;
            double height = k < 80U ? 8.0 : (double)(1U + (k * 17U) % 127U) * 0.25;
            TEST_ASSERT(gpui_vlist_set_item_height(&vl, row, height) == GPUI_OK);
            prefix[0] = 0.0;
            for (size_t i = 0U; i < n; ++i) {
                prefix[i + 1U] = prefix[i] + gpui_fenwick_get(&vl.heights, i);
            }
            vl.overscan = overscans[k % 3U];
            double offset = prefix[(k * 97U) % (n + 1U)] + (double)(k % 5U) * 0.25 - 0.5;
            gpui_vlist_scroll_to(&vl, offset);
            size_t start = 0U, end = 1U;
            while (start + 1U < n && prefix[start + 1U] <= vl.scroll_offset) { ++start; }
            while (end < n && prefix[end] <= vl.scroll_offset + (double)vl.viewport_height) { ++end; }
            size_t logical_index;
            double within;
            TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &logical_index, &within) == GPUI_OK);
            TEST_ASSERT_EQ_U64(logical_index, start);
            TEST_ASSERT(within == vl.scroll_offset - prefix[start]);
            for (uint32_t i = 0U; i < vl.overscan && (start > 0U || end < n); ++i) {
                if (start > 0U) { --start; }
                if (end < n) { ++end; }
            }
            gpui_visible_range_t range = gpui_vlist_visible_range(&vl);
            TEST_ASSERT_EQ_U64(range.start_index, start);
            TEST_ASSERT_EQ_U64(range.end_index, end);
            TEST_ASSERT(range.first_item_y == prefix[start] - vl.scroll_offset);
        }
        gpui_vlist_destroy(&vl);
    }
}

static void test_uniform_list_inputs(void) {
    gpui_virtual_list_t vl;
    gpui_allocator_t alloc = gpui_allocator_system();
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 2U, 0.0, 1.0f, 0U, alloc) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 2U, 1.5, 1.0f, 0U, alloc) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 2U, (double)NAN, 1.0f, 0U, alloc) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 2U, 0x1p52, 1.0f, 0U, alloc) != GPUI_OK);
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 2U, 1.0, 0.0f, 0U, alloc) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 2U, 1.0, 1.0f, 0U, (gpui_allocator_t){0}) == GPUI_ERR_INVALID_ARG);

    size_t index;
    double offset;
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 0U, 24.0, 1.0f, 0U, alloc) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_ERR_NOT_FOUND);
    TEST_ASSERT(gpui_vlist_visible_range(&vl).end_index == 0U);
    TEST_ASSERT(gpui_fenwick_total(&vl.heights) == 0.0);
    gpui_vlist_destroy(&vl);

    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 1U, 0x1p53 - 1.0, 1.0f, 0U, alloc) == GPUI_OK);
    TEST_ASSERT(gpui_fenwick_get(&vl.heights, 0U) == 0x1p53 - 1.0);
    vl.viewport_height = 0.25f;
    gpui_vlist_scroll_to(&vl, 0x1p53);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 0U && offset == 0x1p53 - 2.0);
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 0, 0.25) == GPUI_OK);
    TEST_ASSERT(gpui_fenwick_total(&vl.heights) == 0.25);
    TEST_ASSERT(gpui_fenwick_prefix_sum(&vl.heights, 1) == 0.25);
    gpui_vlist_destroy(&vl);

    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 100, 24, 12, 0, alloc) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 20, nextafter(24, 0)) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_logical_scroll_top(&vl, &index, &offset) == GPUI_OK);
    TEST_ASSERT(index == 20 && offset < 24 && offset > 23);
    gpui_vlist_destroy(&vl);
}

static void compare_list_boundaries(gpui_virtual_list_t *vl, gpui_virtual_list_t *eager) {
    TEST_ASSERT(vl->heights.count == eager->heights.count);
    TEST_ASSERT(gpui_fenwick_total(&vl->heights) == gpui_fenwick_total(&eager->heights));
    for (size_t i = 0U; i <= eager->heights.count; ++i) {
        double edge = gpui_fenwick_prefix_sum(&eager->heights, i);
        TEST_ASSERT(gpui_fenwick_prefix_sum(&vl->heights, i) == edge);
        TEST_ASSERT(gpui_fenwick_get(&vl->heights, i) == gpui_fenwick_get(&eager->heights, i));
        double probes[] = {nextafter(edge, -1.0), edge, nextafter(edge, edge + 1.0)};
        for (size_t j = 0U; j < sizeof(probes) / sizeof(probes[0]); ++j) {
            double y = probes[j];
            TEST_ASSERT(gpui_fenwick_find_offset(&vl->heights, y) == gpui_fenwick_find_offset(&eager->heights, y));
            gpui_vlist_scroll_to(vl, y);
            gpui_vlist_scroll_to(eager, y);
            TEST_ASSERT(vl->scroll_offset == eager->scroll_offset);
            size_t row, expected_row;
            double offset, expected_offset;
            TEST_ASSERT(gpui_vlist_logical_scroll_top(eager, &expected_row, &expected_offset) == GPUI_OK);
            TEST_ASSERT(gpui_vlist_logical_scroll_top(vl, &row, &offset) == GPUI_OK);
            TEST_ASSERT(row == expected_row && offset == expected_offset);
            gpui_visible_range_t range = gpui_vlist_visible_range(vl);
            gpui_visible_range_t expected = gpui_vlist_visible_range(eager);
            TEST_ASSERT(range.start_index == expected.start_index && range.end_index == expected.end_index);
            TEST_ASSERT(range.first_item_y == expected.first_item_y);
        }
    }
}

static void test_uniform_list_materialization(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    TEST_ASSERT(dbg != nullptr);
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(dbg);
    gpui_virtual_list_t vl, eager;
    TEST_ASSERT(gpui_vlist_init(&eager, 37U, 30.0, 60.0f, 2U, gpui_allocator_system()) == GPUI_OK);
    TEST_ASSERT(eager.heights.tree != nullptr && eager.heights.values != nullptr);
    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 37U, 30.0, 60.0f, 2U, alloc) == GPUI_OK);
    compare_list_boundaries(&vl, &eager);
    TEST_ASSERT(gpui_vlist_scroll_to_item(&vl, 13U, 4.5) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 3U, 30.0) == GPUI_OK);
    TEST_ASSERT(gpui_fenwick_set(&vl.heights, 3U, 30.0) == GPUI_OK);
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 37U, 20.0) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 3U, 0.0) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(vl.heights.tree == nullptr && vl.heights.values == nullptr);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).total_allocs, 0U);

    for (uint64_t n = 0U; n < 2U; ++n) {
        gpui_debug_allocator_set_fail_after(dbg, n);
        TEST_ASSERT(gpui_vlist_set_item_height(&vl, 3U, 12.5) == GPUI_ERR_OUT_OF_MEMORY);
        gpui_debug_allocator_clear_fail(dbg);
        TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
        TEST_ASSERT(vl.heights.tree == nullptr && vl.heights.values == nullptr);
        TEST_ASSERT(vl.scroll_offset == 394.5);
        TEST_ASSERT(gpui_fenwick_get(&vl.heights, 3U) == 30.0);
        TEST_ASSERT(gpui_fenwick_total(&vl.heights) == 1110.0);
        TEST_ASSERT(gpui_vlist_visible_range(&vl).start_index == 11U);
    }
    TEST_ASSERT(gpui_vlist_set_item_height(&vl, 3U, 12.5) == GPUI_OK);
    TEST_ASSERT(vl.heights.tree != nullptr && vl.heights.values != nullptr);
    TEST_ASSERT(gpui_vlist_set_item_height(&eager, 3U, 12.5) == GPUI_OK);
    compare_list_boundaries(&vl, &eager);
    gpui_vlist_destroy(&vl);

    TEST_ASSERT(gpui_vlist_init_uniform(&vl, 37U, 30.0, 60.0f, 2U, alloc) == GPUI_OK);
    TEST_ASSERT(gpui_fenwick_set(&vl.heights, 3U, 12.5) == GPUI_OK);
    TEST_ASSERT(vl.heights.tree != nullptr && vl.heights.values != nullptr);
    compare_list_boundaries(&vl, &eager);
    gpui_vlist_destroy(&vl);
    gpui_vlist_destroy(&eager);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    printf("=== test_widgets_e2e ===\n");
    RUN_TEST(test_e2e_widgets_zero_steady_alloc_and_idle_skip);
    RUN_TEST(test_events_coalescing_and_keymap);
    RUN_TEST(test_animations_and_nan_guards);
    RUN_TEST(test_regression_audit_fixes);
    RUN_TEST(test_restore_list_anchor);
    RUN_TEST(test_fractional_row_boundary);
    RUN_TEST(test_virtual_list_logical_scroll_top);
    RUN_TEST(test_virtual_list_range_vs_linear);
    RUN_TEST(test_uniform_list_inputs);
    RUN_TEST(test_uniform_list_materialization);
    TEST_SUMMARY();
}
