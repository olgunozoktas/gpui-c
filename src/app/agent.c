#include "agent_internal.h"
#include <string.h>

/* One aligned block for node data and deltas, plus one for the index. */
static const size_t stride = sizeof(gpui_a11y_node_t) + sizeof(uint64_t) + 2*sizeof(uint32_t);

void gpui_agent_destroy(agent_state_t *s) {
    for (unsigned i = 0; i < 2; i++) {
        agent_bank_t *b = &s->banks[i];
        gpui_id_map_destroy(&b->index);
        if (b->nodes) s->allocator.free(s->allocator.ctx, b->nodes, stride * b->capacity);
    }
}

static gpui_status_t grow(agent_state_t *s, agent_bank_t *b, uint32_t n) {
    if (n <= b->capacity) return GPUI_OK;
    if (n > GPUI_MAP_MAX || n > SIZE_MAX / stride) return GPUI_ERR_CAPACITY_EXCEEDED;
    gpui_allocator_t a = s->allocator;
    b->index.alloc = a.alloc;
    b->index.release = a.free;
    b->index.ctx = a.ctx;
    if (gpui_id_map_reserve(&b->index, n)) return GPUI_ERR_OUT_OF_MEMORY;
    gpui_a11y_node_t *nodes = a.alloc(a.ctx, n * stride, 8);
    if (!nodes) return GPUI_ERR_OUT_OF_MEMORY;
    uint64_t *removed = (void *)(nodes + n);
    uint32_t *actions = (void *)(removed + n);
    uint32_t *changed = actions + n;
    if (b->index.count) {
        memcpy(nodes, b->nodes, b->index.count * sizeof(*nodes));
        memcpy(actions, b->actions, b->index.count * sizeof(*actions));
    }
    if (b == &s->banks[s->current] && s->view.revision) {
        memcpy(changed, b->changed, s->view.changed_count * sizeof(*changed));
        memcpy(removed, b->removed, s->view.removed_count * sizeof(*removed));
        s->view.nodes = nodes;
        s->view.changed_indices = changed;
        s->view.removed_ids = removed;
    }
    if (b->nodes) a.free(a.ctx, b->nodes, stride * b->capacity);
    b->nodes = nodes;
    b->actions = actions;
    b->removed = removed;
    b->changed = changed;
    b->capacity = n;
    return GPUI_OK;
}

gpui_status_t gpui_window_agent_reserve(gpui_window_t *win, uint32_t n) {
    if (!win) return GPUI_ERR_INVALID_ARG;
    agent_state_t *s = gpui_agent_storage(win);
    if (s->collecting) return GPUI_ERR_INVALID_STATE;
    gpui_status_t status = grow(s, &s->banks[0], n);
    return status == GPUI_OK ? grow(s, &s->banks[1], n) : status;
}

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
    gpui_id_map_reset(&next->index);
    next->has_widgets = false;
    s->modal_changed = false;
    s->painted_modal = 0;
    s->painted_overlay = false;
    s->focus_node = UINT32_MAX;
    s->focus_quad = s->caret_quad = UINT32_MAX;
    s->mirror_slot = UINT32_MAX;
    s->patching = false;
    s->patch_count = 0;
    s->remove_count = 0;
    s->append_count = 0;
    s->pending = GPUI_OK;
    s->collecting = true;
}

uint32_t gpui_agent_pending_count(gpui_window_t *win) {
    agent_state_t *s = gpui_agent_storage(win);
    return s->banks[1U - s->current].index.count;
}

gpui_status_t gpui_window_agent_emit(gpui_window_t *win, const gpui_a11y_node_t *node) {
    if (!win) return GPUI_ERR_INVALID_ARG;
    agent_state_t *s = gpui_agent_storage(win);
    if (!s->collecting) return GPUI_ERR_INVALID_STATE;
    if (s->pending != GPUI_OK) return s->pending;
    agent_bank_t *next = &s->banks[1U - s->current];
    if (!node) return s->pending = GPUI_ERR_INVALID_ARG;
    if (s->patching) return s->pending = GPUI_ERR_INVALID_STATE;
    if (next->index.count == next->capacity) {
        uint32_t n = next->capacity;
        if (n == GPUI_MAP_MAX) return s->pending = GPUI_ERR_CAPACITY_EXCEEDED;
        s->pending = grow(s, next, n > GPUI_MAP_MAX/2 ? GPUI_MAP_MAX : 2U*n);
        if (s->pending != GPUI_OK) return s->pending;
    }
    int pos = gpui_id_map_insert(&next->index, node->id);
    if (pos < 0) {
        s->pending = pos == GPUI_MAP_DUPLICATE ? GPUI_ERR_ALREADY_EXISTS : GPUI_ERR_OUT_OF_MEMORY;
        return s->pending;
    }
    gpui_a11y_node_t *dst = &next->nodes[pos];
    next->actions[pos] = 0;
    *dst = *node;
    dst->label[sizeof(dst->label)-1U] = 0;
    return GPUI_OK;
}

gpui_status_t gpui_window_agent_patch(gpui_window_t *win, uint64_t revision,
    const gpui_a11y_node_t *updates, uint32_t count) {
    if (!win) return GPUI_ERR_INVALID_ARG;
    agent_state_t *s = gpui_agent_storage(win);
    if (!s->collecting) return GPUI_ERR_INVALID_STATE;
    if (s->pending != GPUI_OK) return s->pending;
    const agent_bank_t *old = &s->banks[s->current];
    agent_bank_t *next = &s->banks[1U - s->current];
    if (s->patching || next->index.count || old->has_widgets || s->status != GPUI_OK ||
        !revision || revision != s->view.revision)
        return s->pending = GPUI_ERR_INVALID_STATE;
    if ((count && !updates) || count > old->index.count)
        return s->pending = GPUI_ERR_INVALID_ARG;

    /* Stage changed rows in the idle bank. Its map stays empty. No borrowed
     * pointer or published delta is modified until the renderer succeeds. */
    s->pending = grow(s, next, count);
    if (s->pending != GPUI_OK) return s->pending;
    s->patching = true;
    int previous = -1;
    for (uint32_t i = 0; i < count; ++i) {
        int pos = gpui_id_map_find(&old->index, updates[i].id);
        if (pos < 0) return s->pending = GPUI_ERR_NOT_FOUND;
        if (pos == previous) return s->pending = GPUI_ERR_ALREADY_EXISTS;
        if (pos < previous) return s->pending = GPUI_ERR_INVALID_ARG;
        if (updates[i].parent_id != old->nodes[pos].parent_id ||
            updates[i].role != old->nodes[pos].role)
            return s->pending = GPUI_ERR_INVALID_ARG;
        previous = pos;
        gpui_a11y_node_t *dst = &next->nodes[s->patch_count];
        *dst = updates[i];
        dst->label[sizeof(dst->label)-1U] = 0;
        if (!same(&old->nodes[pos], dst))
            next->changed[s->patch_count++] = (uint32_t)pos;
    }
    return GPUI_OK;
}

gpui_status_t gpui_window_agent_truncate(gpui_window_t *win, uint64_t revision, uint32_t keep) {
    /* An empty patch already validates revision, mode and frame exclusivity.
     * It needs no staging allocation and leaves the old snapshot intact. */
    gpui_status_t status = gpui_window_agent_patch(win, revision, nullptr, 0);
    if (status != GPUI_OK) return status;
    agent_state_t *s = gpui_agent_storage(win);
    if (keep > s->view.count) return s->pending = GPUI_ERR_INVALID_ARG;
    s->remove_first = keep;
    s->remove_count = s->view.count - keep;
    return GPUI_OK;
}

gpui_status_t gpui_window_agent_remove_range(gpui_window_t *win, uint64_t revision,
    uint32_t first, uint32_t count) {
    gpui_status_t status = gpui_window_agent_patch(win, revision, nullptr, 0);
    if (status != GPUI_OK) return status;
    agent_state_t *s = gpui_agent_storage(win);
    if (first > s->view.count || count > s->view.count - first)
        return s->pending = GPUI_ERR_INVALID_ARG;
    s->remove_first = first;
    s->remove_count = count;
    return GPUI_OK;
}

gpui_status_t gpui_window_agent_append(gpui_window_t *win, uint64_t revision,
    const gpui_a11y_node_t *nodes, uint32_t count) {
    gpui_status_t status = gpui_window_agent_patch(win, revision, nullptr, 0);
    if (status != GPUI_OK || !count) return status;
    agent_state_t *s = gpui_agent_storage(win);
    if (!nodes) return s->pending = GPUI_ERR_INVALID_ARG;
    agent_bank_t *bank = &s->banks[s->current];
    const uint32_t base = bank->index.count;
    gpui_id_map_t seen = s->banks[1U - s->current].index;
    if (count > bank->capacity - base || count > seen.capacity)
        return s->pending = GPUI_ERR_CAPACITY_EXCEEDED;

    /* Borrow the empty spare map without changing its layout or count.
     * Limit the probe range and subsequent clear to the size of the batch.
     * No insertion can grow the borrowed storage. */
    while ((seen.mask >> 1U) >= count + count / 2U) {
        seen.mask >>= 1U;
        ++seen.shift;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t id = nodes[i].id;
        if (gpui_id_map_find(&bank->index, id) >= 0 || gpui_id_map_insert(&seen, id) < 0) {
            s->pending = GPUI_ERR_ALREADY_EXISTS;
            break;
        }
        /* Only unpublished slots are writable before presentation. */
        gpui_a11y_node_t *dst = &bank->nodes[base + i];
        *dst = nodes[i];
        dst->label[sizeof(dst->label) - 1U] = 0;
    }
    gpui_id_map_reset(&seen);
    if (s->pending == GPUI_OK) s->append_count = count;
    return s->pending;
}

static uint32_t remove_range(agent_bank_t *bank, uint32_t first, uint32_t removed) {
    gpui_id_map_t *map = &bank->index;
    const uint32_t total = map->count;
    const uint32_t end = first + removed; /* range checked before staging */
    const uint32_t moved = total - end;
    memcpy(bank->removed, map->ids + first, (size_t)removed * sizeof(*bank->removed));

    /* Prefer a sequential clear if undoing the affected inserts would
     * take at least as many probes as rebuilding the prefix. Avoid clearing
     * a large reservation for a small live tree. */
    if (total - first >= first && (uint64_t)map->mask + 1U <= 4ULL * total) {
        gpui_id_map_reset(map);
    } else {
        /* Undo newest first. No earlier key could have probed past a
         * slot that was empty at its insertion, even after ordered rehash. */
        while (map->count > first) {
            uint64_t id = map->ids[map->count - 1U];
            map->slots[gpui_map_probe(map, id)] = 0;
            --map->count;
        }
    }

    if (moved) {
        memmove(bank->nodes + first, bank->nodes + end, (size_t)moved * sizeof(*bank->nodes));
        memmove(bank->actions + first, bank->actions + end, (size_t)moved * sizeof(*bank->actions));
        for (uint32_t i = 0; i < moved; ++i) bank->changed[i] = first + i;
    }
    /* Replay in payload order so subsequent truncations remain valid.
     * These keys were unique and the final count fits existing storage. */
    for (uint32_t i = map->count; i < total - removed; ++i)
        (void)gpui_id_map_insert(map, bank->nodes[i].id);
    return moved;
}

/* Publish only after successful presentation. If the new tree is ambiguous
 * report an error instead of exposing a partially indexed frame. */
void gpui_agent_commit(agent_state_t *s) {
    s->status = s->pending;
    if (s->pending != GPUI_OK) return;
    agent_bank_t *old = &s->banks[s->current];
    agent_bank_t *next = &s->banks[1U - s->current];
    /* A host can start an opening animation after drawing the opener.
     * Never publish that partial background, even for custom records. */
    if (gpui_agent_covered(s)) {
        gpui_id_map_reset(&next->index);
        next->has_widgets = false;
        s->patching = false;
    }
    s->published_modal = s->painted_modal;
    s->published_overlay = s->painted_overlay;
    if (s->patching) {
        if (!s->patch_count && !s->remove_count && !s->append_count) return;
        /* Distinct IDs and final capacity were checked during paint.
         * Insert in payload order to preserve reverse suffix deletion. */
        for (uint32_t i = 0; i < s->append_count; ++i) {
            const uint32_t pos = old->index.count;
            (void)gpui_id_map_insert(&old->index, old->nodes[pos].id);
            old->actions[pos] = 0;
            old->changed[i] = pos;
        }
        uint32_t moved = 0;
        if (s->remove_count) moved = remove_range(old, s->remove_first, s->remove_count);
        for (uint32_t i = 0; i < s->patch_count; ++i) {
            uint32_t pos = next->changed[i];
            old->nodes[pos] = next->nodes[i];
            old->changed[i] = pos;
        }
        s->view.previous_revision = s->view.revision;
        ++s->view.revision;
        s->view.changed_count = s->patch_count + s->append_count + moved;
        s->view.count = old->index.count;
        s->view.removed_count = s->remove_count;
        return;
    }
    /* A shrinking tree may remove every previous node. */
    s->status = grow(s, next, old->index.count);
    if (s->status != GPUI_OK) return;
    uint32_t changed = 0, removed = 0;
    for (uint32_t i = 0; i < next->index.count; ++i) {
        if (i >= old->index.count || old->actions[i] != next->actions[i] || !same(&old->nodes[i], &next->nodes[i]))
            next->changed[changed++] = i;
    }
    if (!changed && old->index.count == next->index.count && s->view.revision) {
        old->has_widgets = next->has_widgets;
        return;
    }
    for (uint32_t i = 0; i < old->index.count; ++i) {
        const uint64_t id = old->nodes[i].id;
        if (i < next->index.count && next->nodes[i].id == id) continue;
        if (gpui_id_map_find(&next->index, id) < 0) next->removed[removed++] = id;
    }
    s->view = (gpui_agent_snapshot_t){
        .previous_revision = s->view.revision, .revision = s->view.revision + 1U,
        .nodes = next->nodes, .count = next->index.count,
        .changed_indices = next->changed, .changed_count = changed,
        .removed_ids = next->removed, .removed_count = removed,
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
    int pos = gpui_id_map_find(&bank->index, id);
    return pos >= 0 ? &bank->nodes[pos] : nullptr;
}
