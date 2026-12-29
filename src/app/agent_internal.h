#ifndef GPUI_AGENT_INTERNAL_H
#define GPUI_AGENT_INTERNAL_H
#include "gpui/agent.h"
#include "gpui/id_index.h"

typedef struct agent_bank {
    gpui_a11y_node_t *nodes;
    uint32_t *actions, *changed;
    uint64_t *removed;
    gpui_id_map_t index;
    uint32_t capacity;
    bool has_widgets;
} agent_bank_t;

typedef struct agent_state {
    agent_bank_t banks[2];
    gpui_allocator_t allocator;
    uint64_t pending_click;
    double pending_value;
    uint32_t pending_action;
    bool has_click, modal_declared, modal_changed;
    /* Older callers may draw a dialog with ID zero. Distinguish it from no overlay. */
    bool painted_overlay, published_overlay, focus_overlay;
    uint64_t modal, painted_modal, published_modal, focus_modal;
    /* One previously painted focus decoration, by index to avoid borrowed pointers. */
    uint32_t focus_node, focus_quad, caret_quad, unfocused_bg, unfocused_border;
    float unfocused_width;
    uint64_t mirror_id;
    uint32_t mirror_slot;
    gpui_agent_snapshot_t view;
    gpui_status_t status;
    gpui_status_t pending;
    uint32_t current;
    bool collecting, patching;
    uint32_t patch_count, remove_first, remove_count, append_count;
} agent_state_t;

/* node must be a live lookup result from this published bank. */
static inline uint32_t gpui_agent_node_actions(const agent_state_t *s, const gpui_a11y_node_t *node) {
    if (!node || node->disabled) return 0;
    const agent_bank_t *bank = &s->banks[s->current];
    return bank->actions[node - bank->nodes];
}

static inline bool gpui_agent_covered(const agent_state_t *s) {
    return s->modal_declared &&
           (s->modal != s->painted_modal || (s->painted_overlay && !s->modal));
}

agent_state_t *gpui_agent_storage(gpui_window_t *win);
const agent_state_t *gpui_agent_read_storage(const gpui_window_t *win);
void gpui_agent_clear_decoration(gpui_window_t *win);
void gpui_agent_destroy(agent_state_t *state);
void gpui_agent_begin(agent_state_t *state);
void gpui_agent_commit(agent_state_t *state);
uint32_t gpui_agent_pending_count(gpui_window_t *win);
#endif
