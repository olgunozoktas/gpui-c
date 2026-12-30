#ifndef GPUI_WAYLAND_KEYS_H
#define GPUI_WAYLAND_KEYS_H

#include "gpui/event.h"
#include <locale.h>
#include <string.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>

typedef struct gpui_wl_keys {
    struct xkb_state *state;
    struct xkb_compose_state *compose;
    uint8_t mods;
} gpui_wl_keys_t;

static inline void gpui_wl_keys_destroy(gpui_wl_keys_t *keys) {
    xkb_compose_state_unref(keys->compose);
    xkb_state_unref(keys->state);
    *keys = (gpui_wl_keys_t){0};
}

static inline bool gpui_wl_keys_load(gpui_wl_keys_t *keys, const char *map, size_t len) {
    /* Never interpret a new keyboard with a previous layout after a failed replacement. */
    gpui_wl_keys_destroy(keys);
    if (!map || !len || memchr(map, 0, len)) return false;
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES);
    if (!ctx) return false;
    struct xkb_keymap *layout = xkb_keymap_new_from_buffer(ctx, map, len,
        XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (layout) {
        keys->state = xkb_state_new(layout);
        xkb_keymap_unref(layout);
    }
    if (keys->state) {
        const char *locale = setlocale(LC_CTYPE, nullptr);
        struct xkb_compose_table *table = xkb_compose_table_new_from_locale(ctx,
            locale ? locale : "C", XKB_COMPOSE_COMPILE_NO_FLAGS);
        if (table) {
            keys->compose = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
            xkb_compose_table_unref(table);
        }
    }
    xkb_context_unref(ctx);
    return keys->state != nullptr;
}

static inline void gpui_wl_keys_modifiers(gpui_wl_keys_t *keys, uint32_t depressed,
                                         uint32_t latched, uint32_t locked, uint32_t group) {
    if (!keys->state) return;
    (void)xkb_state_update_mask(keys->state, depressed, latched, locked, 0, 0, group);
    keys->mods = 0;
    const enum xkb_state_component active = XKB_STATE_MODS_EFFECTIVE;
    if (xkb_state_mod_name_is_active(keys->state, XKB_MOD_NAME_SHIFT, active) > 0) keys->mods |= GPUI_MOD_SHIFT;
    if (xkb_state_mod_name_is_active(keys->state, XKB_MOD_NAME_CTRL, active) > 0) keys->mods |= GPUI_MOD_CTRL;
    if (xkb_state_mod_name_is_active(keys->state, XKB_MOD_NAME_ALT, active) > 0) keys->mods |= GPUI_MOD_ALT;
    if (xkb_state_mod_name_is_active(keys->state, XKB_MOD_NAME_LOGO, active) > 0) keys->mods |= GPUI_MOD_SUPER;
}

static inline size_t gpui_wl_keys_translate(gpui_wl_keys_t *keys, uint32_t code,
                                           bool down, gpui_event_t out[2]) {
    out[0] = (gpui_event_t){.kind = down ? GPUI_EVENT_KEY_DOWN : GPUI_EVENT_KEY_UP,
                            .key_code = code, .modifiers = keys->mods};
    if (!down || !keys->state || code > UINT32_MAX - 8U) return 1;
    /* Only XKB uses the +8 offset. Keep the raw evdev code for keymaps. */
    const xkb_keycode_t key = code + 8U;
    xkb_keysym_t sym = xkb_state_key_get_one_sym(keys->state, key);
    switch (sym) {
        case XKB_KEY_Tab:
        case XKB_KEY_ISO_Left_Tab: out[0].text[0] = '\t'; break;
        case XKB_KEY_Return:
        case XKB_KEY_KP_Enter: out[0].text[0] = '\r'; break;
        case XKB_KEY_BackSpace: out[0].text[0] = '\b'; break;
        case XKB_KEY_Escape: out[0].text[0] = '\x1b'; break;
        default: break;
    }
    if (out[0].text[0]) out[0].text_len = 1;
    if (out[0].text_len || (keys->mods & (GPUI_MOD_CTRL | GPUI_MOD_ALT | GPUI_MOD_SUPER))) {
        if (keys->compose) xkb_compose_state_reset(keys->compose);
        return 1;
    }
    out[1] = (gpui_event_t){.kind = GPUI_EVENT_TEXT_INPUT, .modifiers = keys->mods};
    int n;
    if (keys->compose && xkb_compose_state_feed(keys->compose, sym) == XKB_COMPOSE_FEED_ACCEPTED &&
        xkb_compose_state_get_status(keys->compose) != XKB_COMPOSE_NOTHING) {
        enum xkb_compose_status status = xkb_compose_state_get_status(keys->compose);
        if (status == XKB_COMPOSE_COMPOSING) return 1;
        n = status == XKB_COMPOSE_COMPOSED ?
            xkb_compose_state_get_utf8(keys->compose, out[1].text, sizeof(out[1].text)) : 0;
        xkb_compose_state_reset(keys->compose);
    } else {
        n = xkb_state_key_get_utf8(keys->state, key, out[1].text, sizeof(out[1].text));
    }
    if (n <= 0 || (size_t)n >= sizeof(out[1].text)) return 1;
    for (int i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)out[1].text[i];
        if (c < 32U || c == 127U || (c == 0xc2U && i+1 < n && (unsigned char)out[1].text[i+1] < 160U))
            return 1;
    }
    out[1].text_len = (uint8_t)n;
    return 2;
}
#endif
