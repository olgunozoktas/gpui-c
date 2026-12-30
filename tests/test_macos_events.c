#include "../src/platform/macos_events.h"
#include "test_framework.h"

static void close_under_pressure(void) {
    gpui_event_queue_t *out = gpui_event_queue_create(1, gpui_allocator_system());
    TEST_ASSERT(out);
    mac_events_t q = {0};
    gpui_event_t event = {.kind=GPUI_EVENT_KEY_DOWN};
    for (unsigned i = 0; i < 128; ++i) {
        event.key_code = i;
        mac_post(&q, &event, 1);
    }
    q.closed = true;
    for (unsigned i = 0; i < 128; ++i) {
        mac_flush(&q, out);
        TEST_ASSERT(!q.notified);
        TEST_ASSERT(gpui_event_pop(out, &event) && event.kind == GPUI_EVENT_KEY_DOWN && event.key_code == i);
    }
    mac_flush(&q, out);
    TEST_ASSERT(q.notified && gpui_event_pop(out, &event) && event.kind == GPUI_EVENT_WINDOW_CLOSE);
    q.closed = true;
    mac_post(&q, &event, 1);
    mac_flush(&q, out);
    TEST_ASSERT(!gpui_event_pop(out, &event));
    gpui_event_queue_destroy(out);
}

static void final_resize(void) {
    gpui_event_queue_t *out = gpui_event_queue_create(1, gpui_allocator_system());
    TEST_ASSERT(out);
    mac_events_t q = {0};
    gpui_event_t ev = {.kind=GPUI_EVENT_POINTER_DOWN};
    for (unsigned i = 0; i < 128; ++i) mac_post(&q, &ev, 1);
    ev = (gpui_event_t){.kind=GPUI_EVENT_WINDOW_RESIZE, .width=320, .height=240};
    mac_post(&q, &ev, 1);
    ev.width = 390;
    mac_post(&q, &ev, 1);
    q.closed = true;
    for (unsigned i = 0; i < 128; ++i) {
        mac_flush(&q, out);
        TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_POINTER_DOWN);
    }
    mac_flush(&q, out);
    TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_POINTER_CANCEL);
    mac_flush(&q, out);
    TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_WINDOW_RESIZE);
    TEST_ASSERT(ev.width == 390 && ev.height == 240);
    mac_flush(&q, out);
    TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_WINDOW_CLOSE);
    gpui_event_queue_destroy(out);
}

static void pair_overflow(void) {
    gpui_event_queue_t *out = gpui_event_queue_create(128, gpui_allocator_system());
    TEST_ASSERT(out);
    mac_events_t q = {0};
    gpui_event_t pair[] = {{.kind=GPUI_EVENT_KEY_DOWN}, {.kind=GPUI_EVENT_TEXT_INPUT}};
    gpui_event_t ev;
    for (unsigned i = 0; i < 127; ++i) mac_post(&q, pair, 1);
    mac_post(&q, pair, 2);
    mac_flush(&q, out);
    for (unsigned i = 0; i < 127; ++i)
        TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_KEY_DOWN);
    TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_POINTER_CANCEL);
    mac_post(&q, pair, 2);
    mac_flush(&q, out);
    TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_KEY_DOWN);
    TEST_ASSERT(gpui_event_pop(out, &ev) && ev.kind == GPUI_EVENT_TEXT_INPUT);
    gpui_event_queue_destroy(out);
}

int main(void) {
    RUN_TEST(close_under_pressure);
    RUN_TEST(pair_overflow);
    RUN_TEST(final_resize);
    TEST_SUMMARY();
}
