/* Match src/bin/text.rs. C also validates UTF-8 and looks up glyph atlas
   entries on shape cache misses. Prime all glyphs before recording samples. */
#include "gpui/text.h"
#include "gpui/scheduler.h"
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CODE "    let value = samples[%04u].saturating_add(offset);"
enum { BATCH = 64, LENGTH = sizeof(CODE) - 1 };

static void code(char *dst, unsigned index) {
    if (snprintf(dst, LENGTH + 1, CODE, index) != LENGTH) { abort(); }
}

static const gpui_shaped_run_t *shape(gpui_text_engine_t *engine, const char *line) {
    const gpui_shaped_run_t *run = nullptr;
    if (gpui_text_shape(engine, line, LENGTH, 16.0f, &run) != GPUI_OK) { abort(); }
    return run;
}

int main(void) {
    gpui_text_engine_t *engine = gpui_text_engine_create(512U, 512U, gpui_allocator_system());
    const char *path = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";
    if (!engine || !gpui_text_stats(engine).using_harfbuzz ||
        !gpui_text_stats(engine).using_freetype ||
        gpui_text_load_font(engine, path, 16.0f) != GPUI_OK) {
        fprintf(stderr, "Need HarfBuzz, FreeType and %s\n", path);
        gpui_text_engine_destroy(engine);
        return EXIT_FAILURE;
    }
    const bool verify = getenv("CHECK_GLYPHS") != nullptr;
    char inputs[BATCH][LENGTH + 1];
    for (unsigned i = 1; i <= 10; ++i) {
        code(inputs[0], i == 10 ? 0 : 9000 + i);
        (void)shape(engine, inputs[0]);
    }
    for (unsigned mode = 0; mode < 3; ++mode) {
        for (unsigned frame = 0; frame < 40; ++frame) {
            for (unsigned row = 0; row < BATCH; ++row) {
                code(inputs[row], mode == 1 ? frame * BATCH + row + 1 : mode == 2 ? 5000 + frame + row : 0);
            }
            uint64_t ids = 0;
            uint32_t glyphs = 0;
            double width = 0.0;
            gpui_text_stats_t before = gpui_text_stats(engine);
            uint64_t start = gpui_time_now_ns();
            for (unsigned row = 0; row < BATCH; ++row) {
                const gpui_shaped_run_t *run = shape(engine, inputs[row]);
                if (verify) {
                    for (uint32_t g = 0; g < run->glyph_count; ++g) {
                        ids = ids * 1009 + run->glyphs[g].glyph_id;
                    }
                }
                glyphs += run->glyph_count;
                width += (double)run->total_width;
            }
            uint64_t ns = gpui_time_now_ns() - start;
            gpui_text_stats_t after = gpui_text_stats(engine);
            if (glyphs != BATCH * LENGTH || !isfinite(width) || width <= 0.0 ||
                (mode < 2 && after.shape_cache_misses - before.shape_cache_misses != (mode ? BATCH : 0U))) {
                abort();
            }
            printf("%s %u %" PRIu32 " %" PRIu64 " %.6f %" PRIu64 "\n",
                   mode == 1 ? "text_change" : mode == 2 ? "text_scroll" : "text_repeat", frame, glyphs, ns, width, ids);
        }
    }
    gpui_text_engine_destroy(engine);
}
