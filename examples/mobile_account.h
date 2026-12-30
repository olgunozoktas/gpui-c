#ifndef GPUI_MOBILE_ACCOUNT_HOST_H
#define GPUI_MOBILE_ACCOUNT_HOST_H

#include "account.h"
#include <math.h>

/* Serialized on the host UI thread. Input is applied synchronously so
 * private bytes never sit in the platform queue between frames. */
typedef struct mobile_account {
    account_t form;
    bool ready;
} mobile_account_t;

static inline void mobile_account_paint(gpui_window_t *win, void *ctx) {
    account_paint(&((mobile_account_t *)ctx)->form, win);
}

static inline void mobile_account_reset(mobile_account_t *host) {
    host->ready = false;
    host->form.pressed = 0;
    host->form.painted_width = 0;
}

static inline bool mobile_account_current(const mobile_account_t *host, gpui_window_t *win) {
    uint32_t width, height;
    float scale;
    gpui_window_get_size(win, &width, &height, &scale);
    return host->form.painted_width == width && host->form.painted_height == height &&
           host->form.painted_scale == scale && width != 0;
}

/* Call only after successful presentation and agent snapshot commit. */
static inline bool mobile_account_publish(mobile_account_t *host, gpui_window_t *win) {
    host->ready = mobile_account_current(host, win) &&
                  gpui_window_agent_find(win, ACCOUNT_EMAIL) &&
                  gpui_window_agent_find(win, ACCOUNT_PASSWORD) &&
                  gpui_window_agent_find(win, ACCOUNT_SUBMIT);
    return host->ready;
}

static inline bool mobile_account_send(mobile_account_t *host, gpui_window_t *win,
                                        const gpui_event_t *event) {
    if (!host->ready || !mobile_account_current(host, win)) {
        mobile_account_reset(host);
        return false;
    }
    bool handled = account_event(&host->form, win, event);
    if (handled || event->kind == GPUI_EVENT_POINTER_CANCEL || event->kind == GPUI_EVENT_POINTER_DOWN)
        gpui_window_invalidate(win);
    return handled;
}

static inline bool mobile_account_touch(mobile_account_t *host, gpui_window_t *win,
                                         int action, float x, float y) {
    if (action == 2) return false; /* No hover or dragging in this form. */
    gpui_event_t ev = {.kind=GPUI_EVENT_POINTER_CANCEL, .button=1, .x=x, .y=y};
    if (isfinite(x) && isfinite(y)) {
        if (action == 0) ev.kind = GPUI_EVENT_POINTER_DOWN;
        if (action == 1) ev.kind = GPUI_EVENT_POINTER_UP;
    }
    return mobile_account_send(host, win, &ev);
}

static inline bool mobile_account_click(mobile_account_t *host, gpui_window_t *win, uint64_t id) {
    if (!host->ready || id < ACCOUNT_EMAIL || id > ACCOUNT_SUBMIT) return false;
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    if (!node || node->disabled || !(gpui_window_agent_actions(win, id) & GPUI_AGENT_CLICK))
        return false;
    gpui_rect_f_t r = node->bounds;
    float x = r.x + r.w/2, y = r.y + r.h/2;
    return mobile_account_touch(host, win, 0, x, y) && host->form.pressed == id &&
           mobile_account_touch(host, win, 1, x, y);
}

static inline bool mobile_account_replace(mobile_account_t *host, gpui_window_t *win,
                                           uint64_t field, int erase,
                                           const uint16_t *units, size_t length) {
    if (!host->ready || !mobile_account_current(host, win) || erase < 0 ||
        field != gpui_window_focused_id(win)) return false;
    if (!account_replace_tail(&host->form, field, (size_t)erase, units, length)) return false;
    gpui_window_invalidate(win);
    return true;
}

#endif
