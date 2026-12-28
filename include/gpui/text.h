#ifndef GPUI_TEXT_H
#define GPUI_TEXT_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

/* =========================================================================
 * 1. Piece Table Text Buffer (1,000,000+ line editing, O(log P) edits & undo)
 * ========================================================================= */
typedef struct gpui_piece_table gpui_piece_table_t;

GPUI_API gpui_piece_table_t *gpui_piece_table_create(
    const char *initial_utf8,
    size_t initial_len,
    gpui_allocator_t backing);
GPUI_API void gpui_piece_table_destroy(gpui_piece_table_t *pt);

GPUI_API gpui_status_t gpui_piece_table_insert(gpui_piece_table_t *pt, size_t byte_offset, const char *utf8, size_t len);
GPUI_API gpui_status_t gpui_piece_table_delete(gpui_piece_table_t *pt, size_t byte_offset, size_t len);
GPUI_API gpui_status_t gpui_piece_table_undo(gpui_piece_table_t *pt);
GPUI_API gpui_status_t gpui_piece_table_redo(gpui_piece_table_t *pt);

GPUI_API size_t gpui_piece_table_byte_len(const gpui_piece_table_t *pt);
GPUI_API size_t gpui_piece_table_line_count(const gpui_piece_table_t *pt);
GPUI_API size_t gpui_piece_table_piece_count(const gpui_piece_table_t *pt);

/* Reads up to dst_cap bytes starting at byte_offset; returns actual bytes copied */
GPUI_API size_t gpui_piece_table_read(const gpui_piece_table_t *pt, size_t byte_offset, char *dst, size_t dst_cap);

/* Extracts line `line_idx` (0-based, without trailing '\n') into dst; returns actual byte length */
GPUI_API size_t gpui_piece_table_get_line(const gpui_piece_table_t *pt, size_t line_idx, char *dst, size_t dst_cap);

/* =========================================================================
 * 2. Text Engine: HarfBuzz Shaping + FreeType Rasterization + FriBidi BiDi
 *    + Shelf-Packed Glyph Atlas + Shaping/Measurement Cache
 * ========================================================================= */
typedef struct gpui_glyph_metrics {
    uint32_t glyph_id;
    uint16_t atlas_x;
    uint16_t atlas_y;
    uint16_t width;
    uint16_t height;
    int16_t bearing_x;
    int16_t bearing_y;
    float advance_x;
} gpui_glyph_metrics_t;

typedef struct gpui_shaped_glyph {
    uint32_t glyph_id;
    uint32_t cluster;
    float x_offset;
    float y_offset;
    float x_advance;
    gpui_glyph_metrics_t atlas_entry;
} gpui_shaped_glyph_t;

typedef struct gpui_shaped_run {
    gpui_shaped_glyph_t *glyphs;
    uint32_t glyph_count;
    float total_width;
    float ascender;
    float descender;
    float line_height;
    bool is_rtl;
} gpui_shaped_run_t;

typedef struct gpui_text_stats {
    uint64_t shape_cache_hits;
    uint64_t shape_cache_misses;
    uint64_t glyph_cache_hits;
    uint64_t glyph_cache_misses;
    uint32_t atlas_width;
    uint32_t atlas_height;
    uint32_t atlas_glyph_count;
    bool using_harfbuzz;
    bool using_freetype;
    bool using_fribidi;
} gpui_text_stats_t;

typedef struct gpui_text_engine gpui_text_engine_t;

GPUI_API gpui_text_engine_t *gpui_text_engine_create(
    uint32_t atlas_width,
    uint32_t atlas_height,
    gpui_allocator_t backing);
GPUI_API void gpui_text_engine_destroy(gpui_text_engine_t *te);

/* Loads a TrueType/OpenType font file, or auto-discovers a system sans-serif/mono font if path == nullptr */
GPUI_API gpui_status_t gpui_text_load_font(gpui_text_engine_t *te, const char *font_path, float default_size_px);

/* Shapes UTF-8 text (with BiDi visual reordering + HarfBuzz shaping + Glyph Atlas caching) */
GPUI_API gpui_status_t gpui_text_shape(
    gpui_text_engine_t *te,
    const char *utf8,
    size_t len,
    float font_size_px,
    const gpui_shaped_run_t **out_run);

/* Measures UTF-8 text width/height (uses shaping cache) */
GPUI_API gpui_status_t gpui_text_measure(
    gpui_text_engine_t *te,
    const char *utf8,
    size_t len,
    float font_size_px,
    float *out_width,
    float *out_height);

/* Direct read-only access to the A8 monochrome glyph atlas pixels */
GPUI_API const uint8_t *gpui_text_atlas_pixels(const gpui_text_engine_t *te, uint32_t *out_w, uint32_t *out_h);
GPUI_API gpui_text_stats_t gpui_text_stats(const gpui_text_engine_t *te);

GPUI_EXTERN_C_END

#endif /* GPUI_TEXT_H */
