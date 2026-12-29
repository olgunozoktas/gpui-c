#ifndef GPUI_EVENT_H
#define GPUI_EVENT_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

typedef enum gpui_event_kind : uint8_t {
    GPUI_EVENT_NONE = 0U,
    GPUI_EVENT_POINTER_MOVE = 1U,
    GPUI_EVENT_POINTER_DOWN = 2U,
    GPUI_EVENT_POINTER_UP = 3U,
    GPUI_EVENT_SCROLL = 4U,
    GPUI_EVENT_KEY_DOWN = 5U,
    GPUI_EVENT_KEY_UP = 6U,
    GPUI_EVENT_TEXT_INPUT = 7U,
    GPUI_EVENT_WINDOW_RESIZE = 8U,
    GPUI_EVENT_WINDOW_CLOSE = 9U,
    GPUI_EVENT_FOCUS_CHANGE = 10U,
    GPUI_EVENT_POINTER_CANCEL = 11U,
    GPUI_EVENT_APP_SUSPEND = 12U,
    GPUI_EVENT_APP_RESUME = 13U,
    GPUI_EVENT_SURFACE_LOST = 14U,
    GPUI_EVENT_SURFACE_RECREATED = 15U,
    GPUI_EVENT_MEMORY_WARNING = 16U
} gpui_event_kind_t;

typedef enum gpui_modifiers : uint8_t {
    GPUI_MOD_NONE  = 0U,
    GPUI_MOD_SHIFT = 1U << 0U,
    GPUI_MOD_CTRL  = 1U << 1U,
    GPUI_MOD_ALT   = 1U << 2U,
    GPUI_MOD_SUPER = 1U << 3U
} gpui_modifiers_t;

typedef struct gpui_event {
    gpui_event_kind_t kind;
    uint8_t modifiers;
    uint8_t button;
    uint32_t key_code;
    float x;
    float y;
    float delta_x;
    float delta_y;
    uint32_t width;
    uint32_t height;
    char text[16];
    uint8_t text_len;
    uint64_t timestamp_ns;
} gpui_event_t;

typedef uint32_t gpui_action_id_t;
typedef uint64_t gpui_focus_id_t;
#define GPUI_FOCUS_NONE 0ULL

typedef void (*gpui_action_handler_fn)(gpui_action_id_t action, void *user_ctx);

typedef struct gpui_event_queue gpui_event_queue_t;

/* Coalescing event queue: merges consecutive POINTER_MOVE and SCROLL events */
GPUI_API gpui_event_queue_t *gpui_event_queue_create(size_t capacity, gpui_allocator_t backing);
GPUI_API void gpui_event_queue_destroy(gpui_event_queue_t *eq);
GPUI_API gpui_status_t gpui_event_push(gpui_event_queue_t *eq, const gpui_event_t *ev);
GPUI_API bool gpui_event_pop(gpui_event_queue_t *eq, gpui_event_t *out_ev);
GPUI_API size_t gpui_event_pending_count(const gpui_event_queue_t *eq);
GPUI_API uint64_t gpui_event_coalesced_count(const gpui_event_queue_t *eq);

/* Keymap & Focus Dispatch */
typedef struct gpui_keymap gpui_keymap_t;

GPUI_API gpui_keymap_t *gpui_keymap_create(size_t max_bindings, gpui_allocator_t backing);
GPUI_API void gpui_keymap_destroy(gpui_keymap_t *km);
GPUI_API gpui_status_t gpui_keymap_bind(
    gpui_keymap_t *km,
    uint32_t key_code,
    uint8_t modifiers,
    gpui_action_id_t action,
    gpui_action_handler_fn handler,
    void *user_ctx);
GPUI_API bool gpui_keymap_dispatch(const gpui_keymap_t *km, uint32_t key_code, uint8_t modifiers);

GPUI_EXTERN_C_END

#endif /* GPUI_EVENT_H */
