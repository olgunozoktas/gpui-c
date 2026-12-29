#include "gpui/agent.h"
#if !defined(GPUI_WEB_BUILD) && !defined(__wasm__)
#include "../app/agent_internal.h"
#include "gpui/renderer.h"

gpui_status_t gpui_window_agent_properties(const gpui_window_t *win, uint64_t id, gpui_a11y_node_t *out) {
    if (!win || !out) return GPUI_ERR_INVALID_ARG;
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    if (!node) return GPUI_ERR_NOT_FOUND;
    *out = *node;
    return GPUI_OK;
}

uint32_t gpui_window_agent_actions(const gpui_window_t *win, uint64_t id) {
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    return node ? gpui_agent_node_actions(gpui_agent_read_storage(win), node) : 0;
}

void gpui_window_agent_set_modal(gpui_window_t *win, uint64_t id) {
    if (!win) return;
    agent_state_t *s = gpui_agent_storage(win);
    const uint64_t previous = s->modal_declared ? s->modal : s->published_modal;
    const bool was_overlay = s->modal_declared ? previous != 0 : s->published_overlay;
    s->modal_declared = true;
    s->modal = id;
    if (id == previous && was_overlay == (id != 0)) return;
    s->modal_changed = true;
    gpui_agent_clear_decoration(win);
    s->has_click = false;
    gpui_window_invalidate(win);
}

static gpui_status_t enqueue(gpui_window_t *win, uint64_t id, uint32_t action, double value) {
    if (!win) return GPUI_ERR_INVALID_ARG;
    agent_state_t *state = gpui_agent_storage(win);
    if (!state || state->collecting || state->has_click || gpui_window_is_dirty(win)) return GPUI_ERR_INVALID_STATE;
    const gpui_a11y_node_t *node = gpui_window_agent_find(win, id);
    if (!node) return GPUI_ERR_NOT_FOUND;
    if (!(gpui_agent_node_actions(state, node) & action)) return GPUI_ERR_INVALID_STATE;
    state->pending_click = id;
    state->pending_action = action;
    state->pending_value = value;
    state->has_click = true;
    gpui_window_invalidate(win);
    return GPUI_OK;
}

gpui_status_t gpui_window_agent_click(gpui_window_t *win, uint64_t id) {
    return enqueue(win, id, GPUI_AGENT_CLICK, 0);
}

gpui_status_t gpui_window_agent_focus(gpui_window_t *win, uint64_t id) {
    return enqueue(win, id, GPUI_AGENT_FOCUS, 0);
}

gpui_status_t gpui_window_agent_set_checked(gpui_window_t *win, uint64_t id, bool checked) {
    return enqueue(win, id, GPUI_AGENT_SET_CHECKED, checked);
}

gpui_status_t gpui_window_agent_set_expanded(gpui_window_t *win, uint64_t id, bool expanded) {
    return enqueue(win, id, GPUI_AGENT_SET_EXPANDED, expanded);
}

gpui_status_t gpui_window_agent_set_value(gpui_window_t *win, uint64_t id, float value) {
    if (!GPUI_ISFINITE(value)) return GPUI_ERR_INVALID_ARG;
    return enqueue(win, id, GPUI_AGENT_SET_VALUE, (double)value);
}

gpui_status_t gpui_window_agent_select_tab(gpui_window_t *win, uint64_t id) {
    return enqueue(win, id, GPUI_AGENT_SELECT_TAB, 0);
}

gpui_status_t gpui_window_agent_pixel(gpui_window_t *win, uint32_t x, uint32_t y, uint32_t *out_rgba) {
    if (!win || !out_rgba) return GPUI_ERR_INVALID_ARG;
    if (!gpui_window_frame_count(win) || gpui_window_is_dirty(win)) return GPUI_ERR_INVALID_STATE;
    uint32_t width, height;
    const uint32_t *pixels = gpui_renderer_framebuffer(gpui_window_renderer(win), &width, &height);
    if (!pixels) return GPUI_ERR_INVALID_STATE;
    if (x >= width || y >= height) return GPUI_ERR_INVALID_ARG;
    *out_rgba = pixels[(size_t)y * width + x];
    return GPUI_OK;
}
#endif
