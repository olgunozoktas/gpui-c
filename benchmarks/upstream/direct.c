#include "gpui/gpui.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hover_bench.h"
#include "scene_bench.h"

static gpui_virtual_list_t list(void) {
    gpui_virtual_list_t vl;
    if (gpui_vlist_init(&vl, 50000, 24, 960, 0, gpui_allocator_system()) != GPUI_OK) abort();
    return vl;
}

static uint64_t anchor(const gpui_virtual_list_t *vl) {
    size_t index;
    double offset;
    if (gpui_vlist_logical_scroll_top(vl, &index, &offset) != GPUI_OK) abort();
    float pixels = (float)offset;
    uint32_t bits;
    memcpy(&bits, &pixels, sizeof bits);
    return ((uint64_t)index << 32) | bits;
}

static uint64_t open_list(uint32_t frame) {
    gpui_virtual_list_t vl = list();
    gpui_vlist_scroll_by(&vl, frame * 193 + 1);
    uint64_t result = anchor(&vl);
    gpui_vlist_destroy(&vl);
    return result;
}

static gpui_virtual_list_t state;

static uint64_t scroll(uint32_t frame, bool jump) {
    gpui_vlist_scroll_to(&state, 0);
    uint32_t last = 0;
    uint64_t hash = 0;
    for (uint32_t i = 0; i < 512; ++i) {
        uint32_t target = jump ? 1 + (i * 73939 + frame * 977) % 1199000
                               : 1 + (i < 256 ? i : 512 - i) * 37 + frame % 24;
        gpui_vlist_scroll_by(&state, (double)target - (double)last);
        hash = hash * 257 + anchor(&state);
        last = target;
    }
    return hash;
}

static uint64_t wheel(uint32_t frame) { return scroll(frame, false); }
static uint64_t jump(uint32_t frame) { return scroll(frame, true); }

static uint64_t restore(uint32_t frame) {
    uint64_t hash = 0;
    for (uint32_t i = 0; i < 512; ++i) {
        size_t row = (i * 1877 + frame * 73) % 49960;
        if (gpui_vlist_scroll_to_item(&state, row, (i + frame) % 24) != GPUI_OK) abort();
        float pixels = (float)state.scroll_offset;
        uint32_t bits;
        memcpy(&bits, &pixels, sizeof bits);
        hash = hash * 257 + bits;
    }
    return hash;
}

static void measure(const char *name, uint64_t (*run)(uint32_t)) {
    for (uint32_t frame = 0; frame < 40; ++frame) {
        uint64_t start = gpui_time_now_ns();
        uint64_t checksum = run(frame);
        uint64_t ns = gpui_time_now_ns() - start;
        printf("%s %u %" PRIu64 " %" PRIu64 "\n", name, frame, checksum, ns);
    }
}

int main(void) {
    measure("open", open_list);
    state = list();
    measure("wheel", wheel);
    measure("jump", jump);
    measure("restore", restore);
    gpui_vlist_destroy(&state);
    measure("hover", hover_run);
    measure("scene", scene_run);
}
