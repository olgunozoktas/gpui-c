/* Portable transport only. Synthetic bytes supplied after NSString conversion. */
#include "gpui/gpui.h"
#include "platform/macos_events.h"
#include "platform/macos_keys.h"
#include <stdio.h>

static bool batch(gpui_event_queue_t *out, mac_events_t *q) {
    for (unsigned i = 0; i < 4096; ++i) {
        gpui_event_t pair[2], ev;
        const bool tab = (i & 1U) != 0;
        uint32_t key = tab ? 0x30U : 0x29U;
        size_t count = gpui_macos_key_events(key, tab ? GPUI_MOD_SHIFT : 0U,
                                            true, tab ? "\x19" : "\xc5\x9f", tab ? 1U : 2U, pair);
        mac_post(q, pair, (unsigned)count);
        mac_flush(q, out);
        if (!gpui_event_pop(out, &ev) || ev.kind != GPUI_EVENT_KEY_DOWN || ev.key_code != key)
            return false;
        if (tab) {
            if (ev.text_len != 1 || ev.text[0] != '\t' || ev.modifiers != GPUI_MOD_SHIFT) return false;
        } else if (!gpui_event_pop(out, &ev) || ev.kind != GPUI_EVENT_TEXT_INPUT ||
                   ev.text_len != 2 || memcmp(ev.text, "\xc5\x9f", 2)) return false;
    }
    return !gpui_event_pending_count(out) && !q->count && !q->cancel;
}

int main(void) {
    gpui_event_queue_t *out = gpui_event_queue_create(128, gpui_allocator_system());
    if (!out) return 1;
    mac_events_t q = {0};
    printf("{\"keys_per_batch\":4096,\"warmup_batches\":10,\"batch_ns\":[");
    for (int i = -10; i < 101; ++i) {
        uint64_t start = gpui_time_now_ns();
        bool ok = batch(out, &q);
        uint64_t elapsed = gpui_time_now_ns() - start;
        if (!ok) {
            gpui_event_queue_destroy(out);
            return 1;
        }
        if (i >= 0) printf("%s%llu", i ? "," : "", (unsigned long long)elapsed);
    }
    puts("]}");
    gpui_event_queue_destroy(out);
    return 0;
}
