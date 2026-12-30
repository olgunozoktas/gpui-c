#include "../ports/android/account_host.h"
#include "test_framework.h"

enum { DOWN = 0, UP, MOVE, CANCEL };
enum { TAB = 61, ENTER = 66, DEL = 67, NUMPAD_ENTER = 160 };

static bool frame(android_account_t *host, gpui_window_t *win) {
    bool rendered = false;
    if (gpui_window_step_frame(win, 0, &rendered) != GPUI_OK || !rendered) return false;
    if (!android_account_publish(host, win)) return false;
    gpui_agent_snapshot_t view;
    if (gpui_window_agent_snapshot(win, &view) != GPUI_OK) return false;
    for (uint32_t i = 0; i < view.count; ++i) {
        const gpui_a11y_node_t *node = &view.nodes[i];
        if (strstr(node->label, "probe") || strstr(node->label, "xyzzy")) return false;
        if (node->role == GPUI_A11Y_TEXT_INPUT && node->value_num != 0) return false;
        if (node->role == GPUI_A11Y_LABEL && gpui_window_agent_actions(win, node->id)) return false;
    }
    return true;
}

static bool type_ascii(android_account_t *host, gpui_window_t *win, const char *text) {
    while (*text) {
        if (!android_account_key(host, win, 0, *text++, false)) return false;
    }
    return true;
}

static void exercise(android_account_t *host, gpui_window_t *win) {
    account_t *form = &host->form;
    TEST_ASSERT(!android_account_click(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(!android_account_key(host, win, 0, 'a', false));
    TEST_ASSERT(frame(host, win));
    const gpui_a11y_node_t *button = gpui_window_agent_find(win, ACCOUNT_SUBMIT);
    TEST_ASSERT(button && button->role == GPUI_A11Y_BUTTON);
    float x = button->bounds.x + button->bounds.w / 2;
    float y = button->bounds.y + button->bounds.h / 2;

    /* A replaced surface may reuse identical bounds and IDs. */
    TEST_ASSERT(android_account_touch(host, win, DOWN, x, y));
    TEST_ASSERT(form->pressed == ACCOUNT_SUBMIT);
    android_account_reset(host);
    gpui_window_invalidate(win);
    TEST_ASSERT(!android_account_publish(host, win));
    TEST_ASSERT(!form->pressed);
    TEST_ASSERT(!android_account_touch(host, win, DOWN, x, y));
    TEST_ASSERT(!android_account_click(host, win, ACCOUNT_SUBMIT));
    TEST_ASSERT(!android_account_key(host, win, ENTER, 0, false));
    TEST_ASSERT(frame(host, win));
    android_account_touch(host, win, UP, x, y);
    TEST_ASSERT(!form->email_error && !form->password_error);

    TEST_ASSERT(android_account_touch(host, win, DOWN, x, y));
    android_account_touch(host, win, CANCEL, x, y);
    TEST_ASSERT(!form->pressed);
    android_account_touch(host, win, UP, x, y);
    TEST_ASSERT(android_account_touch(host, win, DOWN, x, y));
    android_account_touch(host, win, MOVE, 0, 0);
    android_account_touch(host, win, UP, 0, 0);
    TEST_ASSERT(!form->pressed && !form->email_error && !form->password_error);

    TEST_ASSERT(android_account_touch(host, win, DOWN, x, y));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(android_account_touch(host, win, UP, x, y));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(form->email_error && form->password_error);
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_EMAIL);
    const gpui_a11y_node_t *error = gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR);
    TEST_ASSERT(error && error->parent_id == ACCOUNT_EMAIL && error->role == GPUI_A11Y_LABEL);
    TEST_ASSERT(!android_account_click(host, win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!android_account_click(host, win, (1ULL << 32) + ACCOUNT_PASSWORD));
    TEST_ASSERT(!android_account_key(host, win, 0, 0xd800, false));
    TEST_ASSERT(!android_account_key(host, win, 0, 0x1f600, false));
    TEST_ASSERT(!form->email[0] && form->email_error);

    TEST_ASSERT(android_account_key(host, win, 0, 0x130, false));
    TEST_ASSERT(android_account_key(host, win, 0, 0x20ba, false));
    TEST_ASSERT(android_account_key(host, win, DEL, 0, false));
    TEST_ASSERT(!strcmp(form->email, "İ"));
    TEST_ASSERT(type_ascii(host, win, "probe@example.test"));
    TEST_ASSERT(android_account_key(host, win, TAB, 0, false));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_PASSWORD);
    TEST_ASSERT(android_account_key(host, win, TAB, 0, true));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_EMAIL);
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(android_account_click(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_PASSWORD);
    TEST_ASSERT(type_ascii(host, win, "xyzzy12"));
    TEST_ASSERT(android_account_key(host, win, ENTER, 0, false));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(!form->email_error && form->password_error && form->password_length == 7);
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_PASSWORD);
    TEST_ASSERT(android_account_key(host, win, 0, 0x20ba, false));
    TEST_ASSERT(form->password_length == 8);
    TEST_ASSERT(android_account_key(host, win, NUMPAD_ENTER, 0, false));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(form->success && !form->password_length);
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_SUCCESS));
    TEST_ASSERT(!android_account_click(host, win, ACCOUNT_SUCCESS));
    TEST_ASSERT(android_account_click(host, win, ACCOUNT_SUBMIT));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(!form->success && form->password_error);
}

static void android_account(void) {
    android_account_t host = {0};
    account_init(&host.form);
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="Account", .width=640, .height=960,
                               .scale_factor=2, .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    gpui_window_set_render_cb(win, android_account_paint, &host);
    exercise(&host, win);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(android_account);
    TEST_SUMMARY();
}
