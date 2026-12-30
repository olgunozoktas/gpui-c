#ifndef GPUI_ANDROID_ACCOUNT_HOST_H
#define GPUI_ANDROID_ACCOUNT_HOST_H

#include "account.h"
#include <math.h>

/* Serialized on the Activity thread. Input is applied synchronously so
 * private bytes never sit in the platform queue between frames. */
typedef struct android_account {
    account_t form;
    bool ready;
} android_account_t;

static inline void android_account_paint(gpui_window_t *win, void *ctx) {
    account_paint(&((android_account_t *)ctx)->form, win);
}

static inline void android_account_reset(android_account_t *host) {
    host->ready = false;
    host->form.pressed = 0;
    host->form.painted_width = 0;
}

static inline bool android_account_current(const android_account_t *host, gpui_window_t *win) {
    uint32_t width, height;
    float scale;
    gpui_window_get_size(win, &width, &height, &scale);
    return host->form.painted_width == width && host->form.painted_height == height &&
           host->form.painted_scale == scale && width != 0;
}

/* Call only after successful presentation and agent snapshot commit. */
static inline bool android_account_publish(android_account_t *host, gpui_window_t *win) {
    host->ready = android_account_current(host, win) &&
                  gpui_window_agent_find(win, ACCOUNT_EMAIL) &&
                  gpui_window_agent_find(win, ACCOUNT_PASSWORD) &&
                  gpui_window_agent_find(win, ACCOUNT_SUBMIT);
    return host->ready;
}

static inline bool android_account_send(android_account_t *host, gpui_window_t *win,
                                        const gpui_event_t *event) {
    if (!host->ready || !android_account_current(host, win)) {
        android_account_reset(host);
        return false;
    }
    bool handled = account_event(&host->form, win, event);
    if (handled || event->kind == GPUI_EVENT_POINTER_CANCEL || event->kind == GPUI_EVENT_POINTER_DOWN)
        gpui_window_invalidate(win);
    return handled;
}

static inline bool android_account_touch(android_account_t *host, gpui_window_t *win,
                                         int action, float x, float y) {
    if (action == 2) return false; /* No hover or dragging in this form. */
    gpui_event_t ev = {.kind=GPUI_EVENT_POINTER_CANCEL, .button=1, .x=x, .y=y};
    if (isfinite(x) && isfinite(y)) {
        if (action == 0) ev.kind = GPUI_EVENT_POINTER_DOWN;
        if (action == 1) ev.kind = GPUI_EVENT_POINTER_UP;
    }
    return android_account_send(host, win, &ev);
}

static inline bool android_account_click(android_account_t *host, gpui_window_t *win, uint64_t id) {
    if (!host->ready || id < ACCOUNT_EMAIL || id > ACCOUNT_SUBMIT) return false;
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    if (!node || node->disabled || !(gpui_window_agent_actions(win, id) & GPUI_AGENT_CLICK))
        return false;
    gpui_rect_f_t r = node->bounds;
    float x = r.x + r.w/2, y = r.y + r.h/2;
    return android_account_touch(host, win, 0, x, y) && host->form.pressed == id &&
           android_account_touch(host, win, 1, x, y);
}

static inline bool android_account_replace(android_account_t *host, gpui_window_t *win,
                                           uint64_t field, int erase,
                                           const uint16_t *units, size_t length) {
    if (!host->ready || !android_account_current(host, win) || erase < 0 ||
        field != gpui_window_focused_id(win)) return false;
    if (!account_replace_tail(&host->form, field, (size_t)erase, units, length)) return false;
    gpui_window_invalidate(win);
    return true;
}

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
