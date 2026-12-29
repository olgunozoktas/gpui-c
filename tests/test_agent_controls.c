#include "gpui/gpui.h"
#include "test_framework.h"

#define SAVE_ID UINT64_C(0x200000001)
#define CLEAR UINT32_C(0xff123456)

typedef struct controls {
    bool checked, enabled, expanded, disabled, hide;
    float slider;
    uint32_t tab, saves;
} controls_t;

static void paint(gpui_window_t *win, void *data) {
    controls_t *c = data;
    gpui_theme_t theme = gpui_kit_theme_light();
    gpui_widget_ctx_t ctx = {.win=win, .theme=&theme};
    gpui_rect_f_t r = {6, 6, 160, 26};
    if (!c->hide && gpui_kit_button(&ctx, SAVE_ID, r, "Save", GPUI_BTN_PRIMARY, c->disabled)) ++c->saves;
    r.y += 32;
    (void)gpui_kit_checkbox(&ctx, 1, r, "Check", &c->checked);
    r.y += 32;
    (void)gpui_kit_switch(&ctx, 2, r, "Enable", &c->enabled);
    r.y += 32;
    (void)gpui_kit_accordion_header(&ctx, 3, r, "Options", &c->expanded);
    r.y += 32;
    (void)gpui_kit_slider(&ctx, 4, r, -10, 10, &c->slider);
    r.y += 32;
    const char *labels[] = {"First", "Second"};
    (void)gpui_kit_tabs(&ctx, 5, r, labels, 2, &c->tab);
    r.y += 32;
    gpui_kit_progress(&ctx, 7, r, 0.4f);
    gpui_a11y_node_t custom = {.id=8, .role=GPUI_A11Y_BUTTON, .bounds=r};
    (void)gpui_window_agent_emit(win, &custom);
}

static bool frame(gpui_window_t *win) {
    bool painted = false;
    return gpui_window_step_frame(win, CLEAR, &painted) == GPUI_OK && painted;
}

static void control_contract(void) {
    controls_t c = {0};
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="controls", .width=180, .height=240, .scale_factor=1,
                               .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    gpui_window_set_render_cb(win, paint, &c);
    uint32_t pixel;
    TEST_ASSERT(gpui_window_agent_pixel(win, 0, 0, &pixel) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(frame(win));
    TEST_ASSERT(gpui_window_agent_pixel(win, 179, 239, &pixel) == GPUI_OK && pixel == CLEAR);
    TEST_ASSERT(gpui_window_agent_pixel(win, 180, 239, &pixel) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_window_agent_pixel(win, 16, 16, &pixel) == GPUI_OK &&
                pixel == gpui_kit_theme_light().accent_primary);
    gpui_a11y_node_t copy;
    TEST_ASSERT(gpui_window_agent_properties(win, SAVE_ID, &copy) == GPUI_OK);
    TEST_ASSERT(copy.id == SAVE_ID && copy.bounds.w == 160 && !strcmp(copy.label, "Save"));
    TEST_ASSERT(gpui_window_agent_actions(win, SAVE_ID) == (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS));
    TEST_ASSERT(gpui_window_agent_click(win, 42) == GPUI_ERR_NOT_FOUND);
    TEST_ASSERT(gpui_window_agent_click(win, 8) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(gpui_window_agent_focus(win, 7) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(gpui_window_agent_set_expanded(win, SAVE_ID, true) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(gpui_window_agent_focus(win, SAVE_ID) == GPUI_OK);
    TEST_ASSERT(gpui_window_agent_click(win, 1) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(frame(win) && !c.saves && !c.checked);
    TEST_ASSERT(gpui_window_agent_find(win, SAVE_ID)->focused);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK && frame(win) && c.saves == 1);
    TEST_ASSERT(gpui_window_agent_set_checked(win, 1, true) == GPUI_OK && frame(win) && c.checked);
    TEST_ASSERT(gpui_window_agent_set_checked(win, 1, true) == GPUI_OK && frame(win) && c.checked);
    TEST_ASSERT(gpui_window_agent_click(win, 2) == GPUI_OK && frame(win) && c.enabled);
    TEST_ASSERT(gpui_window_agent_set_expanded(win, 3, true) == GPUI_OK && frame(win) && c.expanded);
    TEST_ASSERT(gpui_window_agent_set_value(win, 4, NAN) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_window_agent_set_value(win, 4, 22) == GPUI_OK && frame(win) && c.slider == 10);
    TEST_ASSERT(gpui_window_agent_find(win, 4)->value_num == 10);
    TEST_ASSERT(gpui_window_agent_select_tab(win, 6) == GPUI_OK && frame(win) && c.tab == 1);
    TEST_ASSERT(gpui_window_agent_click(win, 5) == GPUI_OK && frame(win) && c.tab == 0);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.disabled = true;
    TEST_ASSERT(frame(win) && c.saves == 1 && !gpui_window_agent_actions(win, SAVE_ID));
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_ERR_INVALID_STATE);
    c.disabled = false;
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win) && gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.hide = true;
    TEST_ASSERT(frame(win) && c.saves == 1);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_ERR_NOT_FOUND);
    c.hide = false;
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win) && c.saves == 1);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(control_contract);
    TEST_SUMMARY();
}
