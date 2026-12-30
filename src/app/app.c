#include "gpui/app.h"
#ifndef GPUI_WEB_BUILD
#include "agent_internal.h"
#else
#include "web_internal.h"
#endif

#include <math.h>
#include <string.h>

#define GPUI_MAX_WINDOWS 32U

struct gpui_app {
    gpui_app_config_t config;
    gpui_allocator_t allocator;
    gpui_entity_store_t *entities;
    gpui_reactive_graph_t *reactive;
    gpui_scheduler_t *scheduler;
    gpui_interner_t *interner;
    gpui_window_t *windows[GPUI_MAX_WINDOWS];
    uint32_t window_count;
};

struct gpui_window {
    gpui_app_t *app;
    gpui_allocator_t allocator; /* Owned copy so teardown never dereferences freed app */
    const gpui_platform_vtable_t *platform;
    gpui_platform_window_t *plat_win;
    gpui_frame_arena_t frame_arena;
    gpui_layout_engine_t *layout;
    gpui_text_engine_t *text;
    gpui_renderer_t *renderer;
    gpui_event_queue_t *events;
    gpui_keymap_t *keymap;
    gpui_scene_t scene;
#ifndef GPUI_WEB_BUILD
    agent_state_t agents;
#endif

    gpui_render_callback_fn render_cb;
    void *render_ctx;
    gpui_event_handler_fn event_handler;
    void *event_ctx;
    gpui_anim_step_fn anim_cb;
    void *anim_ctx;
    gpui_focus_id_t focused_id;

    uint32_t width;
    uint32_t height;
    uint32_t scene_max_quads;
    uint32_t scene_max_sprites;
    float scale_factor;
    bool dirty;
    bool suspended;
    bool surface_lost;
    bool has_clock;
    double last_clock_sec;
    uint64_t logical_frame_token;
    uint64_t frame_count;
    uint64_t last_reactive_epoch;
};

#ifndef GPUI_WEB_BUILD
agent_state_t *gpui_agent_storage(gpui_window_t *win) { return &win->agents; }
const agent_state_t *gpui_agent_read_storage(const gpui_window_t *win) { return &win->agents; }
#endif

gpui_app_t *gpui_app_create(const gpui_app_config_t *config) {
    gpui_app_config_t cfg = (config != nullptr) ? *config : gpui_app_config_default();
    gpui_allocator_t alloc = (cfg.allocator.alloc != nullptr) ? cfg.allocator : gpui_allocator_system();
    if (cfg.max_entities == 0U) { cfg.max_entities = 65536U; }
    if (cfg.max_layout_nodes == 0U) { cfg.max_layout_nodes = 131072U; }
    if (cfg.frame_arena_reserve_bytes == 0U) { cfg.frame_arena_reserve_bytes = 16U * 1024U * 1024U; }

    gpui_app_t *app = (gpui_app_t *)alloc.alloc(alloc.ctx, sizeof(gpui_app_t), alignof(gpui_app_t));
    if (app == nullptr) {
        return nullptr;
    }
    memset(app, 0, sizeof(*app));
    app->config = cfg;
    app->allocator = alloc;
    app->entities = gpui_entity_store_create(cfg.max_entities, alloc);
    app->reactive = gpui_reactive_create(cfg.max_entities, alloc);
    app->scheduler = gpui_scheduler_create(cfg.worker_threads > 0U ? cfg.worker_threads : 2U, 1024U, alloc);
    app->interner = gpui_interner_create(1024U, alloc);
    if (app->entities == nullptr || app->reactive == nullptr || app->scheduler == nullptr || app->interner == nullptr) {
        gpui_app_destroy(app);
        return nullptr;
    }
    return app;
}

void gpui_app_destroy(gpui_app_t *app) {
    if (app == nullptr) {
        return;
    }
    /* Detach any surviving windows so later gpui_window_destroy cannot UAF app */
    for (uint32_t i = 0U; i < app->window_count; ++i) {
        if (app->windows[i] != nullptr) {
            app->windows[i]->app = nullptr;
        }
    }
    gpui_allocator_t a = app->allocator;
    if (app->scheduler != nullptr) { gpui_scheduler_destroy(app->scheduler); }
    if (app->reactive != nullptr) { gpui_reactive_destroy(app->reactive); }
    if (app->entities != nullptr) { gpui_entity_store_destroy(app->entities); }
    if (app->interner != nullptr) { gpui_interner_destroy(app->interner); }
    a.free(a.ctx, app, sizeof(gpui_app_t));
}

gpui_entity_store_t *gpui_app_entities(gpui_app_t *app) { return app != nullptr ? app->entities : nullptr; }
gpui_reactive_graph_t *gpui_app_reactive(gpui_app_t *app) { return app != nullptr ? app->reactive : nullptr; }
gpui_scheduler_t *gpui_app_scheduler(gpui_app_t *app) { return app != nullptr ? app->scheduler : nullptr; }
gpui_interner_t *gpui_app_interner(gpui_app_t *app) { return app != nullptr ? app->interner : nullptr; }

gpui_window_t *gpui_window_create(gpui_app_t *app, const gpui_window_desc_t *desc) {
    if (app == nullptr || desc == nullptr || app->window_count >= GPUI_MAX_WINDOWS) {
        return nullptr;
    }
    gpui_allocator_t a = app->allocator;
    gpui_window_t *w = (gpui_window_t *)a.alloc(a.ctx, sizeof(gpui_window_t), alignof(gpui_window_t));
    if (w == nullptr) {
        return nullptr;
    }
    memset(w, 0, sizeof(*w));
    w->app = app;
    w->allocator = a;
    w->width = desc->width > 0U ? desc->width : 800U;
    w->height = desc->height > 0U ? desc->height : 600U;
    w->scale_factor = (desc->scale_factor > 0.0f) ? desc->scale_factor : 1.0f;
    w->dirty = true;
    w->last_reactive_epoch = gpui_reactive_epoch(app->reactive);

    /* Scale scene primitive capacities safely to fit within frame_arena_reserve_bytes */
    size_t reserve = app->config.frame_arena_reserve_bytes;
    uint32_t cap_fit = (uint32_t)((reserve / 2U) / 160U);
    if (cap_fit < 256U) { cap_fit = 256U; }
    if (cap_fit > 65536U) { cap_fit = 65536U; }
    w->scene_max_quads = cap_fit;
    w->scene_max_sprites = cap_fit;

    switch (desc->platform) {
        case GPUI_PLATFORM_WEB:
            w->platform = gpui_platform_web();
            break;
        case GPUI_PLATFORM_LINUX_WAYLAND:
            w->platform = gpui_platform_wayland_available() ? gpui_platform_wayland() : gpui_platform_headless();
            break;
        case GPUI_PLATFORM_LINUX_X11:
            /* create_window already detects an unavailable display and falls
               back below. Avoid connecting twice for an explicit X11 request. */
            w->platform = gpui_platform_x11();
            break;
        case GPUI_PLATFORM_WIN32:
            w->platform = gpui_platform_win32_available() ? gpui_platform_win32() : gpui_platform_headless();
            break;
        case GPUI_PLATFORM_MACOS:
            w->platform = gpui_platform_macos_available() ? gpui_platform_macos() : gpui_platform_headless();
            break;
        case GPUI_PLATFORM_ANDROID:
            w->platform = gpui_platform_android_available() ? gpui_platform_android() : gpui_platform_headless();
            break;
        case GPUI_PLATFORM_IOS:
            w->platform = gpui_platform_ios_available() ? gpui_platform_ios() : gpui_platform_headless();
            break;
        case GPUI_PLATFORM_AUTO:
            if (gpui_platform_wayland_available()) { w->platform = gpui_platform_wayland(); }
            else if (gpui_platform_x11_available()) { w->platform = gpui_platform_x11(); }
            else if (gpui_platform_win32_available()) { w->platform = gpui_platform_win32(); }
            else if (gpui_platform_macos_available()) { w->platform = gpui_platform_macos(); }
            else if (gpui_platform_android_available()) { w->platform = gpui_platform_android(); }
            else if (gpui_platform_ios_available()) { w->platform = gpui_platform_ios(); }
            else { w->platform = gpui_platform_headless(); }
            break;
        case GPUI_PLATFORM_HEADLESS:
        default:
            w->platform = gpui_platform_headless();
            break;
    }

    if (w->platform->create_window(desc, a, &w->plat_win) != GPUI_OK) {
        w->platform = gpui_platform_headless();
        if (w->platform->create_window(desc, a, &w->plat_win) != GPUI_OK) {
            gpui_window_destroy(w);
            return nullptr;
        }
    }

    if (gpui_frame_arena_init(&w->frame_arena, reserve, reserve < 512U * 1024U ? reserve : 512U * 1024U) != GPUI_OK) {
        gpui_window_destroy(w);
        return nullptr;
    }
    w->layout = gpui_layout_create(app->config.max_layout_nodes, a);
    w->text = gpui_text_engine_create(1024U, 1024U, a);
    if (w->text != nullptr) {
        (void)gpui_text_load_font(w->text, nullptr, 14.0f);
    }
    w->renderer = gpui_renderer_create(app->config.preferred_backend, w->width, w->height, a);
    w->events = gpui_event_queue_create(512U, a);
    w->keymap = gpui_keymap_create(128U, a);

    if (w->layout == nullptr || w->text == nullptr || w->renderer == nullptr ||
        w->events == nullptr || w->keymap == nullptr) {
        gpui_window_destroy(w);
        return nullptr;
    }
#ifndef GPUI_WEB_BUILD
    w->agents.allocator = a;
    if (gpui_window_agent_reserve(w, 32) != GPUI_OK) {
        gpui_window_destroy(w);
        return nullptr;
    }
#endif
    if (app->window_count < GPUI_MAX_WINDOWS) {
        app->windows[app->window_count++] = w;
    }
    return w;
}

void gpui_window_destroy(gpui_window_t *win) {
    if (win == nullptr) {
        return;
    }
    if (win->app != nullptr) {
        gpui_app_t *app = win->app;
        for (uint32_t i = 0U; i < app->window_count; ++i) {
            if (app->windows[i] == win) {
                app->windows[i] = app->windows[--app->window_count];
                break;
            }
        }
    }
    gpui_allocator_t a = win->allocator;
#ifndef GPUI_WEB_BUILD
    gpui_agent_destroy(&win->agents);
#endif
    if (win->keymap != nullptr) { gpui_keymap_destroy(win->keymap); }
    if (win->events != nullptr) { gpui_event_queue_destroy(win->events); }
    if (win->renderer != nullptr) { gpui_renderer_destroy(win->renderer); }
    if (win->text != nullptr) { gpui_text_engine_destroy(win->text); }
    if (win->layout != nullptr) { gpui_layout_destroy(win->layout); }
    gpui_frame_arena_destroy(&win->frame_arena);
    if (win->plat_win != nullptr && win->platform != nullptr) {
        win->platform->destroy_window(win->plat_win);
    }
    a.free(a.ctx, win, sizeof(gpui_window_t));
}

void gpui_window_set_event_handler(gpui_window_t *win, gpui_event_handler_fn handler, void *ctx) {
    if (!win) return;
#if GPUI_HAS_X11
    if (win->platform->kind == GPUI_PLATFORM_LINUX_X11) {
        extern void gpui_x11_set_close_handler(gpui_platform_window_t *, bool);
        gpui_x11_set_close_handler(win->plat_win, handler != nullptr);
    }
#endif
    win->event_handler = handler;
    win->event_ctx = ctx;
}

void gpui_window_set_render_cb(gpui_window_t *win, gpui_render_callback_fn cb, void *user_ctx) {
    if (win != nullptr) {
        win->render_cb = cb;
        win->render_ctx = user_ctx;
        win->dirty = true;
    }
}

void gpui_window_set_animation_cb(gpui_window_t *win, gpui_anim_step_fn cb, void *user_ctx) {
    if (win != nullptr) {
        win->anim_cb = cb;
        win->anim_ctx = user_ctx;
    }
}

void gpui_window_invalidate(gpui_window_t *win) {
    if (win != nullptr) {
        win->dirty = true;
    }
}

bool gpui_window_is_dirty(const gpui_window_t *win) {
    return win != nullptr && win->dirty;
}

gpui_status_t gpui_window_resize(gpui_window_t *win, uint32_t width, uint32_t height, float scale_factor) {
    if (win == nullptr || width == 0U || height == 0U || scale_factor <= 0.0f) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_status_t st = gpui_renderer_resize(win->renderer, width, height);
    if (st != GPUI_OK) {
        return st;
    }
    win->width = width;
    win->height = height;
    win->scale_factor = scale_factor;
    win->dirty = true;
    return GPUI_OK;
}

gpui_status_t gpui_window_inject_event(gpui_window_t *win, const gpui_event_t *ev) {
    if (win == nullptr || ev == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    return gpui_event_push(win->events, ev);
}

static gpui_status_t window_step_impl(
    gpui_window_t *win,
    bool paint,
    bool has_timestamp,
    double now_sec,
    uint32_t clear_rgba,
    bool *out_rendered,
    bool *out_needs_next_frame) {
    if (win == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (out_rendered != nullptr) { *out_rendered = false; }
    if (out_needs_next_frame != nullptr) { *out_needs_next_frame = false; }

#if GPUI_HAS_WAYLAND || GPUI_HAS_WIN32
    gpui_status_t poll_status = win->platform->poll_events(win->plat_win, win->events, 0U);
    if (poll_status == GPUI_ERR_IO &&
        (win->platform->kind == GPUI_PLATFORM_LINUX_WAYLAND || win->platform->kind == GPUI_PLATFORM_WIN32))
        return poll_status;
#else
    (void)win->platform->poll_events(win->plat_win, win->events, 0U);
#endif

    gpui_event_t ev;
    while (gpui_event_pop(win->events, &ev)) {
        const bool handled = win->event_handler && win->event_handler(win, &ev, win->event_ctx);
        if (ev.kind == GPUI_EVENT_WINDOW_RESIZE && ev.width > 0U && ev.height > 0U) {
            (void)gpui_window_resize(win, ev.width, ev.height, win->scale_factor);
        } else if (ev.kind == GPUI_EVENT_APP_SUSPEND) {
            win->suspended = true;
        } else if (ev.kind == GPUI_EVENT_APP_RESUME) {
            win->suspended = false;
            win->has_clock = false; /* Rebase monotonic clock on resume: zero accidental animation jump */
            win->dirty = true;
        } else if (ev.kind == GPUI_EVENT_SURFACE_LOST) {
            win->surface_lost = true;
        } else if (ev.kind == GPUI_EVENT_SURFACE_RECREATED) {
            win->surface_lost = false;
            win->dirty = true;
        } else if (ev.kind == GPUI_EVENT_KEY_DOWN) {
            if (!handled) (void)gpui_keymap_dispatch(win->keymap, ev.key_code, ev.modifiers);
            win->dirty = true;
        } else {
            win->dirty = true;
        }
    }

    /* Stop display and animation work while backgrounded/suspended */
    if (win->suspended) {
        return GPUI_OK;
    }

    /* Advance optional animation provider using one monotonic clock BEFORE reactive flush & idle skip */
    bool needs_next = false;
    if (win->anim_cb != nullptr && has_timestamp) {
        double dt_sec = 0.0;
        if (!GPUI_ISFINITE(now_sec)) {
            now_sec = win->has_clock ? win->last_clock_sec : 0.0;
        }
        if (win->has_clock) {
            if (now_sec > win->last_clock_sec) {
                dt_sec = now_sec - win->last_clock_sec;
                /* Explicit tab-resume clamp so hidden-tab gaps do not explode springs */
                if (dt_sec > 0.25) { dt_sec = 0.25; }
                win->last_clock_sec = now_sec;
            }
            /* Backward timestamps keep last_clock_sec unchanged and use dt_sec = 0.0 */
        } else {
            win->has_clock = true;
            win->last_clock_sec = now_sec;
        }
        win->logical_frame_token += 1U;
        bool anim_changed = false;
        win->anim_cb(dt_sec, win->logical_frame_token, win->anim_ctx, &anim_changed, &needs_next);
        if (anim_changed) {
            win->dirty = true;
        }
    }

    if (win->app != nullptr && win->app->reactive != nullptr) {
        (void)gpui_reactive_flush(win->app->reactive);
        uint64_t ep = gpui_reactive_epoch(win->app->reactive);
        if (ep != win->last_reactive_epoch) {
            win->last_reactive_epoch = ep;
            win->dirty = true;
        }
    }

    if (out_needs_next_frame != nullptr) {
        *out_needs_next_frame = needs_next;
    }

    /* Idle skip or suspended surface: zero unnecessary rendering when clean or surface lost */
    if (!paint || !win->dirty || win->surface_lost) {
        return GPUI_OK;
    }

    gpui_frame_arena_flip(&win->frame_arena);
    gpui_arena_t *fa = gpui_frame_arena_current(&win->frame_arena);
    gpui_status_t st = gpui_scene_begin(
        &win->scene, fa, (float)win->width, (float)win->height,
        win->scene_max_quads, win->scene_max_sprites);
    if (st != GPUI_OK) {
        return st;
    }

#ifndef GPUI_WEB_BUILD
    gpui_agent_begin(&win->agents);
#endif
    if (win->render_cb != nullptr) {
        win->render_cb(win, win->render_ctx);
    }

#ifndef GPUI_WEB_BUILD
    win->agents.collecting = false;
    win->agents.has_click = false;
#endif
    gpui_scene_finish(&win->scene);

    uint32_t aw = 0U, ah = 0U;
    const uint8_t *atlas = gpui_text_atlas_pixels(win->text, &aw, &ah);
    st = gpui_renderer_render(win->renderer, &win->scene, clear_rgba, atlas, aw, ah);
    if (st != GPUI_OK) {
        return st;
    }

    uint32_t fbw = 0U, fbh = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(win->renderer, &fbw, &fbh);
    st = win->platform->present_rgba8(win->plat_win, fb, fbw, fbh);
    if (st == GPUI_ERR_CAPACITY_EXCEEDED) {
        if (out_needs_next_frame != nullptr) *out_needs_next_frame = true;
        return GPUI_OK; /* Keep dirty until a presentation buffer is released. */
    }
    if (st != GPUI_OK) return st;

    win->dirty = false;
#ifndef GPUI_WEB_BUILD
    gpui_agent_commit(&win->agents);
    /* A snap close can change layers after drawing the dialog. Schedule
     * one fresh frame even when no animation remains to wake the host. */
    if (win->agents.modal_changed && gpui_agent_covered(&win->agents)) {
        win->dirty = true;
        if (out_needs_next_frame) *out_needs_next_frame = true;
    }
#endif
    win->frame_count += 1U;
    if (out_rendered != nullptr) {
        *out_rendered = true;
    }
    return GPUI_OK;
}

#ifdef GPUI_WEB_BUILD
gpui_status_t gpui_window_prime_web(gpui_window_t *win) {
    return window_step_impl(win, false, true, 0.0, 0U, nullptr, nullptr);
}
#endif

gpui_status_t gpui_window_step_frame(gpui_window_t *win, uint32_t clear_rgba, bool *out_rendered) {
    return window_step_impl(win, true, false, 0.0, clear_rgba, out_rendered, nullptr);
}

gpui_status_t gpui_window_step_frame_timed(
    gpui_window_t *win,
    double now_sec,
    uint32_t clear_rgba,
    bool *out_rendered,
    bool *out_needs_next_frame) {
    return window_step_impl(win, true, true, now_sec, clear_rgba, out_rendered, out_needs_next_frame);
}

gpui_arena_t *gpui_window_frame_arena(gpui_window_t *win) { return win != nullptr ? gpui_frame_arena_current(&win->frame_arena) : nullptr; }
gpui_layout_engine_t *gpui_window_layout(gpui_window_t *win) { return win != nullptr ? win->layout : nullptr; }
gpui_text_engine_t *gpui_window_text(gpui_window_t *win) { return win != nullptr ? win->text : nullptr; }
gpui_scene_t *gpui_window_scene(gpui_window_t *win) { return win != nullptr ? &win->scene : nullptr; }
gpui_renderer_t *gpui_window_renderer(gpui_window_t *win) { return win != nullptr ? win->renderer : nullptr; }
gpui_keymap_t *gpui_window_keymap(gpui_window_t *win) { return win != nullptr ? win->keymap : nullptr; }
gpui_platform_kind_t gpui_window_platform_kind(const gpui_window_t *win) {
    return win ? win->platform->kind : GPUI_PLATFORM_AUTO;
}
gpui_platform_window_t *gpui_window_platform_window(gpui_window_t *win) { return win != nullptr ? win->plat_win : nullptr; }
gpui_focus_id_t gpui_window_focused_id(const gpui_window_t *win) { return win != nullptr ? win->focused_id : GPUI_FOCUS_NONE; }
#ifndef GPUI_WEB_BUILD
void gpui_agent_clear_decoration(gpui_window_t *win) {
    /* A later widget can take focus after the previous one emitted its node
     * and outline. Correct only the frame in progress, without replaying paint. */
    agent_state_t *s = &win->agents;
    if (s->collecting && win->focused_id) {
        agent_bank_t *bank = &s->banks[1U - s->current];
        if (s->focus_node < bank->index.count) bank->nodes[s->focus_node].focused = false;
        s->focus_node = UINT32_MAX;
        if (s->focus_quad < win->scene.quad_count) {
            gpui_quad_t *quad = &win->scene.quads[s->focus_quad];
            quad->bg_rgba = s->unfocused_bg;
            quad->border_rgba = s->unfocused_border;
            quad->border_width = s->unfocused_width;
        }
        if (s->caret_quad < win->scene.quad_count)
            win->scene.quads[s->caret_quad].bg_rgba = 0;
        s->focus_quad = s->caret_quad = UINT32_MAX;
    }
}
#endif

void gpui_window_set_focus(gpui_window_t *win, gpui_focus_id_t id) {
    if (!win) return;
#ifndef GPUI_WEB_BUILD
    agent_state_t *s = &win->agents;
    const uint64_t modal = s->modal_declared ? s->modal :
        (s->collecting ? s->painted_modal : s->published_modal);
    const bool overlay = s->modal_declared ? modal != 0 :
        (s->collecting ? s->painted_overlay : s->published_overlay);
    if (win->focused_id != id || modal != s->focus_modal || overlay != s->focus_overlay)
        gpui_agent_clear_decoration(win);
    s->focus_modal = modal;
    s->focus_overlay = overlay;
#endif
    win->focused_id = id;
    win->dirty = true;
}
uint64_t gpui_window_frame_count(const gpui_window_t *win) { return win != nullptr ? win->frame_count : 0U; }

void gpui_window_get_size(const gpui_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) {
        return;
    }
    if (out_w != nullptr) { *out_w = win->width; }
    if (out_h != nullptr) { *out_h = win->height; }
    if (out_scale != nullptr) { *out_scale = win->scale_factor; }
}

gpui_status_t gpui_window_paint_text(
    gpui_window_t *win,
    float x,
    float y,
    const char *utf8,
    size_t len,
    float font_size_px,
    uint32_t color_rgba) {
    if (win == nullptr || utf8 == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    const gpui_shaped_run_t *run = nullptr;
    gpui_status_t st = gpui_text_shape(win->text, utf8, len, font_size_px, &run);
    if (st != GPUI_OK) {
        return st;
    }
    float pen_x = x;
    float baseline_y = y + run->ascender;
    for (uint32_t i = 0U; i < run->glyph_count; ++i) {
        const gpui_shaped_glyph_t *g = &run->glyphs[i];
        if (g->atlas_entry.width > 0U && g->atlas_entry.height > 0U) {
            gpui_mono_sprite_t sp = {
                .bounds = {
                    .x = pen_x + g->x_offset + (float)g->atlas_entry.bearing_x,
                    .y = baseline_y - g->y_offset - (float)g->atlas_entry.bearing_y,
                    .w = (float)g->atlas_entry.width,
                    .h = (float)g->atlas_entry.height,
                },
                .atlas_x = g->atlas_entry.atlas_x,
                .atlas_y = g->atlas_entry.atlas_y,
                .atlas_w = g->atlas_entry.width,
                .atlas_h = g->atlas_entry.height,
                .color_rgba = color_rgba,
            };
            (void)gpui_scene_push_mono_sprite(&win->scene, &sp);
        }
        pen_x += g->x_advance;
    }
    return GPUI_OK;
}
