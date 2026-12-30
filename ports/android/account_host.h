#ifndef GPUI_ANDROID_ACCOUNT_HOST_H
#define GPUI_ANDROID_ACCOUNT_HOST_H

#include "mobile_account.h"

typedef mobile_account_t android_account_t;
#define android_account_paint mobile_account_paint
#define android_account_reset mobile_account_reset
#define android_account_current mobile_account_current
#define android_account_publish mobile_account_publish
#define android_account_send mobile_account_send
#define android_account_touch mobile_account_touch
#define android_account_click mobile_account_click
#define android_account_replace mobile_account_replace

static inline bool android_account_key(android_account_t *host, gpui_window_t *win,
                                       int code, int scalar, bool shift) {
    gpui_event_t ev = {.kind=GPUI_EVENT_KEY_DOWN, .text_len=1,
                       .modifiers=shift ? GPUI_MOD_SHIFT : 0};
    switch (code) {
    case 61: ev.text[0] = '\t'; break;
    case 66: case 160: ev.text[0] = '\r'; break;
    case 67: ev.text[0] = '\b'; break;
    default:
        /* The shared form validates the final scalar against its glyph set. */
        if (scalar < 32 || scalar > 0xffff || (scalar >= 0xd800 && scalar <= 0xdfff))
            return false;
        ev.kind = GPUI_EVENT_TEXT_INPUT;
        if (scalar < 128) ev.text[0] = (char)scalar;
        else {
            unsigned cp = (unsigned)scalar;
            if (cp < 2048) ev.text[0] = (char)(0xc0U | (cp >> 6));
            else {
                ev.text[0] = (char)(0xe0U | (cp >> 12));
                ev.text[ev.text_len++] = (char)(0x80U | ((cp >> 6) & 63U));
            }
            ev.text[ev.text_len++] = (char)(0x80U | (cp & 63U));
        }
    }
    return android_account_send(host, win, &ev);
}
#endif
