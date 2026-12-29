#include "gpui/plugin.h"

#include <string.h>

void gpui_plugin_registry_init(gpui_plugin_registry_t *reg, void *host_ctx) {
    if (reg == nullptr) {
        return;
    }
    memset(reg, 0, sizeof(*reg));
    reg->host.abi_version = GPUI_PLUGIN_ABI_VERSION;
    reg->host.host_ctx = host_ctx;
}

void gpui_plugin_registry_shutdown(gpui_plugin_registry_t *reg) {
    if (reg == nullptr) {
        return;
    }
    /* Shut down in reverse registration order (LIFO deterministic cleanup) */
    for (uint32_t i = reg->count; i > 0U; --i) {
        gpui_plugin_slot_t *s = &reg->slots[i - 1U];
        if (s->active && s->desc.on_shutdown != nullptr) {
            s->desc.on_shutdown(&reg->host, s->desc.plugin_ctx);
        }
        s->active = false;
        s->enabled = false;
    }
    reg->count = 0U;
}

gpui_status_t gpui_plugin_register(gpui_plugin_registry_t *reg, const gpui_plugin_desc_t *desc) {
    if (reg == nullptr || desc == nullptr || desc->name == nullptr || desc->name[0] == '\0') {
        return GPUI_ERR_INVALID_ARG;
    }
    if (desc->abi_version != GPUI_PLUGIN_ABI_VERSION) {
        return GPUI_ERR_INVALID_STATE;
    }
    if (reg->count >= GPUI_MAX_PLUGINS) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    for (uint32_t i = 0U; i < reg->count; ++i) {
        if (strcmp(reg->slots[i].desc.name, desc->name) == 0) {
            return GPUI_ERR_ALREADY_EXISTS;
        }
    }
    if (desc->on_init != nullptr) {
        gpui_status_t st = desc->on_init(&reg->host, desc->plugin_ctx);
        if (st != GPUI_OK) {
            return st;
        }
    }
    gpui_plugin_slot_t *slot = &reg->slots[reg->count++];
    memset(slot, 0, sizeof(*slot));
    slot->desc = *desc;
    slot->active = true;
    slot->enabled = true;
    return GPUI_OK;
}

gpui_status_t gpui_plugin_set_enabled(gpui_plugin_registry_t *reg, const char *name, bool enabled) {
    if (reg == nullptr || name == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    for (uint32_t i = 0U; i < reg->count; ++i) {
        if (strcmp(reg->slots[i].desc.name, name) == 0) {
            reg->slots[i].enabled = enabled;
            return GPUI_OK;
        }
    }
    return GPUI_ERR_NOT_FOUND;
}

bool gpui_plugin_is_enabled(const gpui_plugin_registry_t *reg, const char *name) {
    if (reg == nullptr || name == nullptr) {
        return false;
    }
    for (uint32_t i = 0U; i < reg->count; ++i) {
        if (strcmp(reg->slots[i].desc.name, name) == 0) {
            return reg->slots[i].active && reg->slots[i].enabled;
        }
    }
    return false;
}

uint32_t gpui_plugin_count(const gpui_plugin_registry_t *reg) {
    return reg != nullptr ? reg->count : 0U;
}

const gpui_plugin_slot_t *gpui_plugin_at(const gpui_plugin_registry_t *reg, uint32_t index) {
    if (reg == nullptr || index >= reg->count) {
        return nullptr;
    }
    return &reg->slots[index];
}

void gpui_plugin_dispatch_frame(gpui_plugin_registry_t *reg, double dt_sec, uint64_t frame_id) {
    if (reg == nullptr) {
        return;
    }
    for (uint32_t i = 0U; i < reg->count; ++i) {
        gpui_plugin_slot_t *s = &reg->slots[i];
        if (s->active && s->enabled && s->desc.on_frame != nullptr) {
            s->desc.on_frame(&reg->host, dt_sec, frame_id, s->desc.plugin_ctx);
            s->frames_run += 1U;
        }
    }
}

bool gpui_plugin_dispatch_event(gpui_plugin_registry_t *reg, const gpui_event_t *ev) {
    if (reg == nullptr || ev == nullptr) {
        return false;
    }
    for (uint32_t i = 0U; i < reg->count; ++i) {
        gpui_plugin_slot_t *s = &reg->slots[i];
        if (s->active && s->enabled && s->desc.on_event != nullptr) {
            if (s->desc.on_event(&reg->host, ev, s->desc.plugin_ctx)) {
                s->events_handled += 1U;
                return true;
            }
        }
    }
    return false;
}
