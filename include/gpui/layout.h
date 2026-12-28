#ifndef GPUI_LAYOUT_H
#define GPUI_LAYOUT_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"
#include "gpui/simd.h"

GPUI_EXTERN_C_BEGIN

typedef uint32_t gpui_layout_id_t;
#define GPUI_LAYOUT_INVALID UINT32_MAX

typedef enum gpui_display : uint8_t {
    GPUI_DISPLAY_FLEX = 0U,
    GPUI_DISPLAY_GRID = 1U,
    GPUI_DISPLAY_NONE = 2U
} gpui_display_t;

typedef enum gpui_flex_dir : uint8_t {
    GPUI_FLEX_ROW = 0U,
    GPUI_FLEX_COL = 1U
} gpui_flex_dir_t;

typedef enum gpui_align : uint8_t {
    GPUI_ALIGN_START = 0U,
    GPUI_ALIGN_CENTER = 1U,
    GPUI_ALIGN_END = 2U,
    GPUI_ALIGN_STRETCH = 3U
} gpui_align_t;

typedef enum gpui_justify : uint8_t {
    GPUI_JUSTIFY_START = 0U,
    GPUI_JUSTIFY_CENTER = 1U,
    GPUI_JUSTIFY_END = 2U,
    GPUI_JUSTIFY_SPACE_BETWEEN = 3U
} gpui_justify_t;

typedef struct gpui_edges {
    float top;
    float right;
    float bottom;
    float left;
} gpui_edges_t;

typedef struct gpui_layout_style {
    gpui_display_t display;
    gpui_flex_dir_t flex_dir;
    gpui_align_t align_items;
    gpui_justify_t justify_content;
    uint16_t grid_cols; /* Used when display == GPUI_DISPLAY_GRID */
    float width;        /* <= 0.0f means auto */
    float height;       /* <= 0.0f means auto */
    float min_width;
    float min_height;
    float max_width;    /* <= 0.0f means unbounded */
    float max_height;   /* <= 0.0f means unbounded */
    float flex_grow;
    float flex_shrink;
    float gap_x;
    float gap_y;
    gpui_edges_t padding;
    gpui_edges_t margin;
} gpui_layout_style_t;

typedef struct gpui_layout_stats {
    uint64_t total_nodes;
    uint64_t last_computed_nodes;
    uint64_t last_cache_hits;
    uint64_t last_pruned_subtrees;
} gpui_layout_stats_t;

typedef struct gpui_layout_engine gpui_layout_engine_t;

GPUI_INLINE gpui_layout_style_t gpui_layout_style_default(void) {
    gpui_layout_style_t s = {
        .display = GPUI_DISPLAY_FLEX,
        .flex_dir = GPUI_FLEX_ROW,
        .align_items = GPUI_ALIGN_STRETCH,
        .justify_content = GPUI_JUSTIFY_START,
        .grid_cols = 0U,
        .width = 0.0f,
        .height = 0.0f,
        .min_width = 0.0f,
        .min_height = 0.0f,
        .max_width = 0.0f,
        .max_height = 0.0f,
        .flex_grow = 0.0f,
        .flex_shrink = 1.0f,
        .gap_x = 0.0f,
        .gap_y = 0.0f,
        .padding = {0.0f, 0.0f, 0.0f, 0.0f},
        .margin = {0.0f, 0.0f, 0.0f, 0.0f},
    };
    return s;
}

GPUI_API gpui_layout_engine_t *gpui_layout_create(uint32_t max_nodes, gpui_allocator_t backing);
GPUI_API void gpui_layout_destroy(gpui_layout_engine_t *engine);
GPUI_API void gpui_layout_clear(gpui_layout_engine_t *engine);

GPUI_API gpui_status_t gpui_layout_add_node(
    gpui_layout_engine_t *engine,
    gpui_layout_id_t parent,
    const gpui_layout_style_t *style,
    gpui_layout_id_t *out_id);

GPUI_API gpui_status_t gpui_layout_set_style(
    gpui_layout_engine_t *engine,
    gpui_layout_id_t id,
    const gpui_layout_style_t *style);

GPUI_API gpui_status_t gpui_layout_mark_dirty(gpui_layout_engine_t *engine, gpui_layout_id_t id);

/* Runs incremental layout from root; unchanged subtrees with identical constraints are O(1) skipped */
GPUI_API gpui_status_t gpui_layout_compute(
    gpui_layout_engine_t *engine,
    gpui_layout_id_t root,
    float available_w,
    float available_h);

GPUI_API gpui_rect_f_t gpui_layout_get_rect(const gpui_layout_engine_t *engine, gpui_layout_id_t id);
GPUI_API uint32_t gpui_layout_node_count(const gpui_layout_engine_t *engine);
GPUI_API gpui_layout_stats_t gpui_layout_stats(const gpui_layout_engine_t *engine);

/* SoA direct accessors for SIMD batch culling / hit-testing */
GPUI_API void gpui_layout_get_soa_rects(
    const gpui_layout_engine_t *engine,
    const float **out_x,
    const float **out_y,
    const float **out_w,
    const float **out_h,
    uint32_t *out_count);

GPUI_EXTERN_C_END

#endif /* GPUI_LAYOUT_H */
