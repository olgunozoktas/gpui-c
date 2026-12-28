#include "gpui/app.h"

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

    gpui_render_callback_fn render_cb;
    void *render_ctx;
    gpui_focus_id_t focused_id;

    uint32_t width;
    uint32_t height;
    uint32_t scene_max_quads;
    uint32_t scene_max_sprites;
    float scale_factor;
    bool dirty;
    uint64_t frame_count;
    uint64_t last_reactive_epoch;
};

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

    w->platform = (desc->platform == GPUI_PLATFORM_LINUX_X11 && gpui_platform_x11_available())
                      ? gpui_platform_x11()
                      : gpui_platform_headless();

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

void gpui_window_set_render_cb(gpui_window_t *win, gpui_render_callback_fn cb, void *user_ctx) {
    if (win != nullptr) {
        win->render_cb = cb;
        win->render_ctx = user_ctx;
        win->dirty = true;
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

gpui_status_t gpui_window_step_frame(gpui_window_t *win, uint32_t clear_rgba, bool *out_rendered) {
    if (win == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (out_rendered != nullptr) {
        *out_rendered = false;
    }

    (void)win->platform->poll_events(win->plat_win, win->events, 0U);

    gpui_event_t ev;
    while (gpui_event_pop(win->events, &ev)) {
        if (ev.kind == GPUI_EVENT_WINDOW_RESIZE && ev.width > 0U && ev.height > 0U) {
            (void)gpui_window_resize(win, ev.width, ev.height, win->scale_factor);
        } else if (ev.kind == GPUI_EVENT_KEY_DOWN) {
            (void)gpui_keymap_dispatch(win->keymap, ev.key_code, ev.modifiers);
            win->dirty = true;
        } else {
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

    /* Idle skip: zero unnecessary frame rendering when nothing changed */
    if (!win->dirty) {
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

    if (win->render_cb != nullptr) {
        win->render_cb(win, win->render_ctx);
    }

    gpui_scene_finish(&win->scene);

    uint32_t aw = 0U, ah = 0U;
    const uint8_t *atlas = gpui_text_atlas_pixels(win->text, &aw, &ah);
    st = gpui_renderer_render(win->renderer, &win->scene, clear_rgba, atlas, aw, ah);
    if (st != GPUI_OK) {
        return st;
    }

    uint32_t fbw = 0U, fbh = 0U;
    const uint32_t *fb = gpui_renderer_framebuffer(win->renderer, &fbw, &fbh);
    (void)win->platform->present_rgba8(win->plat_win, fb, fbw, fbh);

    win->dirty = false;
    win->frame_count += 1U;
    if (out_rendered != nullptr) {
        *out_rendered = true;
    }
    return GPUI_OK;
}

gpui_arena_t *gpui_window_frame_arena(gpui_window_t *win) { return win != nullptr ? gpui_frame_arena_current(&win->frame_arena) : nullptr; }
gpui_layout_engine_t *gpui_window_layout(gpui_window_t *win) { return win != nullptr ? win->layout : nullptr; }
gpui_text_engine_t *gpui_window_text(gpui_window_t *win) { return win != nullptr ? win->text : nullptr; }
gpui_scene_t *gpui_window_scene(gpui_window_t *win) { return win != nullptr ? &win->scene : nullptr; }
gpui_renderer_t *gpui_window_renderer(gpui_window_t *win) { return win != nullptr ? win->renderer : nullptr; }
gpui_keymap_t *gpui_window_keymap(gpui_window_t *win) { return win != nullptr ? win->keymap : nullptr; }
gpui_focus_id_t gpui_window_focused_id(const gpui_window_t *win) { return win != nullptr ? win->focused_id : GPUI_FOCUS_NONE; }
void gpui_window_set_focus(gpui_window_t *win, gpui_focus_id_t id) { if (win != nullptr) { win->focused_id = id; win->dirty = true; } }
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
