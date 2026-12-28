#include "gpui/text.h"
#include "bench_common.h"

#include <string.h>

int main(void) {
    const size_t RUNS = 200U;
    double samples[200];

    /* 1. 1,000,000-line Piece Table edits at mid-file */
    const size_t LINES = 1000000U;
    const size_t LL = 12U;
    char *doc = (char *)malloc(LINES * LL);
    for (size_t i = 0U; i < LINES; ++i) {
        memcpy(doc + i * LL, "line_000000\n", LL);
    }
    gpui_piece_table_t *pt = gpui_piece_table_create(doc, LINES * LL, gpui_allocator_system());
    free(doc);

    size_t mid = 500000U * LL;
    for (size_t r = 0U; r < RUNS; ++r) {
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_piece_table_insert(pt, mid, "x", 1U);
        (void)gpui_piece_table_delete(pt, mid, 1U);
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64(gpui_piece_table_byte_len(pt));
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Text: 1M-line PieceTable ins+del", bench_compute_stats(samples, RUNS));
    gpui_piece_table_destroy(pt);

    /* 2. HarfBuzz Shaping: uncached vs cached */
    gpui_text_engine_t *te = gpui_text_engine_create(1024U, 1024U, gpui_allocator_system());
    (void)gpui_text_load_font(te, nullptr, 14.0f);
    const char *sample = "The quick brown fox jumps over the lazy dog — 120 FPS!";
    size_t slen = strlen(sample);
    const gpui_shaped_run_t *run = nullptr;

    /* Warm cache */
    (void)gpui_text_shape(te, sample, slen, 14.0f, &run);
    for (size_t r = 0U; r < RUNS; ++r) {
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_text_shape(te, sample, slen, 14.0f, &run);
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64(run->glyph_count);
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Text: HarfBuzz shape (cache HIT)", bench_compute_stats(samples, RUNS));

    /* Uncached unique strings */
    char ubuf[64];
    for (size_t r = 0U; r < RUNS; ++r) {
        int n = snprintf(ubuf, sizeof(ubuf), "Unique line payload #%06zu for shaping!", r);
        uint64_t t0 = gpui_time_now_ns();
        (void)gpui_text_shape(te, ubuf, (size_t)n, 14.0f, &run);
        uint64_t t1 = gpui_time_now_ns();
        bench_do_not_optimize_u64(run->glyph_count);
        samples[r] = (double)(t1 - t0) / 1e3;
    }
    bench_print("Text: HarfBuzz shape (cache MISS)", bench_compute_stats(samples, RUNS));

    gpui_text_engine_destroy(te);
    return 0;
}
