#ifndef GPUI_MACOS_EVENTS_H
#define GPUI_MACOS_EVENTS_H

#include "gpui/event.h"

/* AppKit calls all windows on one thread. Keep close outside the input
 * ring so even an inactive window with 128 queued events can shut down. */
typedef struct mac_events {
    gpui_event_t ring[128];
    unsigned head, count;
    uint32_t resize_width, resize_height;
    bool cancel, closed, notified;
} mac_events_t;

static inline void mac_post(mac_events_t *q, const gpui_event_t *events, unsigned n) {
    if (q->closed) return;
    if (q->cancel || q->resize_width || n > 128U - q->count) {
        /* Overflow cancels a press once. Avoid rescheduling that cancel
         * while a deferred resize is waiting for output space. */
        if (!q->resize_width) q->cancel = true;
        if (n == 1 && events->kind == GPUI_EVENT_WINDOW_RESIZE) {
            q->resize_width = events->width;
            q->resize_height = events->height;
        }
        return;
    }
    for (unsigned i = 0; i < n; ++i) {
        q->ring[(q->head + q->count) & 127U] = events[i];
        ++q->count;
    }
}

static inline void mac_flush(mac_events_t *q, gpui_event_queue_t *out) {
    while (q->count) {
        if (gpui_event_push(out, &q->ring[q->head]) != GPUI_OK) return;
        q->head = (q->head + 1U) & 127U;
        --q->count;
    }
    if (q->cancel) {
        const gpui_event_t cancel = {.kind=GPUI_EVENT_POINTER_CANCEL};
        if (gpui_event_push(out, &cancel) != GPUI_OK) return;
        q->cancel = false;
    }
    if (q->resize_width) {
        const gpui_event_t resize = {.kind=GPUI_EVENT_WINDOW_RESIZE,
            .width=q->resize_width, .height=q->resize_height};
        if (gpui_event_push(out, &resize) != GPUI_OK) return;
        q->resize_width = 0;
    }
    if (q->closed && !q->notified) {
        const gpui_event_t close = {.kind=GPUI_EVENT_WINDOW_CLOSE};
        q->notified = gpui_event_push(out, &close) == GPUI_OK;
    }
}
#endif
