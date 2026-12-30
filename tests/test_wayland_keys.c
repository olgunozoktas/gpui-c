/* Exercise compositor keymap and modifier messages without a display server. */
#include "platform/wayland_keys.h"
#include "test_framework.h"

#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

/* Real modifier slots in the evdev pc105 maps below. */
enum {
    SHIFT = 1U << 0,
    LOCK = 1U << 1,
    CONTROL = 1U << 2,
    MOD1 = 1U << 3,
    MOD4 = 1U << 6,
    MOD5 = 1U << 7,
};

static bool load_layout(gpui_wl_keys_t *keys, const char *layout) {
    const struct xkb_rule_names names = {
        .rules = "evdev", .model = "pc105", .layout = layout, .variant = "", .options = strcmp(layout, "us") == 0 ? "compose:ralt" : "",
    };
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES);
    if (!ctx) return false;
    struct xkb_keymap *map = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    xkb_context_unref(ctx);
    if (!map) return false;
    char *data = xkb_keymap_get_as_string(map, XKB_KEYMAP_FORMAT_TEXT_V1);
    xkb_keymap_unref(map);
    if (!data) return false;
    bool loaded = gpui_wl_keys_load(keys, data, strlen(data));
    free(data);
    return loaded;
}

static void check_key(gpui_wl_keys_t *keys, uint32_t code, uint8_t mods,
                      char control, const char *text) {
    gpui_event_t events[2];
    memset(events, 0xff, sizeof(events));
    TEST_ASSERT_EQ_U64(gpui_wl_keys_translate(keys, code, true, events), text ? 2U : 1U);
    TEST_ASSERT(events[0].kind == GPUI_EVENT_KEY_DOWN);
    TEST_ASSERT_EQ_U64(events[0].key_code, code);
    TEST_ASSERT_EQ_U64(events[0].modifiers, mods);
    TEST_ASSERT_EQ_U64(events[0].text_len, control ? 1U : 0U);
    if (control) TEST_ASSERT(events[0].text[0] == control);
    if (text) {
        TEST_ASSERT(events[1].kind == GPUI_EVENT_TEXT_INPUT);
        TEST_ASSERT_EQ_U64(events[1].modifiers, mods);
        TEST_ASSERT_EQ_U64(events[1].text_len, strlen(text));
        TEST_ASSERT(memcmp(events[1].text, text, strlen(text)) == 0);
    }

    TEST_ASSERT_EQ_U64(gpui_wl_keys_translate(keys, code, false, events), 1U);
    TEST_ASSERT(events[0].kind == GPUI_EVENT_KEY_UP);
    TEST_ASSERT_EQ_U64(events[0].key_code, code);
    TEST_ASSERT_EQ_U64(events[0].modifiers, mods);
    TEST_ASSERT_EQ_U64(events[0].text_len, 0U);
}

static void test_controls(void) {
    gpui_wl_keys_t keys = {0};
    TEST_ASSERT(load_layout(&keys, "us"));
    check_key(&keys, KEY_TAB, 0, '\t', nullptr);
    check_key(&keys, KEY_BACKSPACE, 0, '\b', nullptr);
    check_key(&keys, KEY_ENTER, 0, '\r', nullptr);
    check_key(&keys, KEY_KPENTER, 0, '\r', nullptr);
    check_key(&keys, KEY_ESC, 0, '\x1b', nullptr);
    check_key(&keys, KEY_DELETE, 0, 0, nullptr);
    check_key(&keys, KEY_LEFT, 0, 0, nullptr);
    gpui_wl_keys_modifiers(&keys, SHIFT, 0, 0, 0);
    check_key(&keys, KEY_TAB, GPUI_MOD_SHIFT, '\t', nullptr);
    gpui_wl_keys_destroy(&keys);
}

static void test_modifiers(void) {
    gpui_wl_keys_t keys = {0};
    TEST_ASSERT(load_layout(&keys, "us"));
    check_key(&keys, KEY_SPACE, 0, 0, " ");
    gpui_wl_keys_modifiers(&keys, SHIFT, 0, 0, 0);
    check_key(&keys, KEY_2, GPUI_MOD_SHIFT, 0, "@");
    gpui_wl_keys_modifiers(&keys, 0, SHIFT, 0, 0);
    check_key(&keys, KEY_A, GPUI_MOD_SHIFT, 0, "A");
    gpui_wl_keys_modifiers(&keys, 0, 0, LOCK, 0);
    check_key(&keys, KEY_A, 0, 0, "A");
    gpui_wl_keys_modifiers(&keys, CONTROL, 0, 0, 0);
    check_key(&keys, KEY_A, GPUI_MOD_CTRL, 0, nullptr);
    gpui_wl_keys_modifiers(&keys, MOD1, 0, 0, 0);
    check_key(&keys, KEY_A, GPUI_MOD_ALT, 0, nullptr);
    gpui_wl_keys_modifiers(&keys, MOD4, 0, 0, 0);
    check_key(&keys, KEY_A, GPUI_MOD_SUPER, 0, nullptr);
    gpui_wl_keys_modifiers(&keys, 0, 0, 0, 0);
    check_key(&keys, KEY_A, 0, 0, "a");
    gpui_wl_keys_destroy(&keys);
}

static void test_keymap_and_group_changes(void) {
    gpui_wl_keys_t keys = {0};
    TEST_ASSERT(!gpui_wl_keys_load(&keys, "", 0));
    TEST_ASSERT(!gpui_wl_keys_load(&keys, "bad", 3));
    check_key(&keys, KEY_I, 0, 0, nullptr);
    TEST_ASSERT(load_layout(&keys, "us,tr"));
    check_key(&keys, KEY_I, 0, 0, "i");
    gpui_wl_keys_modifiers(&keys, 0, 0, 0, 1);
    check_key(&keys, KEY_I, 0, 0, "\xc4\xb1"); /* dotless i */
    gpui_wl_keys_modifiers(&keys, MOD5, 0, 0, 1);
    check_key(&keys, KEY_E, 0, 0, "\xe2\x82\xac"); /* AltGr + E */
    TEST_ASSERT(load_layout(&keys, "us"));
    check_key(&keys, KEY_I, 0, 0, "i");
    gpui_wl_keys_destroy(&keys);
}

static void test_compose(void) {
    gpui_wl_keys_t keys = {0};
    TEST_ASSERT(load_layout(&keys, "us"));
    check_key(&keys, KEY_RIGHTALT, 0, 0, nullptr);
    check_key(&keys, KEY_APOSTROPHE, 0, 0, nullptr);
    check_key(&keys, KEY_E, 0, 0, "\xc3\xa9");
    check_key(&keys, KEY_RIGHTALT, 0, 0, nullptr);
    check_key(&keys, KEY_ESC, 0, '\x1b', nullptr);
    check_key(&keys, KEY_E, 0, 0, "e");
    check_key(&keys, UINT32_MAX, 0, 0, nullptr);
    gpui_wl_keys_destroy(&keys);
}

int main(void) {
    RUN_TEST(test_compose);
    RUN_TEST(test_controls);
    RUN_TEST(test_modifiers);
    RUN_TEST(test_keymap_and_group_changes);
    TEST_SUMMARY();
}
