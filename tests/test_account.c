#include "gpui/gpui.h"
#include "../examples/account.h"
#include "test_framework.h"

/* Keep test input out of assertion diagnostics. */
static const char local_part[] = "probe";
static const char domain[] = "@example.test";
static const char sample[] = "xyzzy123";
static const char extra[] = "4";

static void paint(gpui_window_t *win, void *ctx) {
    account_paint(ctx, win);
}

static bool handle(gpui_window_t *win, const gpui_event_t *event, void *ctx) {
    return account_event(ctx, win, event);
}

static bool frame(gpui_window_t *win) {
    bool rendered = false;
    gpui_agent_snapshot_t view;
    if (gpui_window_step_frame(win, 0, &rendered) != GPUI_OK || !rendered ||
        gpui_window_agent_snapshot(win, &view) != GPUI_OK) return false;
    for (uint32_t i = 0; i < view.count; ++i) {
        const gpui_a11y_node_t *node = &view.nodes[i];
        if (strstr(node->label, local_part) || strstr(node->label, "xyzzy")) return false;
        if (node->role == GPUI_A11Y_TEXT_INPUT && node->value_num != 0) return false;
    }
    return true;
}

static bool key(gpui_window_t *win, char control, uint8_t modifiers) {
    gpui_event_t ev = {.kind=GPUI_EVENT_KEY_DOWN, .text={control}, .text_len=1,
                       .modifiers=modifiers};
    return gpui_window_inject_event(win, &ev) == GPUI_OK && frame(win);
}

static bool type_text(gpui_window_t *win, const char *text) {
    gpui_event_t ev = {.kind=GPUI_EVENT_TEXT_INPUT, .text_len=1};
    while (*text) {
        ev.text[0] = *text++;
        if (gpui_window_inject_event(win, &ev) != GPUI_OK) return false;
    }
    return frame(win);
}

static bool pointer(gpui_window_t *win, gpui_event_kind_t kind, gpui_rect_f_t box) {
    gpui_event_t ev = {.kind=kind, .button=1, .x=box.x + box.w / 2, .y=box.y + box.h / 2};
    return gpui_window_inject_event(win, &ev) == GPUI_OK;
}

static const uint64_t controls[] = {ACCOUNT_EMAIL, ACCOUNT_PASSWORD, ACCOUNT_SUBMIT};

static bool focused(gpui_window_t *win, uint64_t id) {
    for (size_t i = 0; i < 3; ++i) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, controls[i]);
        if (!node || node->focused != (controls[i] == id)) return false;
    }
    return true;
}

static bool message(gpui_window_t *win, uint64_t id) {
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    return node && node->role == GPUI_A11Y_LABEL && node->label[0] &&
           !gpui_window_agent_actions(win, id);
}

static void exercise(gpui_window_t *win, uint32_t width, uint32_t height) {
    TEST_ASSERT(frame(win));
    gpui_rect_f_t bounds[3];
    for (size_t i = 0; i < 3; ++i) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, controls[i]);
        TEST_ASSERT(node && node->label[0] && !node->disabled);
        TEST_ASSERT(node->role == (i == 2 ? GPUI_A11Y_BUTTON : GPUI_A11Y_TEXT_INPUT));
        TEST_ASSERT(gpui_window_agent_actions(win, controls[i]) == (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS));
        bounds[i] = node->bounds;
        gpui_rect_f_t r = bounds[i];
        TEST_ASSERT(r.w > 0 && r.h > 0 && r.x >= 0 && r.y >= 0);
        TEST_ASSERT(r.x + r.w <= (float)width && r.y + r.h <= (float)height);
        TEST_ASSERT(!i || r.y >= bounds[i-1].y + bounds[i-1].h);
    }

    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_DOWN, bounds[1]));
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_UP, bounds[1]) && frame(win));
    TEST_ASSERT(focused(win, ACCOUNT_PASSWORD));

    /* A release after capture cancellation must not submit the form. */
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_DOWN, bounds[2]) && frame(win));
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_CANCEL, bounds[2]));
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_UP, bounds[2]) && frame(win));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_SUCCESS));

    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_DOWN, bounds[2]));
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_UP, bounds[2]) && frame(win));
    TEST_ASSERT(message(win, ACCOUNT_EMAIL_ERROR) && message(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(focused(win, ACCOUNT_EMAIL));
    TEST_ASSERT(type_text(win, local_part));
    TEST_ASSERT(key(win, '\t', 0) && focused(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(key(win, '\t', 0) && focused(win, ACCOUNT_SUBMIT));
    TEST_ASSERT(key(win, '\t', GPUI_MOD_SHIFT) && focused(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(type_text(win, sample));
    TEST_ASSERT(key(win, '\b', 0));
    TEST_ASSERT(key(win, '\r', 0));
    TEST_ASSERT(message(win, ACCOUNT_EMAIL_ERROR) && message(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(focused(win, ACCOUNT_EMAIL));

    TEST_ASSERT(type_text(win, domain));
    TEST_ASSERT(key(win, '\r', 0));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(message(win, ACCOUNT_PASSWORD_ERROR) && focused(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_SUCCESS));

    TEST_ASSERT(gpui_window_agent_focus(win, ACCOUNT_EMAIL) == GPUI_OK && frame(win));
    TEST_ASSERT(focused(win, ACCOUNT_EMAIL));
    TEST_ASSERT(gpui_window_agent_click(win, ACCOUNT_PASSWORD) == GPUI_OK && frame(win));
    TEST_ASSERT(focused(win, ACCOUNT_PASSWORD));
    /* Focus changed after email painted. Only one visible caret may survive. */
    gpui_scene_t *scene = gpui_window_scene(win);
    unsigned carets = 0;
    for (uint32_t i = 0; i < scene->quad_count; ++i) {
        gpui_quad_t q = scene->quads[i];
        if (q.bounds.w == 1 && q.bg_rgba) ++carets;
    }
    TEST_ASSERT(carets == 1);
    TEST_ASSERT(type_text(win, extra));
    TEST_ASSERT(gpui_window_agent_click(win, ACCOUNT_SUBMIT) == GPUI_OK && frame(win));
    TEST_ASSERT(message(win, ACCOUNT_SUCCESS));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(gpui_window_agent_click(win, ACCOUNT_PASSWORD_ERROR) == GPUI_ERR_NOT_FOUND);
}

static void run_form(uint32_t width, uint32_t height, bool dark, float scale) {
    account_t form;
    account_init(&form);
    form.dark = dark;
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="Account", .width=width, .height=height,
                               .scale_factor=scale, .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    gpui_window_set_render_cb(win, paint, &form);
    gpui_window_set_event_handler(win, handle, &form);
    exercise(win, width, height);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

static void compact(void) {
    run_form(320, 640, false, 1);
    run_form(320, 640, true, 1);
}

static void desktop(void) {
    run_form(1024, 768, false, 1);
    run_form(1024, 768, true, 1);
    run_form(780, 1280, true, 2);
}

int main(void) {
    RUN_TEST(compact);
    RUN_TEST(desktop);
    TEST_SUMMARY();
}
