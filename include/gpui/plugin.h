#ifndef GPUI_PLUGIN_H
#define GPUI_PLUGIN_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/event.h"

GPUI_EXTERN_C_BEGIN

#define GPUI_PLUGIN_ABI_VERSION 1U
#define GPUI_MAX_PLUGINS        32U

typedef struct gpui_plugin_host {
    uint32_t abi_version;
    void    *host_ctx;
} gpui_plugin_host_t;

typedef struct gpui_plugin_desc {
    uint32_t    abi_version; /* Must equal GPUI_PLUGIN_ABI_VERSION */
    const char *name;        /* Unique plugin identifier (e.g. "wcag_auditor") */
    const char *version;     /* Semantic version string (e.g. "1.0.0") */
    const char *description;
    void       *plugin_ctx;

    gpui_status_t (*on_init)(const gpui_plugin_host_t *host, void *plugin_ctx);
    void          (*on_frame)(const gpui_plugin_host_t *host, double dt_sec, uint64_t frame_id, void *plugin_ctx);
    bool          (*on_event)(const gpui_plugin_host_t *host, const gpui_event_t *ev, void *plugin_ctx);
    void          (*on_shutdown)(const gpui_plugin_host_t *host, void *plugin_ctx);
} gpui_plugin_desc_t;

typedef struct gpui_plugin_slot {
    gpui_plugin_desc_t desc;
    bool               active;
    bool               enabled;
    uint64_t           frames_run;
    uint64_t           events_handled;
} gpui_plugin_slot_t;

typedef struct gpui_plugin_registry {
    gpui_plugin_host_t host;
    gpui_plugin_slot_t slots[GPUI_MAX_PLUGINS];
    uint32_t           count;
} gpui_plugin_registry_t;

GPUI_API void gpui_plugin_registry_init(gpui_plugin_registry_t *reg, void *host_ctx);
GPUI_API void gpui_plugin_registry_shutdown(gpui_plugin_registry_t *reg);
GPUI_API gpui_status_t gpui_plugin_register(gpui_plugin_registry_t *reg, const gpui_plugin_desc_t *desc);
GPUI_API gpui_status_t gpui_plugin_set_enabled(gpui_plugin_registry_t *reg, const char *name, bool enabled);
GPUI_API bool gpui_plugin_is_enabled(const gpui_plugin_registry_t *reg, const char *name);
GPUI_API uint32_t gpui_plugin_count(const gpui_plugin_registry_t *reg);
GPUI_API const gpui_plugin_slot_t *gpui_plugin_at(const gpui_plugin_registry_t *reg, uint32_t index);
GPUI_API void gpui_plugin_dispatch_frame(gpui_plugin_registry_t *reg, double dt_sec, uint64_t frame_id);
GPUI_API bool gpui_plugin_dispatch_event(gpui_plugin_registry_t *reg, const gpui_event_t *ev);

GPUI_EXTERN_C_END

#endif /* GPUI_PLUGIN_H */
