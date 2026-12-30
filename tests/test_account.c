#include "gpui/gpui.h"
#include "../examples/account.h"
#include "test_framework.h"

/* Keep test input out of assertion diagnostics. */
static const char local_part[] = "probe";
static const char domain[] = "@example.test";
static const char sample[] = "xyzzy123";
static const char extra[] = "4";
static const uint64_t controls[] = {ACCOUNT_EMAIL, ACCOUNT_PASSWORD, ACCOUNT_SUBMIT};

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
    uint32_t width, height;
    float scale;
    gpui_window_get_size(win, &width, &height, &scale);
    if (width == 576 && height == 165 && scale == 2) scale = 576.0f/560;
    for (size_t i = 0; i < 3; ++i) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, controls[i]);
        if (!node || !node->label[0] || node->disabled ||
            node->role != (i == 2 ? GPUI_A11Y_BUTTON : GPUI_A11Y_TEXT_INPUT) ||
            gpui_window_agent_actions(win, controls[i]) != (GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS) ||
            node->bounds.w < 44*scale || node->bounds.h < 44*scale) return false;
    }
    for (uint32_t i = 0; i < view.count; ++i) {
        const gpui_a11y_node_t *node = &view.nodes[i];
        gpui_rect_f_t r = node->bounds;
        if (!(r.w > 0 && r.h > 0 && r.x >= 0 && r.y >= 0 &&
              r.x + r.w <= (float)width && r.y + r.h <= (float)height)) return false;
        /* Include transient errors and success in the overlap check. */
        for (uint32_t j = 0; j < i; ++j) {
            gpui_rect_f_t other = view.nodes[j].bounds;
            if (r.x < other.x + other.w && other.x < r.x + r.w &&
                r.y < other.y + other.h && other.y < r.y + r.h) {
                fprintf(stderr, "Overlapping IDs %llu and %llu at %ux%u\n",
                        (unsigned long long)node->id, (unsigned long long)view.nodes[j].id,
                        width, height);
                return false;
            }
        }
        if (strstr(node->label, local_part) || strstr(node->label, "xyzzy")) return false;
        if (node->role == GPUI_A11Y_TEXT_INPUT && node->value_num != 0) return false;
        if (node->id == ACCOUNT_EMAIL && strcmp(node->label, "Email address")) return false;
        if (node->id == ACCOUNT_PASSWORD && strcmp(node->label, "Password")) return false;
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

static bool resize(gpui_window_t *win, uint32_t width, uint32_t height) {
    gpui_event_t ev = {.kind=GPUI_EVENT_WINDOW_RESIZE, .width=width, .height=height};
    if (gpui_window_inject_event(win, &ev) != GPUI_OK || !frame(win)) return false;
    uint32_t w, h;
    gpui_window_get_size(win, &w, &h, nullptr);
    return w == width && h == height;
}

static bool focused(gpui_window_t *win, uint64_t id) {
    for (size_t i = 0; i < 3; ++i) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, controls[i]);
        if (!node || node->focused != (controls[i] == id)) return false;
    }
    return true;
}

static bool message(gpui_window_t *win, uint64_t id) {
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    uint64_t parent = id == ACCOUNT_EMAIL_ERROR ? ACCOUNT_EMAIL :
                      id == ACCOUNT_PASSWORD_ERROR ? ACCOUNT_PASSWORD : 0;
    return node && node->role == GPUI_A11Y_LABEL && node->label[0] &&
           node->parent_id == parent && !gpui_window_agent_actions(win, id);
}

static void exercise_resize(gpui_window_t *win, uint32_t width, uint32_t height, float scale) {
    const uint32_t wide = (uint32_t)(560*scale), short_height = (uint32_t)(160*scale);
    gpui_rect_f_t button = gpui_window_agent_find(win, ACCOUNT_SUBMIT)->bounds;

    /* A queued click must not hit the stale pre-resize snapshot. */
    gpui_event_t ev = {.kind=GPUI_EVENT_WINDOW_RESIZE, .width=wide, .height=short_height};
    TEST_ASSERT(gpui_window_inject_event(win, &ev) == GPUI_OK);
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_DOWN, button));
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_UP, button) && frame(win));
    TEST_ASSERT(focused(win, ACCOUNT_PASSWORD));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));

    /* Release over the new button to distinguish cancellation from a miss.
     * Direct resize has no resize event for the form to handle. */
    button = gpui_window_agent_find(win, ACCOUNT_SUBMIT)->bounds;
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_DOWN, button) && frame(win));
    TEST_ASSERT(focused(win, ACCOUNT_SUBMIT));
    TEST_ASSERT(gpui_window_resize(win, width, height, scale) == GPUI_OK && frame(win));
    button = gpui_window_agent_find(win, ACCOUNT_SUBMIT)->bounds;
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_UP, button) && frame(win));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_EMAIL_ERROR));
    TEST_ASSERT(!gpui_window_agent_find(win, ACCOUNT_PASSWORD_ERROR));
    TEST_ASSERT(focused(win, ACCOUNT_SUBMIT));
}

static void exercise(gpui_window_t *win, uint32_t width, uint32_t height, float scale) {
    TEST_ASSERT(frame(win) && focused(win, ACCOUNT_EMAIL));
    gpui_rect_f_t bounds[3];
    for (size_t i = 0; i < 3; ++i)
        bounds[i] = gpui_window_agent_find(win, controls[i])->bounds;
    if (width == 576 && height == 165 && scale == 2) {
        TEST_ASSERT(bounds[1].y == bounds[0].y);
    } else if ((float)width < 560*scale || (float)height >= 480*scale) {
        TEST_ASSERT(bounds[1].y >= bounds[0].y + bounds[0].h);
        TEST_ASSERT(bounds[2].y >= bounds[1].y + bounds[1].h);
    }

    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_DOWN, bounds[1]));
    TEST_ASSERT(pointer(win, GPUI_EVENT_POINTER_UP, bounds[1]) && frame(win));
    TEST_ASSERT(focused(win, ACCOUNT_PASSWORD));

    bool minimum = (float)width == 320*scale && (float)height == 240*scale;
    if (minimum) exercise_resize(win, width, height, scale);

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
    if (minimum) {
        TEST_ASSERT(resize(win, (uint32_t)(560*scale), (uint32_t)(160*scale)));
        TEST_ASSERT(message(win, ACCOUNT_EMAIL_ERROR) && message(win, ACCOUNT_PASSWORD_ERROR));
        TEST_ASSERT(focused(win, ACCOUNT_EMAIL));
        TEST_ASSERT(resize(win, width, height));
    }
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

static bool enter(account_t *form, gpui_window_t *win, const char *text) {
    gpui_event_t ev = {.kind=GPUI_EVENT_TEXT_INPUT};
    size_t len = strlen(text);
    if (len > sizeof(ev.text)) return false;
    memcpy(ev.text, text, len);
    ev.text_len = (uint8_t)len;
    return account_event(form, win, &ev);
}

static void portable_input(account_t *form, gpui_window_t *win) {
    /* Independent inventory from scripts/generate_ui_font.py. */
    static const char *const extras[] = {
        "Ç","ç","Ğ","ğ","İ","ı","Ö","ö","Ş","ş","Ü","ü",
        "·","–","—","×","µ","°","•","…","‘","’","“","”","€","₺"
    };
    static_assert(95 + sizeof(extras) / sizeof(*extras) == 121);
    const gpui_event_t erase = {.kind=GPUI_EVENT_KEY_DOWN, .text="\b", .text_len=1};
    *form = (account_t){.dark=form->dark};
    for (size_t i = 0; i < 121; ++i) {
        char ascii[] = {(char)(32 + i), 0};
        const char *glyph = i < 95 ? ascii : extras[i - 95];
        gpui_window_set_focus(win, ACCOUNT_EMAIL);
        TEST_ASSERT(enter(form, win, glyph) && !strcmp(form->email, glyph));
        TEST_ASSERT(account_event(form, win, &erase) && !form->email[0]);
        gpui_window_set_focus(win, ACCOUNT_PASSWORD);
        TEST_ASSERT(enter(form, win, glyph) && form->password_length == i + 1);
    }

    static const char mixed[] = "aİ₺";
    static const char pair[] = "İ₺";
    TEST_ASSERT(enter(form, win, mixed) && enter(form, win, pair));
    TEST_ASSERT(form->password_length == 126);
    TEST_ASSERT(!enter(form, win, pair) && form->password_length == 126);
    static const char currency[] = "₺";
    TEST_ASSERT(enter(form, win, currency) && form->password_length == 127);
    TEST_ASSERT(!enter(form, win, extra) && form->password_length == 127);
    TEST_ASSERT(key(win, '\b', 0) && form->password_length == 126);

    gpui_window_set_focus(win, ACCOUNT_EMAIL);
    for (size_t i = 0; i < 21; ++i) TEST_ASSERT(enter(form, win, mixed));
    TEST_ASSERT(strlen(form->email) == 126);
    TEST_ASSERT(!enter(form, win, mixed) && strlen(form->email) == 126);
    TEST_ASSERT(enter(form, win, extra) && strlen(form->email) == 127);
    TEST_ASSERT(!enter(form, win, extra) && strlen(form->email) == 127);
    TEST_ASSERT(key(win, '\b', 0) && !strcmp(form->email + 120, mixed));
    TEST_ASSERT(key(win, '\b', 0) && strlen(form->email) == 123);
    TEST_ASSERT(key(win, '\b', 0) && strlen(form->email) == 121);
    TEST_ASSERT(enter(form, win, pair));
    TEST_ASSERT(strlen(form->email) == 126 && !strcmp(form->email + 121, pair));

    /* Eight scalars in a full event, then seven after one deletion. */
    static const gpui_event_t full = {.kind=GPUI_EVENT_TEXT_INPUT, .text_len=16,
                                      .text="aİ₺aİ₺İİ"};
    *form = (account_t){.dark=form->dark};
    TEST_ASSERT(enter(form, win, mixed) && enter(form, win, domain));
    TEST_ASSERT(key(win, '\t', 0));
    TEST_ASSERT(gpui_window_inject_event(win, &full) == GPUI_OK && frame(win));
    TEST_ASSERT(form->password_length == 8);
    TEST_ASSERT(key(win, '\b', 0) && key(win, '\r', 0));
    TEST_ASSERT(form->password_length == 7 && form->password_error && !form->email_error);
    TEST_ASSERT(enter(form, win, currency) && key(win, '\r', 0));
    TEST_ASSERT(form->success && form->password_length == 0);
}

static void rejected_input(account_t *form, gpui_window_t *win) {
    static const gpui_event_t invalid[] = {
        {.text_len=0}, {.text_len=17}, {.text_len=3, .text="a\0b"},
        {.text_len=2, .text="a\n"}, {.text_len=2, .text="a\x7f"},
        {.text_len=2, .text="a\x80"}, {.text_len=2, .text="a\xc4"},
        {.text_len=3, .text="a\xc4x"}, {.text_len=3, .text="a\xc0\xaf"},
        {.text_len=4, .text="a\xe0\x84\xb0"}, {.text_len=4, .text="a\xed\xa0\x80"},
        {.text_len=5, .text="a\xf4\x90\x80\x80"},
        {.text_len=3, .text="aé"}, {.text_len=5, .text="a\xf0\x9f\x98\x80"}
    };
    *form = (account_t){.dark=form->dark};
    gpui_window_set_focus(win, ACCOUNT_EMAIL);
    TEST_ASSERT(enter(form, win, local_part));
    gpui_window_set_focus(win, ACCOUNT_PASSWORD);
    TEST_ASSERT(enter(form, win, extra));
    TEST_ASSERT(key(win, '\r', 0));
    for (size_t field = 0; field < 2; ++field) {
        gpui_window_set_focus(win, controls[field]);
        for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
            gpui_event_t ev = invalid[i];
            ev.kind = GPUI_EVENT_TEXT_INPUT;
            TEST_ASSERT(!account_event(form, win, &ev));
            TEST_ASSERT(!strcmp(form->email, local_part) && form->password_length == 1);
            TEST_ASSERT(form->email_error && form->password_error);
        }
    }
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
    int before = g_test_failed;
    exercise(win, width, height, scale);
    if (before == g_test_failed) portable_input(&form, win);
    if (before == g_test_failed) rejected_input(&form, win);
    if (before != g_test_failed)
        fprintf(stderr, "Account viewport %ux%u at %.2fx, dark=%d\n", width, height, (double)scale, dark);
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

static void short_viewports(void) {
    for (uint32_t scale = 1; scale <= 2; ++scale) {
        for (int dark = 0; dark <= 1; ++dark) {
            run_form(320*scale, 240*scale, dark != 0, (float)scale);
            run_form(560*scale, 160*scale, dark != 0, (float)scale);
        }
    }
    /* Clamped scale rounds up when multiplied back by 560. */
    run_form(576, 165, true, 2);
    run_form(559, 240, false, 1);
    run_form(320, 320, true, 1);
    run_form(560, 216, false, 1);
    run_form(560, 479, true, 1);
    run_form(560, 480, false, 1);
    run_form(480, 360, false, 1.5f);
    run_form(840, 240, true, 1.5f);
}

int main(void) {
    RUN_TEST(compact);
    RUN_TEST(desktop);
    RUN_TEST(short_viewports);
    TEST_SUMMARY();
}
