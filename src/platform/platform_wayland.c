#define _GNU_SOURCE
#include "gpui/platform.h"

#include <stdlib.h>
#include <string.h>

#if GPUI_HAS_WAYLAND
#  include <errno.h>
#  include <fcntl.h>
#  include <poll.h>
#  include <limits.h>
#  include <sys/stat.h>
#  if defined(GPUI_HAS_WAYLAND_XKB)
#    include "wayland_keys.h"
#    include "gpui/scheduler.h"
#  endif
#  include <sys/mman.h>
#  include <unistd.h>
#  include <wayland-client.h>
#  include "xdg-shell-client-protocol.h"

#  define GPUI_WL_NUM_BUFFERS 2U

typedef struct wl_shm_slot {
    struct wl_buffer *buffer;
    uint32_t *pixels;
    size_t byte_size;
    uint32_t width;
    uint32_t height;
    bool busy;
} wl_shm_slot_t;

typedef struct wl_window_impl {
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_pointer *pointer;
    struct wl_keyboard *keyboard;
    struct wl_output *output;
    struct xdg_wm_base *wm_base;
    struct wl_surface *surface;
    struct xdg_surface *xdg_surface;
    struct xdg_toplevel *xdg_toplevel;
    struct wl_callback *frame_cb;

    wl_shm_slot_t slots[GPUI_WL_NUM_BUFFERS];
    uint32_t width;
    uint32_t height;
    float scale;
    bool configured;
    bool closed;
    bool close_pending;
    bool focused;
    uint32_t seat_id;
#if defined(GPUI_HAS_WAYLAND_XKB)
    gpui_wl_keys_t keys;
    uint32_t repeat_key;
    uint64_t repeat_due, repeat_step, repeat_delay;
#endif
    bool frame_pending;

    /* Pending events captured in Wayland callbacks and drained into poll_events */
    bool input_lost;
    gpui_event_t pending_evs[512];
    uint32_t pending_head;
    uint32_t pending_tail;
    uint32_t pending_count;

    float last_ptr_x;
    float last_ptr_y;
    gpui_allocator_t backing;
} wl_window_impl_t;

static void wl_enqueue(wl_window_impl_t *w, const gpui_event_t *ev) {
    if (!w || !ev || w->closed || w->input_lost) return;
    if (ev->kind == GPUI_EVENT_POINTER_MOVE && w->pending_count &&
        w->pending_evs[(w->pending_tail - 1U) & 511U].kind == GPUI_EVENT_POINTER_MOVE) {
        w->pending_evs[(w->pending_tail - 1U) & 511U] = *ev;
        return;
    }
    if (w->pending_count >= 512U) {
        /* Input loss is fatal. Never dispatch a partial edit or a later
         * submit after dropping part of the same compositor burst. */
        w->input_lost = true;
        return;
    }
    w->pending_evs[w->pending_tail & 511U] = *ev;
    w->pending_tail += 1U;
    w->pending_count += 1U;
}

static int create_shm_fd(size_t size) {
    int fd = -1;
#if defined(__linux__)
    fd = memfd_create("gpui-c-wl-shm", MFD_CLOEXEC);
#endif
    if (fd < 0) {
        char tmpl[] = "/tmp/gpui-c-wl-XXXXXX";
        fd = mkstemp(tmpl);
        if (fd >= 0) {
            unlink(tmpl);
        }
    }
    if (fd < 0) {
        return -1;
    }
    int rc = 0;
    do {
        rc = ftruncate(fd, (off_t)size);
    } while (rc < 0 && errno == EINTR);
    if (rc < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void wl_slot_destroy(wl_shm_slot_t *slot) {
    if (slot->buffer != nullptr) {
        wl_buffer_destroy(slot->buffer);
        slot->buffer = nullptr;
    }
    if (slot->pixels != nullptr && slot->byte_size > 0U) {
        munmap(slot->pixels, slot->byte_size);
        slot->pixels = nullptr;
    }
    slot->byte_size = 0U;
    slot->width = 0U;
    slot->height = 0U;
    slot->busy = false;
}

static void on_buffer_release(void *data, struct wl_buffer *buffer) {
    (void)buffer;
    wl_shm_slot_t *slot = (wl_shm_slot_t *)data;
    if (slot != nullptr) {
        slot->busy = false;
    }
}

static const struct wl_buffer_listener kBufferListener = {
    .release = on_buffer_release,
};

static bool wl_slot_ensure(wl_window_impl_t *w, wl_shm_slot_t *slot, uint32_t width, uint32_t height) {
    if (slot->buffer != nullptr && slot->width == width && slot->height == height) {
        return true;
    }
    wl_slot_destroy(slot);
    size_t stride = 0U;
    size_t total = 0U;
    if (gpui_ckd_mul_size(&stride, (size_t)width, sizeof(uint32_t)) ||
        gpui_ckd_mul_size(&total, stride, (size_t)height) ||
        stride > (size_t)INT32_MAX || total > (size_t)INT32_MAX) {
        return false;
    }
    int fd = create_shm_fd(total);
    if (fd < 0) {
        return false;
    }
    void *mem = mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        close(fd);
        return false;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(w->shm, fd, (int32_t)total);
    close(fd);
    if (pool == nullptr) {
        munmap(mem, total);
        return false;
    }
    struct wl_buffer *buf = wl_shm_pool_create_buffer(
        pool, 0, (int32_t)width, (int32_t)height, (int32_t)stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    if (buf == nullptr) {
        munmap(mem, total);
        return false;
    }
    wl_buffer_add_listener(buf, &kBufferListener, slot);
    slot->buffer = buf;
    slot->pixels = (uint32_t *)mem;
    slot->byte_size = total;
    slot->width = width;
    slot->height = height;
    slot->busy = false;
    return true;
}

/* Frame callback listener */
static void on_frame_done(void *data, struct wl_callback *cb, uint32_t time_ms) {
    (void)time_ms;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (cb != nullptr) {
        wl_callback_destroy(cb);
    }
    if (w != nullptr) {
        if (w->frame_cb == cb) {
            w->frame_cb = nullptr;
        }
        w->frame_pending = false;
    }
}

static const struct wl_callback_listener kFrameListener = {
    .done = on_frame_done,
};

/* XDG WM Base ping/pong */
static void on_wm_ping(void *data, struct xdg_wm_base *wm_base, uint32_t serial) {
    (void)data;
    xdg_wm_base_pong(wm_base, serial);
}

static const struct xdg_wm_base_listener kWmBaseListener = {
    .ping = on_wm_ping,
};

/* XDG Surface configure ack */
static void on_xdg_surface_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial) {
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    xdg_surface_ack_configure(xdg_surface, serial);
    if (w != nullptr) {
        w->configured = true;
    }
}

static const struct xdg_surface_listener kXdgSurfaceListener = {
    .configure = on_xdg_surface_configure,
};

/* XDG Toplevel configure / close */
static void on_toplevel_configure(
    void *data,
    struct xdg_toplevel *toplevel,
    int32_t width,
    int32_t height,
    struct wl_array *states) {
    (void)toplevel;
    (void)states;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr && width > 0 && height > 0) {
        uint32_t nw = (uint32_t)width;
        uint32_t nh = (uint32_t)height;
        if (nw != w->width || nh != w->height) {
            w->width = nw;
            w->height = nh;
            gpui_event_t ev = {.kind = GPUI_EVENT_WINDOW_RESIZE, .width = nw, .height = nh};
            wl_enqueue(w, &ev);
        }
    }
}

static void on_toplevel_close(void *data, struct xdg_toplevel *toplevel) {
    (void)toplevel;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr) {
        w->closed = true;
        w->close_pending = true;
    }
}

static const struct xdg_toplevel_listener kToplevelListener = {
    .configure = on_toplevel_configure,
    .close = on_toplevel_close,
};

/* Wayland pointer listener */
static void on_ptr_enter(void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *s, wl_fixed_t sx, wl_fixed_t sy) {
    (void)p; (void)serial; (void)s;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr) {
        w->last_ptr_x = (float)wl_fixed_to_double(sx);
        w->last_ptr_y = (float)wl_fixed_to_double(sy);
    }
}
static void on_ptr_leave(void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *s) {
    (void)p; (void)serial; (void)s;
    wl_enqueue(data, &(gpui_event_t){.kind = GPUI_EVENT_POINTER_CANCEL});
}
static void on_ptr_motion(void *data, struct wl_pointer *p, uint32_t time_ms, wl_fixed_t sx, wl_fixed_t sy) {
    (void)p; (void)time_ms;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr) {
        w->last_ptr_x = (float)wl_fixed_to_double(sx);
        w->last_ptr_y = (float)wl_fixed_to_double(sy);
        gpui_event_t ev = {.kind = GPUI_EVENT_POINTER_MOVE, .x = w->last_ptr_x, .y = w->last_ptr_y};
        wl_enqueue(w, &ev);
    }
}
static void on_ptr_button(void *data, struct wl_pointer *p, uint32_t serial, uint32_t time_ms, uint32_t button, uint32_t state) {
    (void)p; (void)serial; (void)time_ms;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr) {
        gpui_event_t ev = {
            .kind = (state == WL_POINTER_BUTTON_STATE_PRESSED) ? GPUI_EVENT_POINTER_DOWN : GPUI_EVENT_POINTER_UP,
            .button = button == 0x110U ? 1U : button == 0x111U ? 3U : button == 0x112U ? 2U : 4U,
            .x = w->last_ptr_x,
            .y = w->last_ptr_y,
        };
        wl_enqueue(w, &ev);
    }
}
static void on_ptr_axis(void *data, struct wl_pointer *p, uint32_t time_ms, uint32_t axis, wl_fixed_t value) {
    (void)p; (void)time_ms;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr) {
        gpui_event_t ev = {.kind = GPUI_EVENT_SCROLL};
        float v = (float)wl_fixed_to_double(value);
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) { ev.delta_y = v; }
        else { ev.delta_x = v; }
        wl_enqueue(w, &ev);
    }
}

static const struct wl_pointer_listener kPointerListener = {
    .enter = on_ptr_enter,
    .leave = on_ptr_leave,
    .motion = on_ptr_motion,
    .button = on_ptr_button,
    .axis = on_ptr_axis,
};

/* Wayland keyboard listener */
static void on_kb_keymap(void *data, struct wl_keyboard *kb, uint32_t fmt, int32_t fd, uint32_t sz) {
    (void)kb;
#if defined(GPUI_HAS_WAYLAND_XKB)
    wl_window_impl_t *w = data;
    w->repeat_due = 0;
    gpui_wl_keys_destroy(&w->keys);
    struct stat info;
    if (fmt == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && sz > 1U && sz <= 16U * 1024U * 1024U &&
        fd >= 0 && fstat(fd, &info) == 0 && info.st_size >= (off_t)sz) {
        const char *map = mmap(nullptr, sz, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            if (!map[sz - 1U]) (void)gpui_wl_keys_load(&w->keys, map, sz - 1U);
            munmap((void *)map, sz);
        }
    }
#else
    (void)data; (void)fmt; (void)sz;
#endif
    if (fd >= 0) close(fd);
}

static void keyboard_focus(wl_window_impl_t *w, bool focused) {
    if (w->focused == focused) return;
    w->focused = focused;
#if defined(GPUI_HAS_WAYLAND_XKB)
    w->repeat_due = 0;
    if (!focused) {
        if (w->keys.compose) xkb_compose_state_reset(w->keys.compose);
        gpui_wl_keys_modifiers(&w->keys, 0, 0, 0, 0);
    }
#endif
    wl_enqueue(w, &(gpui_event_t){.kind = GPUI_EVENT_FOCUS_CHANGE, .button = focused ? 1U : 0U});
}

static void on_kb_enter(void *data, struct wl_keyboard *kb, uint32_t serial, struct wl_surface *s, struct wl_array *keys) {
    (void)kb; (void)serial; (void)s; (void)keys;
    keyboard_focus(data, true);
}

static void on_kb_leave(void *data, struct wl_keyboard *kb, uint32_t serial, struct wl_surface *s) {
    (void)kb; (void)serial; (void)s;
    keyboard_focus(data, false);
}

static void keyboard_event(wl_window_impl_t *w, uint32_t key, bool down, bool repeat) {
    if (!w->focused || w->closed) return;
#if defined(GPUI_HAS_WAYLAND_XKB)
    gpui_event_t events[2];
    size_t count = gpui_wl_keys_translate(&w->keys, key, down, events);
    if (!repeat) {
        if (down || key == w->repeat_key) w->repeat_due = 0;
        if (down && w->repeat_step && (count == 2U || events[0].text[0] == '\b') &&
            !(events[0].modifiers & (GPUI_MOD_CTRL | GPUI_MOD_ALT | GPUI_MOD_SUPER)) &&
            xkb_keymap_key_repeats(xkb_state_get_keymap(w->keys.state), key + 8U)) {
            w->repeat_key = key;
            w->repeat_due = gpui_time_now_ns() + w->repeat_delay;
        }
    }
    for (size_t i = 0; i < count; ++i) wl_enqueue(w, &events[i]);
#else
    (void)repeat;
    wl_enqueue(w, &(gpui_event_t){.kind = down ? GPUI_EVENT_KEY_DOWN : GPUI_EVENT_KEY_UP, .key_code = key});
#endif
}

static void on_kb_key(void *data, struct wl_keyboard *kb, uint32_t serial, uint32_t time_ms, uint32_t key, uint32_t state) {
    (void)kb; (void)serial; (void)time_ms;
    keyboard_event(data, key, state == WL_KEYBOARD_KEY_STATE_PRESSED, false);
}

static void on_kb_modifiers(void *data, struct wl_keyboard *kb, uint32_t serial, uint32_t dep, uint32_t lat, uint32_t loc, uint32_t grp) {
    (void)kb; (void)serial;
#if defined(GPUI_HAS_WAYLAND_XKB)
    wl_window_impl_t *w = data;
    gpui_wl_keys_modifiers(&w->keys, dep, lat, loc, grp);
    if (w->keys.mods & (GPUI_MOD_CTRL | GPUI_MOD_ALT | GPUI_MOD_SUPER)) w->repeat_due = 0;
#else
    (void)data; (void)dep; (void)lat; (void)loc; (void)grp;
#endif
}

static void on_kb_repeat(void *data, struct wl_keyboard *kb, int32_t rate, int32_t delay) {
    (void)kb;
#if defined(GPUI_HAS_WAYLAND_XKB)
    wl_window_impl_t *w = data;
    w->repeat_due = 0;
    w->repeat_step = rate > 0 ? UINT64_C(1000000000) / (uint32_t)rate : 0;
    w->repeat_delay = delay > 0 ? (uint64_t)delay * UINT64_C(1000000) : 0;
#else
    (void)data; (void)rate; (void)delay;
#endif
}

static const struct wl_keyboard_listener kKeyboardListener = {
    .keymap = on_kb_keymap, .enter = on_kb_enter, .leave = on_kb_leave,
    .key = on_kb_key, .modifiers = on_kb_modifiers, .repeat_info = on_kb_repeat,
};

static void release_pointer(struct wl_pointer *device) {
    if (wl_pointer_get_version(device) >= WL_POINTER_RELEASE_SINCE_VERSION)
        wl_pointer_release(device);
    else
        wl_pointer_destroy(device);
}

static void release_keyboard(struct wl_keyboard *device) {
    if (wl_keyboard_get_version(device) >= WL_KEYBOARD_RELEASE_SINCE_VERSION)
        wl_keyboard_release(device);
    else
        wl_keyboard_destroy(device);
}

static void on_seat_caps(void *data, struct wl_seat *seat, uint32_t caps) {
    wl_window_impl_t *w = data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !w->pointer) {
        w->pointer = wl_seat_get_pointer(seat);
        if (w->pointer) wl_pointer_add_listener(w->pointer, &kPointerListener, w);
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && w->pointer) {
        release_pointer(w->pointer);
        w->pointer = nullptr;
        wl_enqueue(w, &(gpui_event_t){.kind = GPUI_EVENT_POINTER_CANCEL});
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !w->keyboard) {
        w->keyboard = wl_seat_get_keyboard(seat);
        if (w->keyboard) wl_keyboard_add_listener(w->keyboard, &kKeyboardListener, w);
    } else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && w->keyboard) {
        keyboard_focus(w, false);
        release_keyboard(w->keyboard);
        w->keyboard = nullptr;
#if defined(GPUI_HAS_WAYLAND_XKB)
        gpui_wl_keys_destroy(&w->keys);
        w->repeat_step = 0;
#endif
    }
}

static void on_seat_name(void *data, struct wl_seat *seat, const char *name) {
    (void)data; (void)seat; (void)name;
}

static const struct wl_seat_listener kSeatListener = {
    .capabilities = on_seat_caps, .name = on_seat_name,
};

/* Output scale listener */
static void on_output_geom(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sp, const char *mk, const char *md, int32_t tr) {
    (void)d; (void)o; (void)x; (void)y; (void)pw; (void)ph; (void)sp; (void)mk; (void)md; (void)tr;
}
static void on_output_mode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r) {
    (void)d; (void)o; (void)f; (void)w; (void)h; (void)r;
}
static void on_output_done(void *d, struct wl_output *o) { (void)d; (void)o; }
static void on_output_scale(void *data, struct wl_output *o, int32_t factor) {
    (void)o;
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w != nullptr && factor >= 1) {
        w->scale = (float)factor;
    }
}

static const struct wl_output_listener kOutputListener = {
    .geometry = on_output_geom,
    .mode = on_output_mode,
    .done = on_output_done,
    .scale = on_output_scale,
};

/* Registry global discovery */
static void on_reg_global(void *data, struct wl_registry *reg, uint32_t name, const char *iface, uint32_t ver) {
    wl_window_impl_t *w = (wl_window_impl_t *)data;
    if (w == nullptr || iface == nullptr) { return; }
    if (strcmp(iface, wl_compositor_interface.name) == 0) {
        w->compositor = (struct wl_compositor *)wl_registry_bind(reg, name, &wl_compositor_interface, ver < 4U ? ver : 4U);
    } else if (strcmp(iface, wl_shm_interface.name) == 0) {
        w->shm = (struct wl_shm *)wl_registry_bind(reg, name, &wl_shm_interface, 1U);
    } else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
        w->wm_base = (struct xdg_wm_base *)wl_registry_bind(reg, name, &xdg_wm_base_interface, 1U);
        xdg_wm_base_add_listener(w->wm_base, &kWmBaseListener, w);
    } else if (strcmp(iface, wl_seat_interface.name) == 0 && w->seat == nullptr) {
        w->seat_id = name;
        w->seat = (struct wl_seat *)wl_registry_bind(reg, name, &wl_seat_interface, ver < 4U ? ver : 4U);
        wl_seat_add_listener(w->seat, &kSeatListener, w);
    } else if (strcmp(iface, wl_output_interface.name) == 0 && w->output == nullptr) {
        w->output = (struct wl_output *)wl_registry_bind(reg, name, &wl_output_interface, ver < 2U ? ver : 2U);
        wl_output_add_listener(w->output, &kOutputListener, w);
    }
}

static void on_reg_remove(void *data, struct wl_registry *reg, uint32_t name) {
    (void)reg;
    wl_window_impl_t *w = data;
    if (w->seat && w->seat_id == name) {
        on_seat_caps(w, w->seat, 0);
        wl_seat_destroy(w->seat);
        w->seat = nullptr;
    }
}

static const struct wl_registry_listener kRegistryListener = {
    .global = on_reg_global,
    .global_remove = on_reg_remove,
};

bool gpui_platform_wayland_available(void) {
    const char *wd = getenv("WAYLAND_DISPLAY");
    if (wd == nullptr || wd[0] == '\0') {
        return false;
    }
    struct wl_display *d = wl_display_connect(nullptr);
    if (d == nullptr) {
        return false;
    }
    wl_display_disconnect(d);
    return true;
}

static void wl_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) { return; }
    wl_window_impl_t *w = (wl_window_impl_t *)win;
    if (w->frame_cb != nullptr) { wl_callback_destroy(w->frame_cb); }
    for (uint32_t i = 0U; i < GPUI_WL_NUM_BUFFERS; ++i) {
        wl_slot_destroy(&w->slots[i]);
    }
    if (w->xdg_toplevel != nullptr) { xdg_toplevel_destroy(w->xdg_toplevel); }
    if (w->xdg_surface != nullptr) { xdg_surface_destroy(w->xdg_surface); }
    if (w->surface != nullptr) { wl_surface_destroy(w->surface); }
    if (w->pointer != nullptr) { release_pointer(w->pointer); }
    if (w->keyboard != nullptr) { release_keyboard(w->keyboard); }
#if defined(GPUI_HAS_WAYLAND_XKB)
    gpui_wl_keys_destroy(&w->keys);
#endif
    if (w->seat != nullptr) { wl_seat_destroy(w->seat); }
    if (w->output != nullptr) { wl_output_destroy(w->output); }
    if (w->wm_base != nullptr) { xdg_wm_base_destroy(w->wm_base); }
    if (w->shm != nullptr) { wl_shm_destroy(w->shm); }
    if (w->compositor != nullptr) { wl_compositor_destroy(w->compositor); }
    if (w->registry != nullptr) { wl_registry_destroy(w->registry); }
    if (w->display != nullptr) { wl_display_disconnect(w->display); }
    gpui_allocator_t b = w->backing;
    b.free(b.ctx, w, sizeof(wl_window_impl_t));
}

static gpui_status_t wl_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    struct wl_display *d = wl_display_connect(nullptr);
    if (d == nullptr) {
        return GPUI_ERR_BACKEND_UNAVAILABLE;
    }
    wl_window_impl_t *w = (wl_window_impl_t *)backing.alloc(
        backing.ctx, sizeof(wl_window_impl_t), alignof(wl_window_impl_t));
    if (w == nullptr) {
        wl_display_disconnect(d);
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(w, 0, sizeof(*w));
    w->display = d;
    w->width = desc->width > 0U ? desc->width : 800U;
    w->height = desc->height > 0U ? desc->height : 600U;
    w->scale = desc->scale_factor > 0.0f ? desc->scale_factor : 1.0f;
    w->backing = backing;

    w->registry = wl_display_get_registry(d);
    wl_registry_add_listener(w->registry, &kRegistryListener, w);
    if (wl_display_roundtrip(d) < 0) {
        wl_destroy((gpui_platform_window_t *)w);
        return GPUI_ERR_IO;
    }

    if (w->compositor == nullptr || w->shm == nullptr || w->wm_base == nullptr) {
        wl_destroy((gpui_platform_window_t *)w);
        return GPUI_ERR_BACKEND_UNAVAILABLE;
    }

    w->surface = wl_compositor_create_surface(w->compositor);
    w->xdg_surface = xdg_wm_base_get_xdg_surface(w->wm_base, w->surface);
    xdg_surface_add_listener(w->xdg_surface, &kXdgSurfaceListener, w);
    w->xdg_toplevel = xdg_surface_get_toplevel(w->xdg_surface);
    xdg_toplevel_add_listener(w->xdg_toplevel, &kToplevelListener, w);
    if (desc->title != nullptr) {
        xdg_toplevel_set_title(w->xdg_toplevel, desc->title);
    }
    xdg_toplevel_set_app_id(w->xdg_toplevel, "io.gpui.c");
    wl_surface_commit(w->surface);
    if (wl_display_roundtrip(d) < 0) {
        wl_destroy((gpui_platform_window_t *)w);
        return GPUI_ERR_IO;
    }

    *out_win = (gpui_platform_window_t *)w;
    return GPUI_OK;
}

static gpui_status_t wl_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    if (win == nullptr || out_queue == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    wl_window_impl_t *w = (wl_window_impl_t *)win;
    /* The application polls with timeout zero even when idle. Dispatching
     * buffered callbacks alone would never read the compositor socket. */
    if (wl_display_dispatch_pending(w->display) < 0) return GPUI_ERR_IO;
    if (!w->closed && wl_display_prepare_read(w->display) == 0) {
        int timeout = wait_timeout_ms > INT_MAX ? INT_MAX : (int)wait_timeout_ms;
        if (w->pending_count) timeout = 0;
#if defined(GPUI_HAS_WAYLAND_XKB)
        if (w->repeat_due) {
            uint64_t now = gpui_time_now_ns();
            uint64_t ms = w->repeat_due > now ? (w->repeat_due - now + 999999U) / 1000000U : 0;
            if (ms < (uint64_t)timeout) timeout = (int)ms;
        }
#endif
        struct pollfd pfd = {.fd = wl_display_get_fd(w->display), .events = POLLIN};
        if (wl_display_flush(w->display) < 0) {
            if (errno != EAGAIN) {
                wl_display_cancel_read(w->display);
                return GPUI_ERR_IO;
            }
            pfd.events |= POLLOUT;
        }
        int rc = poll(&pfd, 1U, timeout);
        if (rc > 0 && (pfd.revents & POLLIN)) {
            if (wl_display_read_events(w->display) < 0 ||
                wl_display_dispatch_pending(w->display) < 0) return GPUI_ERR_IO;
        } else {
            bool failed = (rc < 0 && errno != EINTR) || (pfd.revents & (POLLERR | POLLHUP | POLLNVAL));
            wl_display_cancel_read(w->display);
            if (failed) return GPUI_ERR_IO;
        }
    }
    if (wl_display_flush(w->display) < 0 && errno != EAGAIN) return GPUI_ERR_IO;
#if defined(GPUI_HAS_WAYLAND_XKB)
    if (w->repeat_due && !w->closed) {
        uint64_t now = gpui_time_now_ns();
        if (now >= w->repeat_due) {
            keyboard_event(w, w->repeat_key, true, true);
            w->repeat_due = now + w->repeat_step;
        }
    }
#endif
    if (w->input_lost) return GPUI_ERR_IO;
    while (w->pending_count) {
        if (gpui_event_push(out_queue, &w->pending_evs[w->pending_head & 511U]) != GPUI_OK)
            return GPUI_ERR_CAPACITY_EXCEEDED;
        w->pending_head += 1U;
        w->pending_count -= 1U;
    }
    if (w->close_pending) {
        if (gpui_event_push(out_queue, &(gpui_event_t){.kind = GPUI_EVENT_WINDOW_CLOSE}) != GPUI_OK)
            return GPUI_ERR_CAPACITY_EXCEEDED;
        w->close_pending = false;
    }
    return GPUI_OK;
}

static gpui_status_t wl_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    wl_window_impl_t *w = (wl_window_impl_t *)win;
    if (wl_display_dispatch_pending(w->display) < 0) return GPUI_ERR_IO;

    if (w->closed) return GPUI_OK;
    if (!w->configured) return GPUI_ERR_CAPACITY_EXCEEDED;
    /* Only wl_buffer.release grants ownership. Retry on the next poll
     * instead of blocking the input loop on a compositor roundtrip. */
    wl_shm_slot_t *slot = nullptr;
    for (uint32_t i = 0U; i < GPUI_WL_NUM_BUFFERS; ++i) {
        if (!w->slots[i].busy) {
            slot = &w->slots[i];
            break;
        }
    }
    if (!slot) return GPUI_ERR_CAPACITY_EXCEEDED;
    if (!wl_slot_ensure(w, slot, width, height)) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }

    size_t n = (size_t)width * (size_t)height;
    for (size_t i = 0U; i < n; ++i) {
        uint32_t p = pixels[i];
        /* Convert GPUI-C RGBA8 (R=LSB) -> Wayland WL_SHM_FORMAT_ARGB8888 (B=LSB, A=MSB) */
        slot->pixels[i] = ((p & 0x000000FFU) << 16U) |
                          (p & 0x0000FF00U) |
                          ((p & 0x00FF0000U) >> 16U) |
                          (p & 0xFF000000U);
    }

    slot->busy = true;
    wl_surface_attach(w->surface, slot->buffer, 0, 0);
    if (wl_surface_get_version(w->surface) >= WL_SURFACE_DAMAGE_BUFFER_SINCE_VERSION)
        wl_surface_damage_buffer(w->surface, 0, 0, (int32_t)width, (int32_t)height);
    else
        wl_surface_damage(w->surface, 0, 0, (int32_t)width, (int32_t)height);
    if (!w->frame_pending) {
        w->frame_cb = wl_surface_frame(w->surface);
        wl_callback_add_listener(w->frame_cb, &kFrameListener, w);
        w->frame_pending = true;
    }
    wl_surface_commit(w->surface);
    if (wl_display_flush(w->display) < 0 && errno != EAGAIN) return GPUI_ERR_IO;
    return GPUI_OK;
}

static void wl_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) { return; }
    const wl_window_impl_t *w = (const wl_window_impl_t *)win;
    if (out_w != nullptr) { *out_w = w->width; }
    if (out_h != nullptr) { *out_h = w->height; }
    if (out_scale != nullptr) { *out_scale = w->scale; }
}

static const gpui_platform_vtable_t kWaylandVtable = {
    .kind = GPUI_PLATFORM_LINUX_WAYLAND,
    .name = "Linux Wayland Native Platform (xdg-shell + wl_shm)",
    .create_window = wl_create,
    .destroy_window = wl_destroy,
    .poll_events = wl_poll,
    .present_rgba8 = wl_present,
    .get_size = wl_get_size,
};

const gpui_platform_vtable_t *gpui_platform_wayland(void) {
    return &kWaylandVtable;
}
#else
bool gpui_platform_wayland_available(void) {
    return false;
}
const gpui_platform_vtable_t *gpui_platform_wayland(void) {
    return gpui_platform_headless();
}
#endif
