#include "agent_internal.h"
#include <string.h>

static bool same(const gpui_a11y_node_t *a, const gpui_a11y_node_t *b) {
    return a->id == b->id && a->parent_id == b->parent_id && a->role == b->role &&
        a->focused == b->focused && a->disabled == b->disabled && a->checked == b->checked &&
        a->expanded == b->expanded && a->value_num == b->value_num &&
        a->bounds.x == b->bounds.x && a->bounds.y == b->bounds.y &&
        a->bounds.w == b->bounds.w && a->bounds.h == b->bounds.h &&
        strcmp(a->label, b->label) == 0;
}

void gpui_agent_begin(agent_state_t *s) {
    agent_bank_t *next = &s->banks[1U - s->current];
    gpui_id_index_reset(&next->index);
    s->pending = GPUI_OK;
    s->collecting = true;
}

uint32_t gpui_agent_pending_count(gpui_window_t *win) {
    agent_state_t *s = gpui_agent_storage(win);
    return s->banks[1U - s->current].index.count;
}

gpui_status_t gpui_window_agent_emit(gpui_window_t *win, const gpui_a11y_node_t *node) {
    if (!win || !node) return GPUI_ERR_INVALID_ARG;
    agent_state_t *s = gpui_agent_storage(win);
    if (!s->collecting) return GPUI_ERR_INVALID_STATE;
    if (s->pending != GPUI_OK) return s->pending;
    agent_bank_t *next = &s->banks[1U - s->current];
    int pos = gpui_id_index_insert(&next->index, node->id);
    if (pos < 0) {
        s->pending = pos == GPUI_ID_FULL ? GPUI_ERR_CAPACITY_EXCEEDED : GPUI_ERR_ALREADY_EXISTS;
        return s->pending;
    }
    gpui_a11y_node_t *dst = &next->nodes[pos];
    *dst = *node;
    dst->label[sizeof(dst->label)-1U] = 0;
    return GPUI_OK;
}

/* Publish only after successful presentation. If the new tree is ambiguous
 * report an error instead of exposing a partially indexed frame. */
void gpui_agent_commit(agent_state_t *s) {
    s->status = s->pending;
    if (s->pending != GPUI_OK) return;
    const agent_bank_t *old = &s->banks[s->current];
    const agent_bank_t *next = &s->banks[1U - s->current];
    uint32_t changed = 0, removed = 0;
    for (uint32_t i = 0; i < next->index.count; ++i) {
        if (i >= old->index.count || !same(&old->nodes[i], &next->nodes[i]))
            s->changed[changed++] = i;
    }
    if (!changed && old->index.count == next->index.count && s->view.revision) return;
    for (uint32_t i = 0; i < old->index.count; ++i) {
        const uint64_t id = old->nodes[i].id;
        if (gpui_id_index_find(&next->index, id) < 0) s->removed[removed++] = id;
    }
    s->view = (gpui_agent_snapshot_t){
        .previous_revision = s->view.revision, .revision = s->view.revision + 1U,
        .nodes = next->nodes, .count = next->index.count,
        .changed_indices = s->changed, .changed_count = changed,
        .removed_ids = s->removed, .removed_count = removed,
    };
    s->current = 1U - s->current;
}

gpui_status_t gpui_window_agent_snapshot(const gpui_window_t *win, gpui_agent_snapshot_t *out) {
    if (!win || !out) return GPUI_ERR_INVALID_ARG;
    const agent_state_t *s = gpui_agent_read_storage(win);
    *out = (gpui_agent_snapshot_t){0};
    if (s->status != GPUI_OK) return s->status;
    if (!s->view.revision) return GPUI_ERR_INVALID_STATE;
    *out = s->view;
    return GPUI_OK;
}

const gpui_a11y_node_t *gpui_window_agent_find(const gpui_window_t *win, uint64_t id) {
    if (!win) return nullptr;
    const agent_state_t *s = gpui_agent_read_storage(win);
    if (s->status != GPUI_OK) return nullptr;
    const agent_bank_t *bank = &s->banks[s->current];
    int pos = gpui_id_index_find(&bank->index, id);
    return pos >= 0 ? &bank->nodes[pos] : nullptr;
}
