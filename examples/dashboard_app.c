#include "gpui/gpui.h"

#include <stdio.h>
#include <string.h>

typedef struct app_state {
    gpui_theme_t theme;
    gpui_dock_tree_t dock;
    gpui_data_table_t table;
    gpui_code_editor_t editor;
    bool simd_enabled;
    bool dark_mode;
    bool section_open;
    float load_pct;
    uint32_t tab;
} app_state_t;

static void render_dashboard(gpui_window_t *win, void *ctx_ptr) {
    app_state_t *s = (app_state_t *)ctx_ptr;
    uint32_t w = 0U, h = 0U;
    gpui_window_get_size(win, &w, &h, nullptr);

    gpui_widget_ctx_t ctx = {.win = win, .theme = &s->theme};
    gpui_dock_layout(&s->dock, (gpui_rect_f_t){12.0f, 12.0f, (float)w - 24.0f, (float)h - 24.0f});
    gpui_dock_paint(&ctx, &s->dock);

    (void)gpui_kit_button(&ctx, 1U, (gpui_rect_f_t){28.0f, 54.0f, 160.0f, 36.0f}, "Deploy Build", GPUI_BTN_PRIMARY, false);
    (void)gpui_kit_button(&ctx, 2U, (gpui_rect_f_t){28.0f, 100.0f, 160.0f, 34.0f}, "Run Benchmarks", GPUI_BTN_SECONDARY, false);
    (void)gpui_kit_checkbox(&ctx, 3U, (gpui_rect_f_t){28.0f, 146.0f, 200.0f, 26.0f}, "AVX-512 Dispatch", &s->simd_enabled);
    (void)gpui_kit_switch(&ctx, 4U, (gpui_rect_f_t){28.0f, 182.0f, 200.0f, 26.0f}, "Dark Theme", &s->dark_mode);
    (void)gpui_kit_slider(&ctx, 5U, (gpui_rect_f_t){28.0f, 222.0f, 200.0f, 24.0f}, 0.0f, 100.0f, &s->load_pct);
    gpui_kit_progress(&ctx, 6U, (gpui_rect_f_t){28.0f, 258.0f, 200.0f, 10.0f}, s->load_pct / 100.0f);
    gpui_kit_badge(&ctx, (gpui_rect_f_t){28.0f, 286.0f, 110.0f, 24.0f}, "ISO C23", s->theme.accent_success, s->theme.accent_primary_fg);

    static const char *const kTabs[] = {"Telemetry", "Editor", "Perf"};
    (void)gpui_kit_tabs(&ctx, 10U, (gpui_rect_f_t){340.0f, 52.0f, 360.0f, 34.0f}, kTabs, 3U, &s->tab);
    (void)gpui_kit_accordion_header(&ctx, 20U, (gpui_rect_f_t){340.0f, 96.0f, 360.0f, 30.0f}, "Pipeline Stats", &s->section_open);
    gpui_table_paint_chrome(&ctx, &s->table, (gpui_rect_f_t){340.0f, 136.0f, 900.0f, 260.0f});
    gpui_editor_paint(&ctx, &s->editor, (gpui_rect_f_t){340.0f, 412.0f, 900.0f, 270.0f});
    gpui_kit_toast(&ctx, (gpui_rect_f_t){28.0f, 640.0f, 260.0f, 42.0f}, "GPUI-C Ready (0 frame allocs)", s->theme.accent_primary);
}

int main(int argc, char **argv) {
    const char *out_png = (argc > 1) ? argv[1] : "dashboard_1280x720.png";
    gpui_app_config_t cfg = gpui_app_config_default();
    gpui_app_t *app = gpui_app_create(&cfg);
    gpui_window_desc_t wd = {
        .title = "GPUI-C Native Dashboard",
        .width = 1280U,
        .height = 720U,
        .scale_factor = 1.0f,
        .target_hz = 120U,
        .platform = GPUI_PLATFORM_HEADLESS,
    };
    gpui_window_t *win = gpui_window_create(app, &wd);

    app_state_t st = {
        .theme = gpui_kit_theme_dark(),
        .simd_enabled = true,
        .dark_mode = true,
        .section_open = true,
        .load_pct = 78.0f,
        .tab = 0U,
    };
    gpui_dock_init(&st.dock, 1U, "Inspector");
    uint32_t right_idx = 0U;
    (void)gpui_dock_split(&st.dock, 0U, GPUI_SPLIT_HORIZONTAL, 0.25f, 2U, "GPUI-C Studio", &right_idx);

    gpui_table_column_t cols[3] = {
        {.title = "Metric", .width = 240.0f, .min_width = 100.0f},
        {.title = "P99", .width = 180.0f, .min_width = 80.0f},
        {.title = "Status", .width = 180.0f, .min_width = 80.0f},
    };
    (void)gpui_table_init(&st.table, cols, 3U, 100000U, 24.0f, 226.0f, gpui_allocator_system());
    const char *sample_code =
        "// GPUI-C ISO C23 Native GUI Framework\n"
        "#include <gpui/gpui.h>\n"
        "int main(void) {\n"
        "    gpui_app_t *app = gpui_app_create(nullptr);\n"
        "    return app != nullptr ? 0 : 1;\n"
        "}\n";
    (void)gpui_editor_init(&st.editor, sample_code, strlen(sample_code), gpui_allocator_system());

    gpui_window_set_render_cb(win, render_dashboard, &st);
    bool rendered = false;
    (void)gpui_window_step_frame(win, st.theme.bg_canvas, &rendered);
    gpui_status_t saved = rendered ? gpui_renderer_save_png(gpui_window_renderer(win), out_png) : GPUI_ERR_IO;

    gpui_render_stats_t rs = gpui_renderer_stats(gpui_window_renderer(win));
    if (saved != GPUI_OK) fprintf(stderr, "Could not write %s\n", out_png);
    else printf("Rendered %s via %s in %.3f ms (tiles=%u, batches=%u)\n",
           out_png, rs.backend_name, rs.last_render_ms, rs.last_tiles_drawn, rs.last_draw_calls);

    gpui_editor_destroy(&st.editor);
    gpui_table_destroy(&st.table);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    return saved == GPUI_OK ? 0 : 1;
}
