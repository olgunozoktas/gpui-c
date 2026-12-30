/* SPDX-License-Identifier: Apache-2.0 */
#include "agent_ui.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

typedef struct {
    aid_node_t nodes[2];
    int writes, reads, fail;
    const aid_action_t *expected;
} host_t;

static int read_row(void *context, int position, aid_node_t *out) {
    host_t *host = context;
    ++host->reads;
    *out = host->nodes[position];
    return host->fail;
}

static int apply(void *context, int position, const aid_action_t *action) {
    host_t *host = context;
    ++host->writes;
    if (position != 1 || action != host->expected) return -1;
    if (action->kind == AID_SELECT && action->data.index >= 3) return -1;
    return 0;
}

int main(void) {
    gpui_id_map_t map = {0};
    host_t host = {0};
    aid_ui_t ui = {&map, 4, &host, read_row, apply};
    aid_node_t node;
    const uint64_t id = gpui_map_key(19, 34);
    aid_node_t *row = &host.nodes[1];
    const aid_action_t actions[] = {
        {.kind = AID_PRESS}, {.kind = AID_FOCUS},
        {.kind = AID_TOGGLE}, {.kind = AID_EXPAND},
        {.kind = AID_COLLAPSE},
        {.kind = AID_SET_VALUE, .data.value = 1.25},
        {.kind = AID_SELECT, .data.index = 2},
        {.kind = AID_TEXT, .data.text = {"abc", 3}},
        {.kind = AID_TEXT, .data.text = {NULL, 0}},
        {.kind = AID_SCROLL, .data.scroll = {-10, 20}},
        {.kind = AID_DRAG, .data.drag = {0, 0, 100, 90}}
    };
    const aid_action_t bad[] = {
        {.kind = AID_TEXT, .data.text = {NULL, 2}},
        {.kind = AID_SCROLL, .data.scroll = {NAN, 1}},
        {.kind = AID_DRAG, .data.drag = {0, 1, 2, INFINITY}},
        {.kind = AID_SET_VALUE, .data.value = NAN},
        {.kind = AID_PRESS | AID_TOGGLE}
    };
    const aid_action_t bad_index = {.kind = AID_SELECT, .data.index = 3};
    CHECK(gpui_id_map_insert(&map, 0) == 0);
    CHECK(gpui_id_map_insert(&map, id) == 1);
    row->role = AID_INPUT;
    row->id = id;
    row->capabilities = AID_TEXT;
    strcpy(row->label, "Comment");
    CHECK(aid_inspect(&ui, id, &node) == AID_OK);
    CHECK(node.revision == 4 && node.id == id && strcmp(node.label, "Comment") == 0);
    CHECK(aid_inspect(&ui, 34, &node) == AID_MISSING);
    CHECK(!node.id && !node.label[0] && !node.capabilities);
    CHECK(aid_perform(&ui, id, 3, actions) == AID_STALE);
    CHECK(host.reads == 1);
    CHECK(aid_perform(&ui, id, 4, actions) == AID_UNSUPPORTED);
    row->disabled = 1;
    CHECK(aid_perform(&ui, id, 4, &actions[7]) == AID_DISABLED);
    row->disabled = 0;
    row->id = 34;
    CHECK(aid_perform(&ui, id, 4, actions) == AID_STALE);
    row->id = id;
    host.fail = 1;
    CHECK(aid_inspect(&ui, id, &node) == AID_HOST_ERROR);
    CHECK(!node.label[0] && !node.capabilities);
    host.fail = 0;
    ui.apply = NULL;
    CHECK(aid_inspect(&ui, id, &node) == AID_OK && !node.capabilities);
    CHECK(aid_perform(&ui, id, 4, &actions[7]) == AID_UNSUPPORTED);
    ui.apply = apply;
    row->private_content = row->checked = row->selected = row->expanded = 1;
    row->value = 42;
    memset(row->label, 'x', sizeof(row->label));
    CHECK(aid_inspect(&ui, id, &node) == AID_OK);
    CHECK(!node.checked && !node.selected && !node.expanded && node.value == 0);
    for (size_t i = 0; i < sizeof(node.label); ++i) CHECK(!node.label[i]);
    for (size_t i = 0; i < sizeof(actions)/sizeof(actions[0]); ++i)
        row->capabilities |= (unsigned)actions[i].kind;
    for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i)
        CHECK(aid_perform(&ui, id, 4, &bad[i]) == AID_INVALID);
    CHECK(host.writes == 0);
    for (size_t i = 0; i < sizeof(actions)/sizeof(actions[0]); ++i) {
        host.expected = &actions[i];
        CHECK(aid_perform(&ui, id, ui.revision, &actions[i]) == AID_OK);
        CHECK(host.writes == (int)i + 1);
        ++ui.revision;
    }
    host.expected = &bad_index;
    CHECK(aid_perform(&ui, id, ui.revision, &bad_index) == AID_HOST_ERROR);
    gpui_id_map_destroy(&map);
    puts("Agent UI checks passed");
    return 0;
}
