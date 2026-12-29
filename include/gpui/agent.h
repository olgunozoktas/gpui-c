#ifndef GPUI_AGENT_H
#define GPUI_AGENT_H
#include "gpui/kit.h"
#include "gpui/id_index.h"

#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
GPUI_EXTERN_C_BEGIN

/* Native UI thread only. Borrowed arrays and lookup results expire on the
 * next rendered frame or window destruction. Copy before crossing threads.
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

/* Built-in widgets emit automatically. Custom controls call this in paint.
 * IDs are window-local. Reserve the top 512 IDs for anonymous labels. */
GPUI_API gpui_status_t gpui_window_agent_emit(gpui_window_t *win, const gpui_a11y_node_t *node);
GPUI_API gpui_status_t gpui_window_agent_snapshot(const gpui_window_t *win, gpui_agent_snapshot_t *out);
GPUI_API const gpui_a11y_node_t *gpui_window_agent_find(const gpui_window_t *win, uint64_t id);

GPUI_EXTERN_C_END
#endif
#endif
