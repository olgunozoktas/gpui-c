#ifndef GPUI_KIT_H
#define GPUI_KIT_H

#include "gpui/app.h"
#include "gpui/collections.h"

GPUI_EXTERN_C_BEGIN

/* =========================================================================
 * 1. Semantic Theme & Design Tokens (mirrors longbridge/gpui-kit theme/)
 * ========================================================================= */
typedef enum gpui_theme_mode : uint8_t {
    GPUI_THEME_DARK = 0U,
    GPUI_THEME_LIGHT = 1U
} gpui_theme_mode_t;

typedef struct gpui_theme {
    gpui_theme_mode_t mode;
    uint32_t bg_canvas;
    uint32_t bg_surface;
    uint32_t bg_elevated;
    uint32_t bg_hover;
    uint32_t bg_active;
    uint32_t border_subtle;
    uint32_t border_focus;
    uint32_t text_primary;
    uint32_t text_secondary;
    uint32_t text_muted;
    uint32_t accent_primary;
    uint32_t accent_primary_fg;
    uint32_t accent_success;
    uint32_t accent_warning;
    uint32_t accent_danger;
    float radius_sm;
    float radius_md;
    float radius_lg;
    float font_size_sm;
    float font_size_md;
    float font_size_lg;
} gpui_theme_t;

GPUI_API gpui_theme_t gpui_kit_theme_dark(void);
GPUI_API gpui_theme_t gpui_kit_theme_light(void);

/* =========================================================================
 * 2. Accessibility Tree (mirrors gpui-base a11y_cache.rs / AccessKit roles)
 * ========================================================================= */
typedef enum gpui_a11y_role : uint8_t {
    GPUI_A11Y_WINDOW = 0U,
    GPUI_A11Y_GROUP = 1U,
    GPUI_A11Y_BUTTON = 2U,
    GPUI_A11Y_CHECKBOX = 3U,
    GPUI_A11Y_SWITCH = 4U,
    GPUI_A11Y_RADIO = 5U,
    GPUI_A11Y_SLIDER = 6U,
    GPUI_A11Y_TEXT_INPUT = 7U,
    GPUI_A11Y_TAB = 8U,
    GPUI_A11Y_LIST = 9U,
    GPUI_A11Y_TABLE = 10U,
    GPUI_A11Y_DIALOG = 11U,
    GPUI_A11Y_LABEL = 12U,
    GPUI_A11Y_PROGRESS = 13U,
    GPUI_A11Y_LIST_ITEM = 14U,
    GPUI_A11Y_ROW = 15U,
    GPUI_A11Y_COLUMN_HEADER = 16U,
    GPUI_A11Y_CELL = 17U
} gpui_a11y_role_t;

typedef struct gpui_a11y_node {
    uint64_t id;
    uint64_t parent_id;
    gpui_a11y_role_t role;
    bool focused;
    bool disabled;
    bool checked;
    bool expanded;
    float value_num;
    gpui_rect_f_t bounds;
    char label[64];
} gpui_a11y_node_t;

typedef struct gpui_a11y_tree {
    gpui_a11y_node_t *nodes;
    uint32_t count;
    uint32_t capacity;
    gpui_allocator_t backing;
} gpui_a11y_tree_t;

GPUI_API gpui_status_t gpui_a11y_init(gpui_a11y_tree_t *tree, uint32_t capacity, gpui_allocator_t backing);
GPUI_API void gpui_a11y_destroy(gpui_a11y_tree_t *tree);
GPUI_API void gpui_a11y_begin_frame(gpui_a11y_tree_t *tree);
GPUI_API gpui_status_t gpui_a11y_push(gpui_a11y_tree_t *tree, const gpui_a11y_node_t *node);
GPUI_API const gpui_a11y_node_t *gpui_a11y_find(const gpui_a11y_tree_t *tree, uint64_t id);

/* =========================================================================
 * 3. Core Styled Widgets (Button, Checkbox, Switch, Radio, Slider, Progress,
 *    Tabs, Accordion, Badge, Dialog, Tooltip, Toast, Tree)
 * ========================================================================= */
typedef enum gpui_button_variant : uint8_t {
    GPUI_BTN_PRIMARY = 0U,
    GPUI_BTN_SECONDARY = 1U,
    GPUI_BTN_GHOST = 2U,
    GPUI_BTN_DANGER = 3U
} gpui_button_variant_t;

typedef struct gpui_widget_ctx {
    gpui_window_t *win;
    const gpui_theme_t *theme;
    gpui_a11y_tree_t *a11y; /* Optional */
    float pointer_x;
    float pointer_y;
    bool pointer_down;
    bool pointer_just_clicked;
} gpui_widget_ctx_t;

/* Single-line presentation and focus. Caller owns editing and supplies only
 * masked display text for private fields. Only the static label is published. */
GPUI_API void gpui_kit_field(gpui_widget_ctx_t *ctx, uint64_t id, gpui_rect_f_t bounds,
                            const char *label, const char *display, const char *placeholder, bool invalid);

GPUI_API bool gpui_kit_button(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *label,
    gpui_button_variant_t variant,
    bool disabled);

GPUI_API bool gpui_kit_checkbox(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *label,
    bool *checked);

GPUI_API bool gpui_kit_switch(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *label,
    bool *on);

GPUI_API bool gpui_kit_slider(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    float min_val,
    float max_val,
    float *value);

GPUI_API void gpui_kit_progress(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    float fraction);

GPUI_API void gpui_kit_badge(
    gpui_widget_ctx_t *ctx,
    gpui_rect_f_t bounds,
    const char *text,
    uint32_t bg_rgba,
    uint32_t fg_rgba);

/* Reserve tab_count consecutive nonzero IDs without wrapping. Clicking the
 * selected tab focuses it. The result reports a selection change only. */
GPUI_API bool gpui_kit_tabs(
    gpui_widget_ctx_t *ctx,
    uint64_t base_id,
    gpui_rect_f_t bounds,
    const char *const *labels,
    uint32_t tab_count,
    uint32_t *active_index);

GPUI_API bool gpui_kit_accordion_header(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *title,
    bool *expanded);

GPUI_API void gpui_kit_dialog_overlay(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t viewport,
    gpui_rect_f_t modal_bounds,
    const char *title,
    const char *body);

GPUI_API void gpui_kit_toast(
    gpui_widget_ctx_t *ctx,
    gpui_rect_f_t bounds,
    const char *message,
    uint32_t accent_rgba);

/* =========================================================================
 * 4. Variable-Height VirtualList (1,000,000+ items via Fenwick Tree O(log N))
 * ========================================================================= */
typedef struct gpui_virtual_list {
    gpui_fenwick_t heights;
    double scroll_offset;
    float viewport_height;
    uint32_t overscan;
} gpui_virtual_list_t;

typedef struct gpui_visible_range {
    size_t start_index;
    size_t end_index; /* exclusive */
    double first_item_y;
} gpui_visible_range_t;

GPUI_API gpui_status_t gpui_vlist_init(
    gpui_virtual_list_t *vl,
    size_t item_count,
    double default_item_height,
    float viewport_height,
    uint32_t overscan,
    gpui_allocator_t backing);
/* O(1) initialization for positive integer pixel heights and totals below
 * 2^53. Use the accessors, since heights.tree and heights.values start NULL.
 * The first differing edit builds the O(n) arrays using backing and may fail
 * with GPUI_ERR_OUT_OF_MEMORY, leaving the list unchanged. Use gpui_vlist_init
 * when edit latency or fractional initial heights require eager storage. */
GPUI_API gpui_status_t gpui_vlist_init_uniform(
    gpui_virtual_list_t *vl, size_t item_count, double height, float viewport_height,
    uint32_t overscan, gpui_allocator_t backing);
GPUI_API void gpui_vlist_destroy(gpui_virtual_list_t *vl);
GPUI_API gpui_status_t gpui_vlist_set_item_height(gpui_virtual_list_t *vl, size_t index, double height);
GPUI_API void gpui_vlist_scroll_by(gpui_virtual_list_t *vl, double delta_y);
GPUI_API void gpui_vlist_scroll_to(gpui_virtual_list_t *vl, double offset_y);
/* Restore a row anchor, clamped to the viewport at the end of the list.
 * Require 0 <= offset_in_item < row height. Invalid anchors leave the scroll unchanged. */
GPUI_API gpui_status_t gpui_vlist_scroll_to_item(
    gpui_virtual_list_t *vl, size_t index, double offset_in_item);
/* Row at the viewport top before overscan, plus the distance into that row.
 * Empty lists return GPUI_ERR_NOT_FOUND. Both outputs are required and are
 * written only on success. */
GPUI_API gpui_status_t gpui_vlist_logical_scroll_top(
    const gpui_virtual_list_t *vl, size_t *out_index, double *out_offset_in_item);
GPUI_API gpui_visible_range_t gpui_vlist_visible_range(const gpui_virtual_list_t *vl);

/* =========================================================================
 * 5. Virtualized DataTable (Sortable, Resizable Columns, 100K+ Rows)
 * ========================================================================= */
typedef struct gpui_table_column {
    char title[32];
    float width;
    float min_width;
    bool fixed;
    bool sort_asc;
} gpui_table_column_t;

typedef struct gpui_data_table {
    gpui_table_column_t *columns;
    uint32_t col_count;
    size_t row_count;
    uint32_t *row_order;
    int32_t sort_col;
    gpui_virtual_list_t vlist;
    size_t selected_row;
    gpui_allocator_t backing;
} gpui_data_table_t;

typedef int (*gpui_table_cmp_fn)(uint32_t row_a, uint32_t row_b, uint32_t col_idx, void *user_ctx);

GPUI_API gpui_status_t gpui_table_init(
    gpui_data_table_t *tbl,
    const gpui_table_column_t *cols,
    uint32_t col_count,
    size_t row_count,
    float row_height,
    float viewport_height,
    gpui_allocator_t backing);
GPUI_API void gpui_table_destroy(gpui_data_table_t *tbl);
GPUI_API gpui_status_t gpui_table_resize_col(gpui_data_table_t *tbl, uint32_t col_idx, float new_width);
GPUI_API gpui_status_t gpui_table_sort(
    gpui_data_table_t *tbl,
    uint32_t col_idx,
    bool ascending,
    gpui_table_cmp_fn cmp,
    void *user_ctx);
GPUI_API void gpui_table_paint_chrome(gpui_widget_ctx_t *ctx, gpui_data_table_t *tbl, gpui_rect_f_t bounds);

/* =========================================================================
 * 6. Piece-Table Code Editor State (1,000,000-line capable)
 * ========================================================================= */
typedef struct gpui_code_editor {
    gpui_piece_table_t *doc;
    size_t cursor_offset;
    size_t sel_anchor;
    size_t top_line;
    float line_height;
    bool focused;
} gpui_code_editor_t;

GPUI_API gpui_status_t gpui_editor_init(gpui_code_editor_t *ed, const char *initial_utf8, size_t len, gpui_allocator_t backing);
GPUI_API void gpui_editor_destroy(gpui_code_editor_t *ed);
GPUI_API gpui_status_t gpui_editor_insert_text(gpui_code_editor_t *ed, const char *utf8, size_t len);
GPUI_API gpui_status_t gpui_editor_backspace(gpui_code_editor_t *ed);
GPUI_API void gpui_editor_paint(gpui_widget_ctx_t *ctx, gpui_code_editor_t *ed, gpui_rect_f_t bounds);

/* =========================================================================
 * 7. Dock & Resizable Split Tree (mirrors longbridge/gpui-kit dock/)
 * ========================================================================= */
typedef enum gpui_split_axis : uint8_t {
    GPUI_SPLIT_HORIZONTAL = 0U,
    GPUI_SPLIT_VERTICAL = 1U
} gpui_split_axis_t;

typedef struct gpui_dock_node {
    bool is_leaf;
    gpui_split_axis_t axis;
    float ratio; /* 0.05 .. 0.95 */
    uint32_t first_child;
    uint32_t second_child;
    uint32_t panel_id;
    gpui_rect_f_t computed_rect;
    char title[32];
} gpui_dock_node_t;

typedef struct gpui_dock_tree {
    gpui_dock_node_t nodes[64];
    uint32_t node_count;
    uint32_t root;
} gpui_dock_tree_t;

GPUI_API void gpui_dock_init(gpui_dock_tree_t *dock, uint32_t root_panel_id, const char *root_title);
GPUI_API gpui_status_t gpui_dock_split(
    gpui_dock_tree_t *dock,
    uint32_t leaf_node_idx,
    gpui_split_axis_t axis,
    float ratio,
    uint32_t new_panel_id,
    const char *new_title,
    uint32_t *out_new_leaf_idx);
GPUI_API void gpui_dock_layout(gpui_dock_tree_t *dock, gpui_rect_f_t bounds);
GPUI_API void gpui_dock_paint(gpui_widget_ctx_t *ctx, const gpui_dock_tree_t *dock);

/* =========================================================================
 * 8. Command Palette Fuzzy Scorer & Keyboard Focus Ring (zero heap allocs)
 * ========================================================================= */
GPUI_API int32_t gpui_kit_fuzzy_score(const char *query, const char *candidate);

#define GPUI_FOCUS_RING_MAX 256U

/* Register enabled, visible controls in traversal order after begin_frame.
 * Use unique stable IDs. Only ids[0..count) are live. The previous focus
 * returns when its ID is registered, unless traversal already chose a
 * new target. An absent frame forgets it. Use current() to query focus. */
typedef struct gpui_focus_ring {
    uint64_t ids[GPUI_FOCUS_RING_MAX];
    uint32_t count;
    uint32_t focused_idx;
    bool has_focus;
} gpui_focus_ring_t;

GPUI_API void gpui_focus_ring_init(gpui_focus_ring_t *ring);
GPUI_API void gpui_focus_ring_begin_frame(gpui_focus_ring_t *ring);
GPUI_API gpui_status_t gpui_focus_ring_register(gpui_focus_ring_t *ring, uint64_t id);
GPUI_API uint64_t gpui_focus_ring_next(gpui_focus_ring_t *ring);
GPUI_API uint64_t gpui_focus_ring_prev(gpui_focus_ring_t *ring);
GPUI_API uint64_t gpui_focus_ring_current(const gpui_focus_ring_t *ring);
GPUI_API bool gpui_focus_ring_is_focused(const gpui_focus_ring_t *ring, uint64_t id);

GPUI_EXTERN_C_END

#endif /* GPUI_KIT_H */
