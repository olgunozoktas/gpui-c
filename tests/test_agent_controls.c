#include "gpui/gpui.h"
#include "test_framework.h"

#define SAVE_ID UINT64_C(0x20000000000001)
#define CLEAR UINT32_C(0xff123456)

typedef struct controls {
    uint64_t modal;
    bool declare, legacy_zero, opener, skip_overlay;
    uint32_t confirmations, paints;
    bool nested, press, tab_changed, wrap_tabs;
    float press_y;
    bool checked, enabled, expanded, disabled, hide;
    gpui_a11y_tree_t *mirror;
    float slider;
    uint32_t tab, saves;
} controls_t;

static void paint(gpui_window_t *win, void *data) {
    controls_t *c = data;
    ++c->paints;
    gpui_theme_t theme = gpui_kit_theme_light();
    gpui_a11y_begin_frame(c->mirror);
    gpui_widget_ctx_t ctx = {.win=win, .theme=&theme, .a11y=c->mirror};
    if (c->press) {
        ctx.pointer_x = 22;
        ctx.pointer_y = c->press_y;
        ctx.pointer_down = ctx.pointer_just_clicked = true;
    }
    if (c->declare) gpui_window_agent_set_modal(win, c->modal);
    gpui_rect_f_t r = {6, 6, 160, 26};
    if (!c->hide && gpui_kit_button(&ctx, SAVE_ID, r, "Save", GPUI_BTN_PRIMARY, c->disabled)) {
        ++c->saves;
        if (c->opener) {
            c->modal = 72;
            gpui_window_agent_set_modal(win, c->modal);
        }
    }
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
    c->tab_changed = gpui_kit_tabs(&ctx, c->wrap_tabs ? UINT64_MAX : 5, r, labels, 2, &c->tab);
    r.y += 32;
    gpui_kit_progress(&ctx, 7, r, 0.4f);
    gpui_a11y_node_t custom = {.id=8, .role=GPUI_A11Y_BUTTON, .bounds=r};
    (void)gpui_window_agent_emit(win, &custom);
    if ((c->modal || c->legacy_zero) && !c->skip_overlay) {
        if (c->nested) {
            gpui_kit_dialog_overlay(&ctx, 72, (gpui_rect_f_t){0, 0, 180, 240},
                                    (gpui_rect_f_t){5, 8, 170, 160}, "Outer", "Review");
            if (gpui_kit_button(&ctx, SAVE_ID, r, "Outer", GPUI_BTN_PRIMARY, false)) ++c->saves;
        }
        gpui_kit_dialog_overlay(&ctx, c->modal, (gpui_rect_f_t){0, 0, 180, 240},
                                (gpui_rect_f_t){5, 8, 170, 160}, "Confirm", "Review changes");
        /* A local ID can shadow a background control once its bank is hidden. */
        if (gpui_kit_button(&ctx, SAVE_ID, (gpui_rect_f_t){20, 110, 130, 30},
                            "Confirm", GPUI_BTN_PRIMARY, false)) ++c->confirmations;
    }
}

static bool frame(gpui_window_t *win) {
    bool painted = false;
    return gpui_window_step_frame(win, CLEAR, &painted) == GPUI_OK && painted;
}

#ifdef GPUI_TEST_X11
#include "agent_x11.h"
#endif

static void control_contract(void) {
    controls_t c = {0};
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="controls", .width=180, .height=240, .scale_factor=1,
                               .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
#ifdef GPUI_TEST_X11
    desc.platform = GPUI_PLATFORM_LINUX_X11;
#endif
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    gpui_window_set_render_cb(win, paint, &c);
    uint32_t pixel;
    TEST_ASSERT(gpui_window_agent_pixel(win, 0, 0, &pixel) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(frame(win));
#ifdef GPUI_TEST_X11
    TEST_ASSERT(gpui_window_platform_kind(win) == GPUI_PLATFORM_LINUX_X11);
    Display *d = XOpenDisplay(nullptr);
    TEST_ASSERT(d);
    const Window mapped = mapped_window(d, desc.title);
    TEST_ASSERT(mapped != None);
    check_display(win, d, mapped);
    XCloseDisplay(d);
#endif
    TEST_ASSERT(gpui_window_agent_pixel(win, 179, 239, &pixel) == GPUI_OK && pixel == CLEAR);
    TEST_ASSERT(gpui_window_agent_pixel(win, 180, 239, &pixel) == GPUI_ERR_INVALID_ARG);
    TEST_ASSERT(gpui_window_agent_pixel(win, 16, 16, &pixel) == GPUI_OK &&
                pixel == gpui_kit_theme_light().accent_primary);
    gpui_a11y_node_t copy;
    TEST_ASSERT(gpui_window_agent_properties(win, SAVE_ID, &copy) == GPUI_OK);
    TEST_ASSERT(copy.id == SAVE_ID && copy.bounds.w == 160 && !strcmp(copy.label, "Save"));
    TEST_ASSERT(gpui_window_agent_actions(win, SAVE_ID) == (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS));
    TEST_ASSERT(gpui_window_agent_actions(win, 3) == (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS | GPUI_AGENT_SET_EXPANDED));
    TEST_ASSERT(gpui_window_agent_actions(win, 6) == (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS | GPUI_AGENT_SELECT_TAB));
    TEST_ASSERT(gpui_window_agent_find(win, SAVE_ID - 1) == nullptr);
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
    TEST_ASSERT(!gpui_window_agent_find(win, SAVE_ID)->focused);
    TEST_ASSERT(gpui_window_agent_find(win, 1)->focused);
    TEST_ASSERT(gpui_window_agent_pixel(win, 4, 16, &pixel) == GPUI_OK && pixel == CLEAR);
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
    gpui_a11y_node_t storage[8];
    gpui_a11y_tree_t mirror = {.nodes=storage, .capacity=8};
    c.mirror = &mirror;
    const uint64_t ids[] = {SAVE_ID, 1, 2, 3, 4, 5, 6};
    static uint32_t pixels[180 * 240];
    for (unsigned i = 0; i < 7; ++i) {
        for (unsigned j = 0; j < 7; ++j) {
            TEST_ASSERT(gpui_window_agent_focus(win, ids[i]) == GPUI_OK && frame(win));
            TEST_ASSERT(gpui_window_agent_focus(win, ids[j]) == GPUI_OK && frame(win));
            for (unsigned k = 0; k < 7; ++k) {
                const gpui_a11y_node_t *node = gpui_window_agent_find(win, ids[k]);
                const gpui_a11y_node_t *copy_node = gpui_a11y_find(&mirror, ids[k]);
                TEST_ASSERT(node && copy_node && node->focused == (k == j) && node->focused == copy_node->focused);
            }
            uint32_t w, h;
            const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(win), &w, &h);
            TEST_ASSERT(fb && w == 180 && h == 240);
            memcpy(pixels, fb, sizeof(pixels));
            gpui_window_invalidate(win);
            TEST_ASSERT(frame(win));
            fb = gpui_renderer_framebuffer(gpui_window_renderer(win), &w, &h);
            TEST_ASSERT(fb && w == 180 && h == 240 && !memcmp(pixels, fb, sizeof(pixels)));
        }
    }
    TEST_ASSERT(gpui_window_agent_focus(win, SAVE_ID) == GPUI_OK && frame(win));
    c.disabled = true;
    TEST_ASSERT(gpui_window_agent_focus(win, 1) == GPUI_OK && frame(win));
    TEST_ASSERT(!gpui_window_agent_find(win, SAVE_ID)->focused && gpui_window_agent_find(win, 1)->focused);
    TEST_ASSERT(!gpui_a11y_find(&mirror, SAVE_ID)->focused && gpui_a11y_find(&mirror, 1)->focused);
    c.disabled = false;
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win));
    /* The last presented overlay protects legacy modal clicks even when
     * the host has not yet opted into pre-paint declarations. */
    for (unsigned i = 0; i < 2; ++i) {
        c.legacy_zero = i == 0;
        c.modal = i == 0 ? 0 : 69;
        gpui_window_invalidate(win);
        TEST_ASSERT(frame(win));
        TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
        TEST_ASSERT(frame(win) && c.confirmations == i + 1 && c.saves == 1);
    }
    c.declare = true;
    c.confirmations = 0;
    c.modal = 0;
    gpui_window_set_focus(win, 1);
    TEST_ASSERT(frame(win));
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.modal = 70;
    TEST_ASSERT(frame(win));
    TEST_ASSERT(c.saves == 1 && !c.confirmations);
    TEST_ASSERT(gpui_window_focused_id(win) == 1);
    TEST_ASSERT(!gpui_window_agent_find(win, 1) && mirror.count == 2);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    TEST_ASSERT(frame(win) && c.saves == 1 && c.confirmations == 1);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.modal = 71;
    TEST_ASSERT(frame(win) && c.saves == 1 && c.confirmations == 1);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.modal = 0;
    TEST_ASSERT(frame(win) && c.saves == 1 && c.confirmations == 1);
    TEST_ASSERT(gpui_window_agent_focus(win, 4) == GPUI_OK);
    gpui_window_agent_set_modal(win, 70);
    gpui_window_agent_set_modal(win, 0);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_ERR_INVALID_STATE);
    TEST_ASSERT(frame(win) && gpui_window_focused_id(win) != 4);
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.opener = true;
    TEST_ASSERT(frame(win) && c.modal == 72 && c.saves == 2 && c.confirmations == 1);
    uint32_t ow, oh;
    const uint32_t *opening = gpui_renderer_framebuffer(gpui_window_renderer(win), &ow, &oh);
    TEST_ASSERT(opening && ow == 180 && oh == 240);
    memcpy(pixels, opening, sizeof(pixels));
    TEST_ASSERT(!gpui_window_agent_find(win, SAVE_ID)->focused && !mirror.nodes[1].focused);
    gpui_window_set_focus(win, GPUI_FOCUS_NONE);
    TEST_ASSERT(frame(win));
    opening = gpui_renderer_framebuffer(gpui_window_renderer(win), &ow, &oh);
    TEST_ASSERT(opening && !memcmp(pixels, opening, sizeof(pixels)));
    TEST_ASSERT(gpui_window_agent_click(win, SAVE_ID) == GPUI_OK);
    c.skip_overlay = true;
    TEST_ASSERT(frame(win) && c.saves == 2 && c.confirmations == 1);
    gpui_agent_snapshot_t hidden;
    TEST_ASSERT(gpui_window_agent_snapshot(win, &hidden) == GPUI_OK && hidden.count == 0);
    TEST_ASSERT(!mirror.count && !gpui_window_agent_actions(win, SAVE_ID));
    c.skip_overlay = false;
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win) && c.saves == 2 && c.confirmations == 1);

    TEST_ASSERT(!gpui_window_agent_find(win, SAVE_ID)->focused && !mirror.nodes[1].focused);
    gpui_window_set_focus(win, 72);
    TEST_ASSERT(frame(win) && gpui_window_agent_find(win, 72)->focused);
    TEST_ASSERT(gpui_window_agent_focus(win, SAVE_ID) == GPUI_OK && frame(win));
    TEST_ASSERT(!gpui_window_agent_find(win, 72)->focused && !mirror.nodes[0].focused);
    TEST_ASSERT(gpui_window_agent_find(win, SAVE_ID)->focused && mirror.nodes[1].focused);
    c.nested = true;
    for (c.modal = 73; c.modal <= 74; ++c.modal) {
        gpui_window_agent_set_modal(win, c.modal);
        uint32_t before = c.paints;
        TEST_ASSERT(frame(win) && c.paints == before + 1);
        TEST_ASSERT(gpui_window_focused_id(win) == SAVE_ID && mirror.count == 2);
        TEST_ASSERT(!gpui_window_agent_find(win, SAVE_ID)->focused && !mirror.nodes[1].focused);
        uint32_t w, h;
        const uint32_t *fb = gpui_renderer_framebuffer(gpui_window_renderer(win), &w, &h);
        TEST_ASSERT(fb && w == 180 && h == 240);
        memcpy(pixels, fb, sizeof(pixels));
        gpui_window_set_focus(win, GPUI_FOCUS_NONE);
        TEST_ASSERT(frame(win));
        fb = gpui_renderer_framebuffer(gpui_window_renderer(win), &w, &h);
        TEST_ASSERT(fb && !memcmp(pixels, fb, sizeof(pixels)));
        gpui_window_set_focus(win, SAVE_ID);
        TEST_ASSERT(frame(win) && gpui_window_agent_find(win, SAVE_ID)->focused && mirror.nodes[1].focused);
    }
    c.modal = 72;
    c.nested = false;
    gpui_window_agent_set_modal(win, 72);
    gpui_window_set_focus(win, SAVE_ID); /* identical raw ID, different owner */
    TEST_ASSERT(frame(win) && gpui_window_agent_find(win, SAVE_ID)->focused);
    c.press = true;
    c.opener = false;
    c.checked = c.enabled = c.expanded = false;
    c.slider = 0;
    c.tab = 1;
    for (unsigned i = 0; i < 6; ++i) {
        c.press_y = (float)(16 + 32 * i);
        gpui_window_invalidate(win);
        TEST_ASSERT(frame(win));
        TEST_ASSERT(c.saves == 2 && !c.checked && !c.enabled && !c.expanded && c.slider == 0 && c.tab == 1);
    }
    TEST_ASSERT(c.confirmations == 2); /* y=112 reaches the top button only */
    c.press = false;
    c.modal = 0;
    gpui_window_agent_set_modal(win, 0);
    TEST_ASSERT(frame(win) && !gpui_window_agent_find(win, SAVE_ID)->focused);
    c.press = true;
    c.press_y = 176;
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(win) && c.tab == 0 && c.tab_changed);
    gpui_window_set_focus(win, 1);
    TEST_ASSERT(frame(win) && c.tab == 0 && !c.tab_changed);
    TEST_ASSERT(gpui_window_agent_find(win, 5)->focused && gpui_a11y_find(&mirror, 5)->focused);
    TEST_ASSERT(!gpui_window_agent_find(win, 1)->focused && !gpui_a11y_find(&mirror, 1)->focused);
    c.wrap_tabs = true;
    gpui_window_set_focus(win, 1);
    TEST_ASSERT(frame(win) && !c.tab_changed && gpui_window_focused_id(win) == 1);
    TEST_ASSERT(!gpui_window_agent_find(win, UINT64_MAX) && !gpui_a11y_find(&mirror, UINT64_MAX));
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(control_contract);
    TEST_SUMMARY();
}
