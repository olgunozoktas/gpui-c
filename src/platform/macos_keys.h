#ifndef GPUI_MACOS_KEYS_H
#define GPUI_MACOS_KEYS_H

#include "gpui/event.h"
#include <string.h>

/* Use the virtual key for controls and NSString's complete UTF-8 bytes for text.
 * AppKit returns DEL for backward delete and backtab for Shift+Tab. */
static inline size_t gpui_macos_key_events(uint32_t key_code, uint32_t modifiers, bool down,
                                           const char *utf8, size_t len, gpui_event_t out[2]) {
    out[0] = (gpui_event_t){.kind = down ? GPUI_EVENT_KEY_DOWN : GPUI_EVENT_KEY_UP,
                            .key_code = key_code, .modifiers = (uint8_t)modifiers};
    if (!down || (modifiers & (GPUI_MOD_CTRL | GPUI_MOD_SUPER))) return 1;

    char control = 0;
    switch (key_code) {
        case 0x24: /* Return */
        case 0x4c: control = '\r'; break; /* keypad Enter */
        case 0x30: control = '\t'; break;
        case 0x33: control = '\b'; break;
        case 0x35: control = '\x1b'; break;
        default: break;
    }
    if (control) {
        if (!(modifiers & GPUI_MOD_ALT)) {
            out[0].text[0] = control;
            out[0].text_len = 1;
        }
        return 1;
    }

    /* Option is needed for printable characters on some keyboard layouts.
     * Drop C0, DEL, C1 and AppKit function keys (U+F700..U+F8FF). */
    if (!utf8 || !len || len > sizeof(out[1].text)) return 1;
    const unsigned char *s = (const unsigned char *)utf8;
    for (size_t i = 0; i < len; ++i) {
        if (s[i] < 32 || s[i] == 127) return 1;
        if (s[i] == 0xc2 && i + 1 < len && s[i+1] < 0xa0) return 1;
        if (s[i] == 0xef && i + 2 < len && s[i+1] >= 0x9c && s[i+1] <= 0xa3) return 1;
    }
    out[1] = (gpui_event_t){.kind = GPUI_EVENT_TEXT_INPUT,
                            .modifiers = (uint8_t)modifiers, .text_len = (uint8_t)len};
    memcpy(out[1].text, utf8, len);
    return 2;
}

#endif
