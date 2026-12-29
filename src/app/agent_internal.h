#ifndef GPUI_AGENT_INTERNAL_H
#define GPUI_AGENT_INTERNAL_H
#include "gpui/agent.h"
#include "gpui/id_index.h"

enum { GPUI_AGENT_LIMIT = GPUI_ID_LIMIT };

typedef struct agent_bank {
    gpui_a11y_node_t nodes[GPUI_AGENT_LIMIT];
    gpui_id_index_t index;
} agent_bank_t;

typedef struct agent_state {
    agent_bank_t banks[2];
    uint32_t changed[GPUI_AGENT_LIMIT];
    uint64_t removed[GPUI_AGENT_LIMIT];
    gpui_agent_snapshot_t view;
    gpui_status_t status;
    gpui_status_t pending;
    uint32_t current;
    bool collecting;
} agent_state_t;

agent_state_t *gpui_agent_storage(gpui_window_t *win);
const agent_state_t *gpui_agent_read_storage(const gpui_window_t *win);
void gpui_agent_begin(agent_state_t *state);
void gpui_agent_commit(agent_state_t *state);
uint32_t gpui_agent_pending_count(gpui_window_t *win);
#endif
