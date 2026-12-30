#ifndef GPUI_IOS_ACCOUNT_HOST_H
#define GPUI_IOS_ACCOUNT_HOST_H

#include "../../examples/mobile_account.h"

typedef mobile_account_t ios_account_t;
#define ios_account_paint mobile_account_paint
#define ios_account_reset mobile_account_reset
#define ios_account_publish mobile_account_publish

static inline bool ios_account_send(ios_account_t *host, gpui_window_t *win,
                                    const gpui_event_t *ev) {
    switch (ev->kind) {
    case GPUI_EVENT_WINDOW_RESIZE:
    case GPUI_EVENT_APP_SUSPEND:
    case GPUI_EVENT_APP_RESUME:
        ios_account_reset(host);
        gpui_window_invalidate(win);
        return false;
    case GPUI_EVENT_POINTER_DOWN:
    case GPUI_EVENT_POINTER_UP:
        if (!isfinite(ev->x) || !isfinite(ev->y)) {
            host->form.pressed = 0;
            gpui_window_invalidate(win);
            return false;
        }
        break;
    case GPUI_EVENT_POINTER_CANCEL:
    case GPUI_EVENT_FOCUS_CHANGE:
        break;
    default:
        /* All text enters through the synchronous field-bound functions. */
        return false;
    }
    return mobile_account_send(host, win, ev);
}

static inline bool ios_account_click(ios_account_t *host, gpui_window_t *win, uint64_t id) {
    return !host->form.pressed && mobile_account_click(host, win, id);
}

static inline bool ios_account_insert(ios_account_t *host, gpui_window_t *win, uint64_t field,
                                      const uint16_t *text, size_t count) {
    return count && mobile_account_replace(host, win, field, 0, text, count);
}

static inline bool ios_account_delete(ios_account_t *host, gpui_window_t *win, uint64_t field) {
    return mobile_account_replace(host, win, field, 1, nullptr, 0);
}

static inline bool ios_account_return(ios_account_t *host, gpui_window_t *win, uint64_t field) {
    if ((field != ACCOUNT_EMAIL && field != ACCOUNT_PASSWORD) ||
        field != gpui_window_focused_id(win)) return false;
    gpui_event_t key = {.kind=GPUI_EVENT_KEY_DOWN, .text_len=1};
    key.text[0] = field == ACCOUNT_EMAIL ? '\t' : '\r';
    return mobile_account_send(host, win, &key);
}
#endif
