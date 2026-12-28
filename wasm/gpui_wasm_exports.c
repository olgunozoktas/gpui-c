/*
 * GPUI-C WebAssembly Public Export Bridge
 * Exposes the real ISO C23 GPUI-C engine (App, Window, Reactive DAG, SoA Layout,
 * Piece Table, VirtualList, 2-Pass CSR Tile SIMD128 Renderer, GPUI-Kit C Widgets)
 * with zero JS runtime dependencies and zero-copy RGBA8 linear-memory blitting.
 */
#include "gpui/gpui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WASM_EXPORT __attribute__((visibility("default"), used))

WASM_EXPORT int32_t gpui_wasm_init(uint32_t width, uint32_t height);
WASM_EXPORT int32_t gpui_wasm_render(float ptr_x, float ptr_y, uint32_t ptr_down, uint32_t ptr_clicked, int32_t force_theme);
WASM_EXPORT uint32_t gpui_wasm_fb_ptr(void);
WASM_EXPORT uint32_t gpui_wasm_fb_width(void);
WASM_EXPORT uint32_t gpui_wasm_fb_height(void);
WASM_EXPORT uint32_t gpui_wasm_fb_hash_lo(void);
WASM_EXPORT double gpui_wasm_last_frame_ms(void);
WASM_EXPORT uint32_t gpui_wasm_last_frame_allocs(void);
WASM_EXPORT uint32_t gpui_wasm_last_tiles_drawn(void);
WASM_EXPORT uint32_t gpui_wasm_last_draw_calls(void);
WASM_EXPORT uint32_t gpui_wasm_simd_level(void);
WASM_EXPORT uint32_t gpui_wasm_click_count(void);
WASM_EXPORT uint32_t gpui_wasm_is_dark(void);
WASM_EXPORT float gpui_wasm_slider_val(void);
WASM_EXPORT uint32_t gpui_wasm_active_tab(void);
WASM_EXPORT double gpui_wasm_bench_blend_us(uint32_t pixels, uint32_t use_simd);
WASM_EXPORT double gpui_wasm_bench_layout_us(uint32_t groups, uint32_t leaves_per_group);
WASM_EXPORT double gpui_wasm_bench_vlist_us(uint32_t items);
WASM_EXPORT int32_t gpui_wasm_self_test(void);

typedef struct wasm_demo_state {
    gpui_debug_allocator_t *dbg;
    gpui_app_t *app;
    gpui_window_t *win;
    gpui_theme_t theme_dark;
    gpui_theme_t theme_light;
    gpui_a11y_tree_t a11y;
    gpui_data_table_t table;
    gpui_code_editor_t editor;
    gpui_dock_tree_t dock;

    bool dark_mode;
    bool simd_enabled_ui;
    bool accordion_open;
    float slider_val;
    uint32_t active_tab;
    uint32_t click_count;
    float ptr_x;
    float ptr_y;
    bool ptr_down;
    bool ptr_clicked;
    uint64_t last_frame_allocs;
    double last_frame_ms;
    bool initialized;
} wasm_demo_state_t;

static wasm_demo_state_t g_demo = {0};

static void wasm_render_cb(gpui_window_t *win, void *user_ctx) {
    wasm_demo_state_t *st = (wasm_demo_state_t *)user_ctx;
    const gpui_theme_t *th = st->dark_mode ? &st->theme_dark : &st->theme_light;
    gpui_a11y_begin_frame(&st->a11y);

    uint32_t w = 800U, h = 500U;
    float scale = 1.0f;
    gpui_window_get_size(win, &w, &h, &scale);

    gpui_widget_ctx_t ctx = {
        .win = win,
        .theme = th,
        .a11y = &st->a11y,
        .pointer_x = st->ptr_x,
        .pointer_y = st->ptr_y,
        .pointer_down = st->ptr_down,
        .pointer_just_clicked = st->ptr_clicked,
    };

    gpui_dock_layout(&st->dock, (gpui_rect_f_t){12.0f, 12.0f, (float)w - 24.0f, (float)h - 24.0f});
    gpui_dock_paint(&ctx, &st->dock);

    /* Left Pane Controls */
    if (gpui_kit_button(&ctx, 10ULL, (gpui_rect_f_t){26.0f, 52.0f, 196.0f, 34.0f}, "Trigger Action", GPUI_BTN_PRIMARY, false)) {
        st->click_count += 1U;
    }
    if (gpui_kit_button(&ctx, 11ULL, (gpui_rect_f_t){26.0f, 94.0f, 196.0f, 32.0f}, "Reset Counter", GPUI_BTN_SECONDARY, false)) {
        st->click_count = 0U;
    }
    (void)gpui_kit_checkbox(&ctx, 12ULL, (gpui_rect_f_t){26.0f, 138.0f, 196.0f, 26.0f}, "CSR Tile Binning", &st->simd_enabled_ui);
    (void)gpui_kit_switch(&ctx, 13ULL, (gpui_rect_f_t){26.0f, 174.0f, 196.0f, 26.0f}, "Dark Theme", &st->dark_mode);
    (void)gpui_kit_slider(&ctx, 14ULL, (gpui_rect_f_t){26.0f, 214.0f, 196.0f, 24.0f}, 0.0f, 100.0f, &st->slider_val);
    gpui_kit_progress(&ctx, 15ULL, (gpui_rect_f_t){26.0f, 248.0f, 196.0f, 10.0f}, st->slider_val / 100.0f);

    char stat_line[64];
    snprintf(stat_line, sizeof(stat_line), "Clicks: %u | Val: %.0f%%", st->click_count, (double)st->slider_val);
    (void)gpui_window_paint_text(win, 26.0f, 272.0f, stat_line, strlen(stat_line), th->font_size_sm, th->text_secondary);

    char alloc_line[64];
    snprintf(alloc_line, sizeof(alloc_line), "Heap/frame: %u allocs", (unsigned)st->last_frame_allocs);
    gpui_kit_badge(&ctx, (gpui_rect_f_t){26.0f, 302.0f, 196.0f, 26.0f}, alloc_line, th->accent_success, th->accent_primary_fg);

    const char *simd_tag = gpui_simd_get()->level == GPUI_SIMD_LEVEL_WASM128 ? "WASM SIMD128" : "WASM Scalar";
    gpui_kit_badge(&ctx, (gpui_rect_f_t){26.0f, 338.0f, 196.0f, 26.0f}, simd_tag, th->accent_primary, th->accent_primary_fg);

    gpui_kit_toast(&ctx, (gpui_rect_f_t){26.0f, (float)h - 68.0f, 196.0f, 40.0f}, "Live ISO C23 Engine", th->accent_primary);

    /* Right Workspace Pane */
    float rx = 256.0f;
    float rw = (float)w - rx - 24.0f;
    static const char *const kTabs[] = {"Code Editor", "100K Table", "Architecture"};
    (void)gpui_kit_tabs(&ctx, 20ULL, (gpui_rect_f_t){rx, 50.0f, rw, 34.0f}, kTabs, 3U, &st->active_tab);

    if (st->active_tab == 0U) {
        gpui_editor_paint(&ctx, &st->editor, (gpui_rect_f_t){rx, 94.0f, rw, (float)h - 120.0f});
    } else if (st->active_tab == 1U) {
        gpui_table_paint_chrome(&ctx, &st->table, (gpui_rect_f_t){rx, 94.0f, rw, (float)h - 120.0f});
    } else {
        (void)gpui_kit_accordion_header(&ctx, 30ULL, (gpui_rect_f_t){rx, 96.0f, rw, 34.0f}, "Zero-Runtime WASM Pipeline", &st->accordion_open);
        static const char *const kLines[] = {
            "1. ISO C23 Core compiled via clang-18 --target=wasm32",
            "2. Zero Node.js, Zero Emscripten, Zero npm packages",
            "3. Double-Buffered Frame Arena (0 steady-state allocs)",
            "4. 2-Pass CSR 64x64 Tile SIMD128 Software Renderer",
            "5. Zero-Copy Linear Memory -> Canvas ImageData blit",
            "6. TLA+/TLC (6/6) + CBMC (63/63) verified core models",
        };
        float ly = 144.0f;
        for (size_t i = 0U; i < 6U; ++i) {
            (void)gpui_window_paint_text(win, rx + 12.0f, ly, kLines[i], strlen(kLines[i]), th->font_size_sm, th->text_primary);
            ly += 26.0f;
        }
    }
}

WASM_EXPORT int32_t gpui_wasm_init(uint32_t width, uint32_t height) {
    if (width < 320U) { width = 800U; }
    if (height < 240U) { height = 500U; }
    if (g_demo.initialized) {
        (void)gpui_window_resize(g_demo.win, width, height, 1.0f);
        gpui_window_invalidate(g_demo.win);
        return 0;
    }

    g_demo.dbg = gpui_debug_allocator_create(0U);
    if (g_demo.dbg == nullptr) { return -1; }
    gpui_allocator_t alloc = gpui_debug_allocator_as_base(g_demo.dbg);

    gpui_app_config_t cfg = gpui_app_config_default();
    cfg.worker_threads = 1U;
    cfg.frame_arena_reserve_bytes = 2U * 1024U * 1024U;
    cfg.max_entities = 4096U;
    cfg.max_layout_nodes = 8192U;
    cfg.preferred_backend = GPUI_BACKEND_SOFTWARE_SIMD;
    cfg.allocator = alloc;

    g_demo.app = gpui_app_create(&cfg);
    if (g_demo.app == nullptr) { return -2; }

    gpui_window_desc_t wd = {
        .title = "GPUI-C WebAssembly",
        .width = width,
        .height = height,
        .scale_factor = 1.0f,
        .target_hz = 120U,
        .platform = GPUI_PLATFORM_HEADLESS,
    };
    g_demo.win = gpui_window_create(g_demo.app, &wd);
    if (g_demo.win == nullptr) { return -3; }

    g_demo.theme_dark = gpui_kit_theme_dark();
    g_demo.theme_light = gpui_kit_theme_light();
    g_demo.dark_mode = true;
    g_demo.simd_enabled_ui = true;
    g_demo.accordion_open = true;
    g_demo.slider_val = 68.0f;
    g_demo.active_tab = 0U;

    if (gpui_a11y_init(&g_demo.a11y, 128U, alloc) != GPUI_OK) { return -4; }

    gpui_table_column_t cols[3] = {
        {.title = "Subsystem", .width = 160.0f, .min_width = 80.0f},
        {.title = "Algorithm", .width = 180.0f, .min_width = 80.0f},
        {.title = "Median", .width = 110.0f, .min_width = 60.0f},
    };
    if (gpui_table_init(&g_demo.table, cols, 3U, 100000U, 24.0f, 340.0f, alloc) != GPUI_OK) { return -5; }

    static const char kSampleCode[] =
        "/* GPUI-C running LIVE in WebAssembly SIMD128 */\n"
        "#include \"gpui/gpui.h\"\n\n"
        "void render_ui(gpui_window_t *win, gpui_theme_t *th) {\n"
        "    gpui_widget_ctx_t ctx = {.win = win, .theme = th};\n"
        "    if (gpui_kit_button(&ctx, 1, r, \"Run\", 0, false)) {\n"
        "        /* Zero steady-state heap allocations! */\n"
        "    }\n"
        "}\n"
        "// 2-Pass CSR 64x64 Tile Renderer + PieceTable\n";
    if (gpui_editor_init(&g_demo.editor, kSampleCode, sizeof(kSampleCode) - 1U, alloc) != GPUI_OK) { return -6; }

    gpui_dock_init(&g_demo.dock, 1U, "GPUI-Kit Controls");
    uint32_t right_leaf = 0U;
    (void)gpui_dock_split(&g_demo.dock, 0U, GPUI_SPLIT_HORIZONTAL, 0.30f, 2U, "Workspace", &right_leaf);

    gpui_window_set_render_cb(g_demo.win, wasm_render_cb, &g_demo);

    /* Warm-up frame so caches populate before steady-state measurement */
    bool rendered = false;
    (void)gpui_window_step_frame(g_demo.win, g_demo.theme_dark.bg_canvas, &rendered);
    g_demo.initialized = true;
    return 0;
}

WASM_EXPORT int32_t gpui_wasm_render(
    float ptr_x,
    float ptr_y,
    uint32_t ptr_down,
    uint32_t ptr_clicked,
    int32_t force_theme) {
    if (!g_demo.initialized) { return -1; }
    g_demo.ptr_x = ptr_x;
    g_demo.ptr_y = ptr_y;
    g_demo.ptr_down = (ptr_down != 0U);
    g_demo.ptr_clicked = (ptr_clicked != 0U);
    if (force_theme == 0) { g_demo.dark_mode = false; }
    else if (force_theme == 1) { g_demo.dark_mode = true; }

    gpui_window_invalidate(g_demo.win);
    gpui_debug_allocator_reset_frame_counters(g_demo.dbg);
    uint64_t t0 = gpui_time_now_ns();
    bool rendered = false;
    uint32_t bg = g_demo.dark_mode ? g_demo.theme_dark.bg_canvas : g_demo.theme_light.bg_canvas;
    gpui_status_t st = gpui_window_step_frame(g_demo.win, bg, &rendered);
    uint64_t t1 = gpui_time_now_ns();

    g_demo.last_frame_ms = (double)(t1 - t0) / 1e6;
    g_demo.last_frame_allocs = gpui_debug_allocator_stats(g_demo.dbg).frame_allocs;
    return st == GPUI_OK ? (rendered ? 1 : 0) : -2;
}

WASM_EXPORT uint32_t gpui_wasm_fb_ptr(void) {
    if (!g_demo.initialized) { return 0U; }
    uint32_t w = 0U, h = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(g_demo.win), &w, &h);
    return (uint32_t)(uintptr_t)fb;
}

WASM_EXPORT uint32_t gpui_wasm_fb_width(void) {
    if (!g_demo.initialized) { return 0U; }
    uint32_t w = 0U, h = 0U;
    (void)gpui_renderer_framebuffer(gpui_window_renderer(g_demo.win), &w, &h);
    return w;
}

WASM_EXPORT uint32_t gpui_wasm_fb_height(void) {
    if (!g_demo.initialized) { return 0U; }
    uint32_t w = 0U, h = 0U;
    (void)gpui_renderer_framebuffer(gpui_window_renderer(g_demo.win), &w, &h);
    return h;
}

WASM_EXPORT uint32_t gpui_wasm_fb_hash_lo(void) {
    if (!g_demo.initialized) { return 0U; }
    return (uint32_t)gpui_renderer_framebuffer_hash(gpui_window_renderer(g_demo.win));
}

WASM_EXPORT double gpui_wasm_last_frame_ms(void) { return g_demo.last_frame_ms; }
WASM_EXPORT uint32_t gpui_wasm_last_frame_allocs(void) { return (uint32_t)g_demo.last_frame_allocs; }
WASM_EXPORT uint32_t gpui_wasm_last_tiles_drawn(void) {
    return g_demo.initialized ? gpui_renderer_stats(gpui_window_renderer(g_demo.win)).last_tiles_drawn : 0U;
}
WASM_EXPORT uint32_t gpui_wasm_last_draw_calls(void) {
    return g_demo.initialized ? gpui_renderer_stats(gpui_window_renderer(g_demo.win)).last_draw_calls : 0U;
}
WASM_EXPORT uint32_t gpui_wasm_simd_level(void) { return (uint32_t)gpui_simd_get()->level; }
WASM_EXPORT uint32_t gpui_wasm_click_count(void) { return g_demo.click_count; }
WASM_EXPORT uint32_t gpui_wasm_is_dark(void) { return g_demo.dark_mode ? 1U : 0U; }
WASM_EXPORT float gpui_wasm_slider_val(void) { return g_demo.slider_val; }
WASM_EXPORT uint32_t gpui_wasm_active_tab(void) { return g_demo.active_tab; }

/* Live in-browser microbenchmarks (returns elapsed microseconds) */
WASM_EXPORT double gpui_wasm_bench_blend_us(uint32_t pixels, uint32_t use_simd) {
    if (pixels == 0U || pixels > 2073600U) { pixels = 518400U; }
    uint32_t *buf = (uint32_t *)aligned_alloc(64U, (size_t)pixels * sizeof(uint32_t));
    if (buf == nullptr) { return -1.0; }
    memset(buf, 0x30, (size_t)pixels * sizeof(uint32_t));
    uint32_t solid = gpui_rgba8_premultiply(gpui_rgba8(59U, 130U, 246U, 140U));
    const gpui_simd_ops_t *ops = use_simd != 0U ? gpui_simd_get() : gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    ops->blend_solid_rgba8(buf, solid, pixels); /* warm-up */
    uint64_t t0 = gpui_time_now_ns();
    for (uint32_t r = 0U; r < 10U; ++r) {
        ops->blend_solid_rgba8(buf, solid, pixels);
    }
    uint64_t t1 = gpui_time_now_ns();
    volatile uint32_t sink = buf[pixels - 1U];
    (void)sink;
    free(buf);
    return (double)(t1 - t0) / (10.0 * 1e3);
}

WASM_EXPORT double gpui_wasm_bench_layout_us(uint32_t groups, uint32_t leaves_per_group) {
    uint32_t total = 1U + groups + groups * leaves_per_group;
    gpui_allocator_t alloc = gpui_allocator_system();
    gpui_layout_engine_t *le = gpui_layout_create(total, alloc);
    if (le == nullptr) { return -1.0; }
    gpui_layout_style_t rs = gpui_layout_style_default();
    rs.flex_dir = GPUI_FLEX_COL;
    gpui_layout_id_t root = 0U;
    (void)gpui_layout_add_node(le, GPUI_LAYOUT_INVALID, &rs, &root);
    for (uint32_t g = 0U; g < groups; ++g) {
        gpui_layout_style_t gs = gpui_layout_style_default();
        gs.height = 32.0f;
        gpui_layout_id_t grp = 0U;
        (void)gpui_layout_add_node(le, root, &gs, &grp);
        for (uint32_t i = 0U; i < leaves_per_group; ++i) {
            gpui_layout_style_t ls = gpui_layout_style_default();
            ls.width = 24.0f;
            gpui_layout_id_t leaf = 0U;
            (void)gpui_layout_add_node(le, grp, &ls, &leaf);
        }
    }
    (void)gpui_layout_compute(le, root, 1280.0f, 720.0f);
    uint64_t t0 = gpui_time_now_ns();
    (void)gpui_layout_compute(le, root, 1281.0f, 720.0f);
    uint64_t t1 = gpui_time_now_ns();
    gpui_layout_destroy(le);
    return (double)(t1 - t0) / 1e3;
}

WASM_EXPORT double gpui_wasm_bench_vlist_us(uint32_t items) {
    if (items < 1000U || items > 1000000U) { items = 200000U; }
    gpui_virtual_list_t vl;
    if (gpui_vlist_init(&vl, items, 28.0, 900.0f, 5U, gpui_allocator_system()) != GPUI_OK) { return -1.0; }
    uint64_t t0 = gpui_time_now_ns();
    uint64_t acc = 0U;
    for (uint32_t r = 0U; r < 200U; ++r) {
        gpui_vlist_scroll_to(&vl, (double)((r * 19937U) % (items * 20U)));
        gpui_visible_range_t vr = gpui_vlist_visible_range(&vl);
        acc += vr.start_index + vr.end_index;
    }
    uint64_t t1 = gpui_time_now_ns();
    volatile uint64_t sink = acc;
    (void)sink;
    gpui_vlist_destroy(&vl);
    return (double)(t1 - t0) / (200.0 * 1e3);
}

/* Self-contained in-WASM verification test (returns 0 on full PASS) */
WASM_EXPORT int32_t gpui_wasm_self_test(void) {
    /* 1. SIMD vs Scalar equivalence for blend, hit_test, utf8 */
    const gpui_simd_ops_t *sc = gpui_simd_get_for_level(GPUI_SIMD_LEVEL_SCALAR);
    const gpui_simd_ops_t *ac = gpui_simd_get();
    uint32_t a[37], b[37];
    for (size_t i = 0U; i < 37U; ++i) { a[i] = b[i] = 0xFF203040U + (uint32_t)i; }
    uint32_t col = gpui_rgba8_premultiply(gpui_rgba8(200U, 100U, 50U, 160U));
    sc->blend_solid_rgba8(a, col, 37U);
    ac->blend_solid_rgba8(b, col, 37U);
    if (memcmp(a, b, sizeof(a)) != 0) { return 1; }

    /* 2. PieceTable borrow-free SWAR \n\v check */
    const char trap[] = "aaaaaaaaa\n\v\v\v\v\v\v\v";
    gpui_piece_table_t *pt = gpui_piece_table_create(trap, sizeof(trap) - 1U, gpui_allocator_system());
    if (pt == nullptr || gpui_piece_table_line_count(pt) != 2U) { return 2; }
    (void)gpui_piece_table_insert(pt, 9U, "Z", 1U);
    bool ok_pt = (gpui_piece_table_line_count(pt) == 2U);
    gpui_piece_table_destroy(pt);
    if (!ok_pt) { return 3; }

    /* 3. Init + steady-state 0 heap allocation render check */
    if (gpui_wasm_init(800U, 500U) != 0) { return 4; }
    if (gpui_wasm_render(100.0f, 70.0f, 0U, 1U, -1) != 1) { return 5; }
    if (gpui_wasm_last_frame_allocs() != 0U) { return 6; }
    if (gpui_wasm_click_count() != 1U) { return 7; }
    if (gpui_wasm_fb_hash_lo() == 0U) { return 8; }
    return 0;
}
