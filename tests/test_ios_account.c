#include "../ports/ios/ios_account.h"
#include "test_framework.h"

static bool frame(ios_account_t *host, gpui_window_t *win) {
    bool rendered = false;
    gpui_agent_snapshot_t view;
    if (gpui_window_step_frame(win, 0, &rendered) != GPUI_OK || !rendered ||
        !ios_account_publish(host, win) || !host->ready ||
        gpui_window_agent_snapshot(win, &view) != GPUI_OK) return false;
    for (uint32_t i = 0; i < view.count; ++i) {
        const gpui_a11y_node_t *node = &view.nodes[i];
        if (strstr(node->label, "probe") || strstr(node->label, "xyzzy")) return false;
        if (node->role == GPUI_A11Y_TEXT_INPUT && node->value_num != 0) return false;
        if (node->role == GPUI_A11Y_LABEL && gpui_window_agent_actions(win, node->id)) return false;
    }
    for (uint64_t id = ACCOUNT_EMAIL; id <= ACCOUNT_SUBMIT; ++id) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
        if (!node || node->disabled || node->focused != (gpui_window_focused_id(win) == id) ||
            node->role != (id == ACCOUNT_SUBMIT ? GPUI_A11Y_BUTTON : GPUI_A11Y_TEXT_INPUT) ||
            gpui_window_agent_actions(win, id) != (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS)) return false;
    }
    return true;
}

static bool touch(ios_account_t *host, gpui_window_t *win, gpui_event_kind_t kind) {
    const gpui_a11y_node_t *button = gpui_window_agent_find(win, ACCOUNT_SUBMIT);
    if (!button) return false;
    gpui_rect_f_t r = button->bounds;
    gpui_event_t ev = {.kind=kind, .button=1, .x=r.x + r.w/2, .y=r.y + r.h/2};
    return ios_account_send(host, win, &ev);
}

static void exercise_surface(ios_account_t *host, gpui_window_t *win) {
    account_t *form = &host->form;
    const uint16_t unit = 'a';
    TEST_ASSERT(!ios_account_publish(host, win));
    TEST_ASSERT(!ios_account_click(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(touch(host, win, GPUI_EVENT_POINTER_DOWN));
    TEST_ASSERT(form->pressed == ACCOUNT_SUBMIT);
    TEST_ASSERT(!ios_account_click(host, win, ACCOUNT_EMAIL));
    touch(host, win, GPUI_EVENT_POINTER_CANCEL);
    TEST_ASSERT(!form->pressed);
    TEST_ASSERT(touch(host, win, GPUI_EVENT_POINTER_UP));
    TEST_ASSERT(!form->email_error && !form->password_error);

    TEST_ASSERT(touch(host, win, GPUI_EVENT_POINTER_DOWN));
    gpui_event_t bad = {.kind=GPUI_EVENT_POINTER_UP, .button=1, .x=NAN};
    TEST_ASSERT(!ios_account_send(host, win, &bad));
    TEST_ASSERT(!form->pressed);
    TEST_ASSERT(touch(host, win, GPUI_EVENT_POINTER_DOWN));
    gpui_event_t suspend = {.kind=GPUI_EVENT_APP_SUSPEND};
    ios_account_send(host, win, &suspend);
    TEST_ASSERT(!host->ready && !form->pressed && !ios_account_publish(host, win));
    TEST_ASSERT(frame(host, win));

    /* Reject a release over the new button after rotating a pressed view. */
    TEST_ASSERT(touch(host, win, GPUI_EVENT_POINTER_DOWN));
    TEST_ASSERT(gpui_window_resize(win, 1120, 640, 2) == GPUI_OK);
    TEST_ASSERT(!ios_account_click(host, win, ACCOUNT_SUBMIT));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(!form->pressed);
    TEST_ASSERT(touch(host, win, GPUI_EVENT_POINTER_UP));
    TEST_ASSERT(!form->email_error && !form->password_error);
    TEST_ASSERT(ios_account_click(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(frame(host, win));

    /* A stale keyboard must fail even if the field is still focused. */
    TEST_ASSERT(gpui_window_resize(win, 1120, 640, 1) == GPUI_OK);
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, &unit, 1));
    TEST_ASSERT(!ios_account_delete(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(!ios_account_return(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_EMAIL && !form->email[0]);
    ios_account_reset(host);
    TEST_ASSERT(!host->ready && !ios_account_publish(host, win));
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, &unit, 1));
    TEST_ASSERT(!touch(host, win, GPUI_EVENT_POINTER_DOWN));
    TEST_ASSERT(!ios_account_click(host, win, ACCOUNT_SUBMIT));
    gpui_window_invalidate(win);
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(ios_account_click(host, win, ACCOUNT_SUBMIT));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(form->email_error && form->password_error);
    const gpui_a11y_node_t *error = gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR);
    TEST_ASSERT(error && error->role == GPUI_A11Y_LABEL && error->parent_id == ACCOUNT_EMAIL);
    TEST_ASSERT(!ios_account_click(host, win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!ios_account_click(host, win, (1ULL << 32) + ACCOUNT_PASSWORD));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_EMAIL);
}

static void exercise_keyboard(ios_account_t *host, gpui_window_t *win) {
    account_t *form = &host->form;
    const uint16_t draft[] = {0x130, 0x20ba};
    const uint16_t address[] = {'p','r','o','b','e','@','a','.','t','e','s','t'};
    const uint16_t sample[] = {'x','y','z','z','y','1','2',0x20ba};
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(ios_account_click(host, win, ACCOUNT_SUBMIT));
    TEST_ASSERT(frame(host, win));

    /* Generic events cannot bypass field-bound keyboard delivery. */
    gpui_event_t input = {.kind=GPUI_EVENT_TEXT_INPUT, .text={'a'}, .text_len=1};
    TEST_ASSERT(!ios_account_send(host, win, &input));
    input.kind = GPUI_EVENT_KEY_DOWN;
    input.text[0] = '\t';
    TEST_ASSERT(!ios_account_send(host, win, &input));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_EMAIL);

    /* Reject an entire paste including any otherwise valid prefix. */
    const uint16_t invalid[] = {0, '\n', 0xd800, 0xdc00, 0x4e00};
    for (size_t i = 0; i < sizeof(invalid)/sizeof(*invalid); ++i) {
        const uint16_t units[] = {'a', invalid[i]};
        TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, units, 2));
    }
    const uint16_t emoji[] = {0xd83d, 0xde00};
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, emoji, 2));
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, nullptr, 1));
    TEST_ASSERT(!form->email[0] && form->email_error);
    TEST_ASSERT(ios_account_insert(host, win, ACCOUNT_EMAIL, draft, 2));
    TEST_ASSERT(!strcmp(form->email, "İ₺") && !form->email_error);
    TEST_ASSERT(ios_account_delete(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(!strcmp(form->email, "İ"));
    uint16_t full[126];
    for (size_t i = 0; i < 126; ++i) full[i] = 'a';
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, full, 126));
    TEST_ASSERT(!strcmp(form->email, "İ"));
    TEST_ASSERT(ios_account_delete(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(ios_account_insert(host, win, ACCOUNT_EMAIL, address, sizeof(address)/sizeof(*address)));
    TEST_ASSERT(frame(host, win));

    /* Return changes the target immediately, before the next publication. */
    TEST_ASSERT(ios_account_return(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(gpui_window_focused_id(win) == ACCOUNT_PASSWORD);
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_EMAIL, draft, 2));
    TEST_ASSERT(!ios_account_delete(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(!ios_account_return(host, win, ACCOUNT_EMAIL));
    TEST_ASSERT(!form->password_length && form->password_error);
    TEST_ASSERT(ios_account_insert(host, win, ACCOUNT_PASSWORD, sample, 8));
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_PASSWORD, emoji, 2));
    TEST_ASSERT(form->password_length == 8 && !form->password_error);
    TEST_ASSERT(ios_account_delete(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(ios_account_return(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(!form->email_error && form->password_error && form->password_length == 7);
    TEST_ASSERT(ios_account_insert(host, win, ACCOUNT_PASSWORD, draft, 1));
    TEST_ASSERT(ios_account_return(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(frame(host, win));
    TEST_ASSERT(form->success && !form->password_length);
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(gpui_window_agent_find(win, ACCOUNT_SUCCESS));
    TEST_ASSERT(!ios_account_click(host, win, ACCOUNT_SUCCESS));
    TEST_ASSERT(!ios_account_insert(host, win, ACCOUNT_SUBMIT, draft, 2));
    TEST_ASSERT(!ios_account_return(host, win, ACCOUNT_PASSWORD));
    TEST_ASSERT(form->success);
}

static void with_window(void (*test)(ios_account_t *, gpui_window_t *)) {
    ios_account_t host = {0};
    account_init(&host.form);
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="Account", .width=640, .height=960,
                               .scale_factor=2, .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    gpui_window_set_render_cb(win, ios_account_paint, &host);
    test(&host, win);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

static void ios_surface(void) { with_window(exercise_surface); }
static void ios_keyboard(void) { with_window(exercise_keyboard); }

int main(void) {
    RUN_TEST(ios_surface);
    RUN_TEST(ios_keyboard);
    TEST_SUMMARY();
}
