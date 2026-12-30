/* Synthetic NSEvent inputs, with no dependency on an AppKit session. */
#include "platform/macos_keys.h"
#include "test_framework.h"

static void check_key(uint32_t code, uint8_t mods, const char *chars, char control, bool printable) {
    gpui_event_t events[2];
    size_t len = chars ? strlen(chars) : 0;
    TEST_ASSERT_EQ_U64(gpui_macos_key_events(code, mods, true, chars, len, events), printable ? 2 : 1);
    TEST_ASSERT(events[0].kind == GPUI_EVENT_KEY_DOWN);
    TEST_ASSERT_EQ_U64(events[0].key_code, code);
    TEST_ASSERT_EQ_U64(events[0].modifiers, mods);
    TEST_ASSERT_EQ_U64(events[0].text_len, control ? 1 : 0);
    TEST_ASSERT(events[0].text[0] == control);
    if (printable) {
        TEST_ASSERT(events[1].kind == GPUI_EVENT_TEXT_INPUT);
        TEST_ASSERT_EQ_U64(events[1].modifiers, mods);
        TEST_ASSERT_EQ_U64(events[1].text_len, len);
        TEST_ASSERT(memcmp(events[1].text, chars, len) == 0);
    }
    TEST_ASSERT_EQ_U64(gpui_macos_key_events(code, mods, false, chars, len, events), 1);
    TEST_ASSERT(events[0].kind == GPUI_EVENT_KEY_UP);
    TEST_ASSERT_EQ_U64(events[0].key_code, code);
    TEST_ASSERT_EQ_U64(events[0].modifiers, mods);
    TEST_ASSERT_EQ_U64(events[0].text_len, 0);
}

static void test_controls(void) {
    check_key(0x30, 0, "\t", '\t', false);
    check_key(0x30, GPUI_MOD_SHIFT, "\x19", '\t', false);
    check_key(0x24, 0, "\r", '\r', false);
    check_key(0x4c, 0, "\x03", '\r', false);
    check_key(0x33, 0, "\x7f", '\b', false);
    check_key(0x35, 0, nullptr, '\x1b', false);
    check_key(0x75, 0, "\uf728", 0, false); /* forward delete */
    check_key(0x7b, 0, "\uf702", 0, false); /* left arrow */
}

static void test_layout_and_shortcuts(void) {
    /* C, V, ISO section, W and minus overlap ASCII controls. */
    check_key(8, 0, "c", 0, true);
    check_key(9, 0, "v", 0, true);
    check_key(10, 0, "§", 0, true);
    check_key(13, GPUI_MOD_SHIFT, "W", 0, true);
    check_key(27, 0, "-", 0, true);
    check_key(0x31, 0, " ", 0, true);
    check_key(0x22, 0, "ı", 0, true);
    check_key(0x25, GPUI_MOD_ALT, "@", 0, true);
    check_key(0x33, GPUI_MOD_ALT, "\x7f", 0, false);
    check_key(0x30, GPUI_MOD_CTRL, "\t", 0, false);
    check_key(9, GPUI_MOD_SUPER, "v", 0, false);
    check_key(0x25, GPUI_MOD_CTRL | GPUI_MOD_ALT, "@", 0, false);
}

static void test_payloads(void) {
    check_key(0, 0, nullptr, 0, false);
    check_key(0, 0, "", 0, false);
    check_key(0, 0, "a\t", 0, false);
    check_key(0, 0, "\x7f", 0, false);
    check_key(0, 0, "\xc2\x85", 0, false);
    check_key(0, 0, "a\uf700", 0, false);
    check_key(0, 0, "\uf8ff", 0, false);
    check_key(0, 0, "12345678901234ş", 0, true);
    check_key(0, 0, "123456789012345ş", 0, false);
    gpui_event_t events[2];
    TEST_ASSERT_EQ_U64(gpui_macos_key_events(0, 0, true, "a\0b", 3, events), 1);
}

int main(void) {
    RUN_TEST(test_controls);
    RUN_TEST(test_layout_and_shortcuts);
    RUN_TEST(test_payloads);
    TEST_SUMMARY();
}
