/* Use a fresh, unloaded engine for each timed run. Keep its creation,
 * allocation, setup and atlas verification outside the measured region. */
#include "gpui/gpui.h"
#include <stdio.h>
#include <string.h>

static bool sample(unsigned size, uint64_t *elapsed, uint64_t *checksum) {
    char text[128];
    for (unsigned i = 0; i < 95; ++i) text[i] = (char)(32 + i);
    const char extra[] = "ÇçĞğİıÖöŞşÜü";
    memcpy(text + 95, extra, sizeof(extra));
    gpui_text_engine_t *te = gpui_text_engine_create(512, 512, gpui_allocator_system());
    if (!te) return false;
    const gpui_shaped_run_t *run = nullptr;
    uint64_t start = gpui_time_now_ns();
    gpui_status_t status = gpui_text_shape(te, text, 95 + sizeof(extra) - 1, (float)size, &run);
    *elapsed = gpui_time_now_ns() - start;
    bool valid = status == GPUI_OK && run && run->glyph_count == 107;
    for (unsigned i = 1; valid && i < 107; ++i) {
        const gpui_glyph_metrics_t *m = &run->glyphs[i].atlas_entry;
        valid = m->width && m->height;
    }
    uint32_t w, h;
    const uint8_t *pixels = gpui_text_atlas_pixels(te, &w, &h);
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < (size_t)w*h; ++i)
        hash = (hash ^ pixels[i]) * UINT64_C(1099511628211);
    *checksum = hash;
    gpui_text_engine_destroy(te);
    return valid;
}

int main(void) {
    const unsigned sizes[] = {14, 26};
    printf("[");
    for (unsigned i = 0; i < 2; ++i) {
        uint64_t ref = 0;
        printf("%s{\"px\":%u,\"shape_ns\":[", i ? "," : "", sizes[i]);
        for (int j = -10; j < 101; ++j) {
            uint64_t elapsed, hash;
            if (!sample(sizes[i], &elapsed, &hash) || (j != -10 && ref != hash)) return 1;
            ref = hash;
            if (j >= 0) printf("%s%llu", j ? "," : "", (unsigned long long)elapsed);
        }
        printf("],\"atlas_fnv64\":\"%016llx\"}", (unsigned long long)ref);
    }
    puts("]");
    return 0;
}
