#ifndef GPUI_AGENT_H
#define GPUI_AGENT_H
#include "gpui/kit.h"
#include "gpui/id_index.h"

#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
#include "gpui/id_map.h"
GPUI_EXTERN_C_BEGIN

/* Native UI thread only. Borrowed arrays and lookup results expire on the
 * next reserve, rendered frame or window destruction. Copy before crossing threads.
 * A delta is valid only for a reader holding previous_revision. */
typedef struct gpui_agent_snapshot {
    uint64_t revision;
    uint64_t previous_revision;
    const gpui_a11y_node_t *nodes;
    uint32_t count;
    const uint32_t *changed_indices; /* indices in nodes, including moved items */
    uint32_t changed_count;
    const uint64_t *removed_ids;
    uint32_t removed_count;
} gpui_agent_snapshot_t;

/* Preallocate both snapshots outside paint. Full emission grows automatically. */
GPUI_API gpui_status_t gpui_window_agent_reserve(gpui_window_t *win, uint32_t capacity);

/* During paint, replace full emission for a custom-only snapshot with one
 * patch. Supply complete records in strictly increasing snapshot position
 * order, using the last published revision. Omitted records stay unchanged.
 * Pass nullptr and zero to retain the tree. Use full emission for structural
 * changes other than append or contiguous removal, for built-in widgets
 * or to recover after a rejected operation. Updates are
 * copied immediately and published only after successful presentation. */
GPUI_API gpui_status_t gpui_window_agent_patch(gpui_window_t *win, uint64_t revision,
    const gpui_a11y_node_t *updates, uint32_t count);

/* During paint, retain the first keep records of the given custom-only
 * snapshot unchanged. The caller must ensure the prefix is self-contained
 * (no parent in the removed suffix). Zero clears the tree. Keeping all
 * records preserves the revision and delta. As with patch, do not mix with
 * emission or another operation. Publish removed IDs in original order
 * only after successful presentation. Does not release reserved capacity. */
GPUI_API gpui_status_t gpui_window_agent_truncate(gpui_window_t *win, uint64_t revision,
    uint32_t keep);

/* In paint, remove count consecutive custom records starting at zero-based
 * first in the exact published revision. The surviving records, including
 * bounds and parent IDs, must remain valid unchanged. The caller ensures
 * no surviving parent reference points into the removal. Report removed IDs
 * in old order and changed indices for all shifted survivors. Zero count
 * preserves the last delta if first <= size. Same frame exclusivity and
 * recovery rules as truncate. No allocation or reduction in capacity. */
GPUI_API gpui_status_t gpui_window_agent_remove_range(gpui_window_t *win, uint64_t revision,
    uint32_t first, uint32_t count);

/* Append one batch to the given custom-only revision during paint.
 * Reserve the final total outside paint first. Insufficient room in the
 * current bank or spare ID workspace returns GPUI_ERR_CAPACITY_EXCEEDED.
 * IDs must be unique across the retained prefix and the entire batch.
 * Input records are copied before return. New IDs and changed indices
 * become visible together after presentation. Zero count preserves the
 * revision and delta. Never mix with another operation or full emission.
 * After a rejected frame recover with full emission. */
GPUI_API gpui_status_t gpui_window_agent_append(gpui_window_t *win, uint64_t revision,
    const gpui_a11y_node_t *nodes, uint32_t count);

/* Built-in widgets emit automatically. Custom controls call this in paint.
 * IDs are window-local. Reserve the top 2^32 IDs for anonymous labels. */
GPUI_API gpui_status_t gpui_window_agent_emit(gpui_window_t *win, const gpui_a11y_node_t *node);
GPUI_API gpui_status_t gpui_window_agent_snapshot(const gpui_window_t *win, gpui_agent_snapshot_t *out);
GPUI_API const gpui_a11y_node_t *gpui_window_agent_find(const gpui_window_t *win, uint64_t id);

/* Copy the last published properties, including bounds.w and bounds.h, by ID.
 * The action mask is zero for unknown, disabled, custom and read-only nodes. */
typedef enum gpui_agent_action : uint32_t {
    GPUI_AGENT_CLICK = 1U,
    GPUI_AGENT_FOCUS = 2U,
    GPUI_AGENT_SET_CHECKED = 4U,
    GPUI_AGENT_SET_EXPANDED = 8U,
    GPUI_AGENT_SET_VALUE = 16U,
    GPUI_AGENT_SELECT_TAB = 32U
} gpui_agent_action_t;

GPUI_API gpui_status_t gpui_window_agent_properties(const gpui_window_t *win, uint64_t id, gpui_a11y_node_t *out);
GPUI_API uint32_t gpui_window_agent_actions(const gpui_window_t *win, uint64_t id);

/* Declare the topmost dialog ID on the UI thread, or zero for the background.
 * Once enabled, keep this in sync on every transition, before drawing any
 * affected controls. Changing the ID cancels queued input and invalidates
 * the window. Until a matching overlay is painted the agent tree is empty.
 * An overlay drawn later cannot undo an already executed callback. */
GPUI_API void gpui_window_agent_set_modal(gpui_window_t *win, uint64_t id);

/* Queue one action on a clean, presented window. Step the frame before another
 * action. GPUI_OK means queued. A removed, retyped or disabled target drops
 * the action. Slider values clamp to the range at paint time. */
GPUI_API gpui_status_t gpui_window_agent_click(gpui_window_t *win, uint64_t id);
GPUI_API gpui_status_t gpui_window_agent_focus(gpui_window_t *win, uint64_t id);
GPUI_API gpui_status_t gpui_window_agent_set_checked(gpui_window_t *win, uint64_t id, bool checked);
GPUI_API gpui_status_t gpui_window_agent_set_expanded(gpui_window_t *win, uint64_t id, bool expanded);
GPUI_API gpui_status_t gpui_window_agent_set_value(gpui_window_t *win, uint64_t id, float value);
GPUI_API gpui_status_t gpui_window_agent_select_tab(gpui_window_t *win, uint64_t id);

/* Top-left origin, framebuffer pixels. Premultiplied RGBA8 with red in bits 0–7. */
GPUI_API gpui_status_t gpui_window_agent_pixel(gpui_window_t *win, uint32_t x, uint32_t y, uint32_t *out_rgba);

GPUI_EXTERN_C_END
#endif
#endif
