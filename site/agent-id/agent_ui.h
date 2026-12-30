/* SPDX-License-Identifier: Apache-2.0 */
#ifndef AID_UI_H
#define AID_UI_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include "id_map.h"

/* Single UI thread. The host owns the map, dense rows and revision. Advance
 * revision on any change to public state, permissions or row associations.
 * Read must be side-effect free. Callbacks return zero on success. */
typedef enum {
    AID_OK = 0,
    AID_INVALID,
    AID_MISSING,
    AID_STALE,
    AID_DISABLED,
    AID_UNSUPPORTED,
    AID_HOST_ERROR
} aid_status_t;

typedef enum {
    AID_GROUP, AID_BUTTON, AID_CHECKBOX,
    AID_INPUT, AID_SLIDER, AID_LIST,
    AID_OPTION, AID_SCROLL_AREA, AID_HANDLE
} aid_role_t;

/* One action per request. OR these bits together in capabilities. */
typedef enum {
    AID_PRESS     = 1u << 0,
    AID_FOCUS     = 1u << 1,
    AID_TOGGLE    = 1u << 2,
    AID_SET_VALUE = 1u << 3,
    AID_TEXT      = 1u << 4,
    AID_SELECT    = 1u << 5,
    AID_SCROLL    = 1u << 6,
    AID_DRAG      = 1u << 7,
    AID_EXPAND    = 1u << 8,
    AID_COLLAPSE  = 1u << 9
} aid_action_kind_t;

typedef struct {
    uint64_t id; /* Host fills this from the dense row for identity validation. */
    uint64_t revision; /* Filled by inspect. */
    aid_role_t role;
    unsigned capabilities;
    int disabled, focused, selected, checked, expanded;
    int private_content; /* Redacts label, numeric value and selection state. */
    char label[64]; /* Only public, static UI labels. Never put editable text here. */
    double x, y, width, height; /* Logical units in host coordinates. */
    uint32_t foreground_rgba, background_rgba; /* 0xRRGGBBAA */
    double value;
} aid_node_t;

typedef struct {
    aid_action_kind_t kind;
    union {
        double value;
        struct { const char *data; size_t size; } text; /* Borrowed bytes, write only. */
        uint32_t index; /* Zero-based option index. */
        struct { double dx, dy; } scroll;
        struct { double x0, y0, x1, y1; } drag; /* Local logical coordinates. */
    } data;
} aid_action_t;

typedef int (*aid_read_fn)(void *context, int position, aid_node_t *node);
typedef int (*aid_apply_fn)(void *context, int position, const aid_action_t *action);

typedef struct {
    const gpui_id_map_t *map;
    uint64_t revision;
    void *context;
    aid_read_fn read;
    aid_apply_fn apply; /* NULL for read-only hosts. */
} aid_ui_t;

static inline aid_status_t aid_resolve(
    const aid_ui_t *ui, uint64_t id, aid_node_t *out, int *position_out)
{
    aid_node_t node = {0};
    uint64_t revision;
    int position;
    if (!out) return AID_INVALID;
    *out = node;
    if (!ui || !ui->map || !ui->read) return AID_INVALID;
    revision = ui->revision;
    position = gpui_id_map_find(ui->map, id);
    if (position < 0) return AID_MISSING;
    if (ui->read(ui->context, position, &node)) return AID_HOST_ERROR;
    if (node.id != id || ui->revision != revision) return AID_STALE;
    node.revision = revision;
    if (!ui->apply) node.capabilities = 0;
    node.label[sizeof(node.label) - 1] = '\0';
    if (node.private_content) {
        size_t i;
        for (i = 0; i < sizeof(node.label); ++i) node.label[i] = '\0';
        node.value = 0;
        node.checked = node.selected = node.expanded = 0;
    }
    if (position_out) *position_out = position;
    *out = node;
    return AID_OK;
}

static inline aid_status_t aid_inspect(
    const aid_ui_t *ui, uint64_t id, aid_node_t *out)
{
    return aid_resolve(ui, id, out, NULL);
}

/* The host enforces control-specific limits (option count, drag bounds,
 * numeric ranges and text policy). Do not log or retain action pointers. */
static inline aid_status_t aid_perform(
    const aid_ui_t *ui, uint64_t id, uint64_t expected_revision,
    const aid_action_t *action)
{
    aid_node_t node;
    aid_status_t status;
    int position;
    if (!ui || !action) return AID_INVALID;
    if (ui->revision != expected_revision) return AID_STALE;
    status = aid_resolve(ui, id, &node, &position);
    if (status != AID_OK) return status;
    if (node.disabled) return AID_DISABLED;
    if (!(node.capabilities & (unsigned)action->kind)) return AID_UNSUPPORTED;
    switch (action->kind) {
    case AID_PRESS:
    case AID_FOCUS:
    case AID_TOGGLE:
    case AID_SELECT:
    case AID_EXPAND:
    case AID_COLLAPSE:
        break;
    case AID_SET_VALUE:
        if (!isfinite(action->data.value)) return AID_INVALID;
        break;
    case AID_TEXT:
        if (action->data.text.size && !action->data.text.data) return AID_INVALID;
        break;
    case AID_SCROLL:
        if (!isfinite(action->data.scroll.dx) || !isfinite(action->data.scroll.dy))
            return AID_INVALID;
        break;
    case AID_DRAG:
        if (!isfinite(action->data.drag.x0) || !isfinite(action->data.drag.y0) ||
            !isfinite(action->data.drag.x1) || !isfinite(action->data.drag.y1))
            return AID_INVALID;
        break;
    default:
        return AID_INVALID;
    }
    return ui->apply(ui->context, position, action) ? AID_HOST_ERROR : AID_OK;
}

#endif
