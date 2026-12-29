#include "gpui/kit.h"
#ifndef GPUI_WEB_BUILD
#include "../app/agent_internal.h"
#endif

#include <math.h>
#include <stdio.h>
#include <string.h>

static bool pt_in_rect(float px, float py, gpui_rect_f_t r) {
    return px >= r.x && px < (r.x + r.w) && py >= r.y && py < (r.y + r.h);
}

#ifdef GPUI_WEB_BUILD
#define widget_focused(ctx, id) (gpui_window_focused_id((ctx)->win) == (id))
#define pointer_over(ctx, r) pt_in_rect((ctx)->pointer_x, (ctx)->pointer_y, (r))
#else
static bool widget_focused(const gpui_widget_ctx_t *ctx, uint64_t id) {
    if (gpui_window_focused_id(ctx->win) != id) return false;
    const agent_state_t *s = gpui_agent_read_storage(ctx->win);
    return !gpui_agent_covered(s) && s->focus_modal == s->painted_modal &&
           s->focus_overlay == s->painted_overlay;
}

static bool pointer_over(const gpui_widget_ctx_t *ctx, gpui_rect_f_t r) {
    return !gpui_agent_covered(gpui_agent_read_storage(ctx->win)) &&
           pt_in_rect(ctx->pointer_x, ctx->pointer_y, r);
}
#endif

/* Center visible ink, including bearings, accents and descenders. Match the
 * sprite renderer's pixel rounding before choosing the run's origin. */
static void paint_label(gpui_widget_ctx_t *ctx, gpui_rect_f_t box, const char *text,
                        float size, uint32_t color, bool center) {
    if (!text || !*text || box.w <= 0.0f || box.h <= 0.0f) return;
    size_t len = strlen(text);
    const gpui_shaped_run_t *run = nullptr;
    if (gpui_text_shape(gpui_window_text(ctx->win), text, len, size, &run) != GPUI_OK) return;
    float left = INFINITY, top = INFINITY, right = -INFINITY, bottom = -INFINITY;
    float pen = 0.0f;
    for (uint32_t i = 0; i < run->glyph_count; ++i) {
        const gpui_shaped_glyph_t *g = &run->glyphs[i];
        const gpui_glyph_metrics_t *m = &g->atlas_entry;
        if (m->width && m->height) {
            float x = floorf(pen + g->x_offset + (float)m->bearing_x + 0.5f);
            float y = floorf(-g->y_offset - (float)m->bearing_y + 0.5f);
            left = fminf(left, x);
            top = fminf(top, y);
            right = fmaxf(right, x + (float)m->width);
            bottom = fmaxf(bottom, y + (float)m->height);
        }
        pen += g->x_advance;
    }
    if (left >= right) return;
    float x = box.x - left;
    if (center) x += (box.w - (right - left)) * 0.5f;
    float baseline = box.y + (box.h - top - bottom) * 0.5f;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    if (scene->clip_depth == 0 || gpui_scene_push_clip(scene, box) != GPUI_OK) return;
    (void)gpui_window_paint_text(ctx->win, floorf(x + 0.5f), floorf(baseline + 0.5f) - run->ascender,
                                 text, len, size, color);
    gpui_scene_pop_clip(scene);
}

static gpui_rect_f_t label_area(gpui_rect_f_t bounds, float indent, float end) {
    bounds.x += indent;
    bounds.w -= indent + end;
    return bounds;
}

#ifndef GPUI_WEB_BUILD
static void push_focus_quad(gpui_widget_ctx_t *ctx, const gpui_quad_t *quad,
                            uint32_t bg, uint32_t border, float width) {
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    const uint32_t before = scene->quad_count;
    (void)gpui_scene_push_quad(scene, quad);
    /* Clipped quads also return OK but do not occupy a slot. */
    if (scene->quad_count > before) {
        agent_state_t *s = gpui_agent_storage(ctx->win);
        s->focus_quad = before;
        s->unfocused_bg = bg;
        s->unfocused_border = border;
        s->unfocused_width = width;
    }
}
#endif

static void focus_outline(gpui_widget_ctx_t *ctx, uint64_t id, gpui_rect_f_t box, float radius) {
    if (id == 0 || !widget_focused(ctx, id)) return;
    gpui_quad_t ring = {
        .bounds = {box.x - 3, box.y - 3, box.w + 6, box.h + 6},
        .corner_radius = radius + 3,
        .border_width = 2,
        .border_rgba = ctx->theme->border_focus,
    };
#ifdef GPUI_WEB_BUILD
    (void)gpui_scene_push_quad(gpui_window_scene(ctx->win), &ring);
#else
    push_focus_quad(ctx, &ring, 0, 0, 0);
#endif
}

/* Small diagonal strokes also work with the built-in ASCII fallback font. */
static void stroke_point(gpui_scene_t *scene, float x, float y, uint32_t color) {
    gpui_quad_t dot = {
        .bounds = {x - 1.25f, y - 1.25f, 2.5f, 2.5f},
        .corner_radius = 1.25f, .bg_rgba = color
    };
    (void)gpui_scene_push_quad(scene, &dot);
}

static uint32_t accent_state(uint32_t color, bool hovered, bool down) {
    if (!hovered) return color;
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        uint32_t channel = (color >> shift) & 255U;
        channel = down ? channel * 4U / 5U : (channel * 15U + 255U) / 16U;
        rgb |= channel << shift;
    }
    return rgb | (color & 0xFF000000U);
}

#ifndef GPUI_WEB_BUILD
enum {
    BUTTON_ACTIONS = GPUI_AGENT_FOCUS | GPUI_AGENT_CLICK,
    TOGGLE_ACTIONS = BUTTON_ACTIONS | GPUI_AGENT_SET_CHECKED,
    ACCORDION_ACTIONS = BUTTON_ACTIONS | GPUI_AGENT_SET_EXPANDED,
    SLIDER_ACTIONS = GPUI_AGENT_FOCUS | GPUI_AGENT_SET_VALUE,
    TAB_ACTIONS = BUTTON_ACTIONS | GPUI_AGENT_SELECT_TAB
};

/* Revalidate against the current widget before applying an action. A focus
 * request must never invoke the control's activation callback. */
static bool activate(gpui_window_t *win, uint64_t id, gpui_a11y_role_t role, uint32_t actions, bool current) {
    agent_state_t *s = gpui_agent_storage(win);
    if (!s || !s->has_click || s->pending_click != id || !s->collecting) return false;
    /* The background and the dialog can use the same local control ID.
     * Leave the request intact until paint reaches the presented overlay. */
    if (gpui_agent_covered(s) || s->painted_modal != s->published_modal ||
        s->painted_overlay != s->published_overlay) return false;
    s->has_click = false;
    const gpui_a11y_node_t *old = gpui_window_agent_find(win, id);
    if (!old || old->role != role || gpui_agent_node_actions(s, old) != actions) return false;
    gpui_window_set_focus(win, id);
    if (s->pending_action == GPUI_AGENT_FOCUS) return false;
    if (s->pending_action == GPUI_AGENT_SET_CHECKED || s->pending_action == GPUI_AGENT_SET_EXPANDED)
        return current != (s->pending_value != 0);
    return true;
}
#else
enum { BUTTON_ACTIONS = 0, TOGGLE_ACTIONS = 0, ACCORDION_ACTIONS = 0, SLIDER_ACTIONS = 0, TAB_ACTIONS = 0 };
#endif

static void emit_a11y(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_a11y_role_t role,
    gpui_rect_f_t bounds,
    const char *label,
    bool disabled,
    bool checked,
    bool expanded,
    float value_num,
    uint32_t actions) {
    if (ctx == nullptr || ctx->win == nullptr) return;
#ifdef GPUI_WEB_BUILD
    (void)actions;
    if (!ctx->a11y) return;
#else
    agent_state_t *s = gpui_agent_storage(ctx->win);
    if (gpui_agent_covered(s)) return;
#endif
    gpui_a11y_node_t n = {
        .id = id,
        .parent_id = 0U,
        .role = role,
        .focused = widget_focused(ctx, id),
        .disabled = disabled,
        .checked = checked,
        .expanded = expanded,
        .value_num = value_num,
        .bounds = bounds,
    };
    if (label != nullptr) {
        snprintf(n.label, sizeof(n.label), "%s", label);
    }
#ifndef GPUI_WEB_BUILD
    if (disabled || !id) n.focused = false;
    if (n.focused && ctx->a11y) {
        /* A caller-owned mirror may move between pushes. Never retain its address. */
        if (s->mirror_slot < ctx->a11y->count && ctx->a11y->nodes[s->mirror_slot].id == s->mirror_id)
            ctx->a11y->nodes[s->mirror_slot].focused = false;
        s->mirror_slot = ctx->a11y->count;
        s->mirror_id = id;
    }
#endif
    if (ctx->a11y) (void)gpui_a11y_push(ctx->a11y, &n);
#ifndef GPUI_WEB_BUILD
    if (gpui_window_agent_emit(ctx->win, &n) == GPUI_OK) {
        agent_bank_t *bank = &s->banks[1U - s->current];
        bank->has_widgets = true;
        if (n.focused) s->focus_node = bank->index.count - 1U;
        if (actions && !disabled && id) bank->actions[bank->index.count - 1U] = actions;
    }
#endif
}

void gpui_kit_field(gpui_widget_ctx_t *ctx, uint64_t id, gpui_rect_f_t bounds,
                    const char *label, const char *display, const char *placeholder, bool invalid) {
    if (!ctx || !ctx->win || !ctx->theme || !label || !id) return;
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
#ifndef GPUI_WEB_BUILD
    (void)activate(ctx->win, id, GPUI_A11Y_TEXT_INPUT, BUTTON_ACTIONS, false);
#endif
    if (ctx->pointer_just_clicked && pointer_over(ctx, bounds)) gpui_window_set_focus(ctx->win, id);
    gpui_quad_t q = {
        .bounds = bounds, .bg_rgba = th->bg_canvas, .border_width = 1,
        .border_rgba = invalid ? th->accent_danger : th->border_subtle, .corner_radius = th->radius_md
    };
    (void)gpui_scene_push_quad(scene, &q);
    focus_outline(ctx, id, bounds, th->radius_md);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    const bool filled = display && *display;
    gpui_rect_f_t inner = label_area(bounds, th->font_size_sm, th->font_size_sm);
    const char *text = filled ? display : placeholder;
    float width = 0, height = 0;
    if (filled) {
        (void)gpui_text_measure(gpui_window_text(ctx->win), text, strlen(text),
                                th->font_size_md, &width, &height);
    }
    if (inner.w > 0 && gpui_scene_push_clip(scene, inner) == GPUI_OK) {
        float offset = fmaxf(0, width + 3 - inner.w);
        gpui_rect_f_t run = {inner.x - offset, inner.y, inner.w + offset, inner.h};
        if (!filled && widget_focused(ctx, id)) run = label_area(run, 4, 0);
        paint_label(ctx, run, text, th->font_size_md, filled ? th->text_primary : th->text_muted, false);
        if (widget_focused(ctx, id)) {
            gpui_quad_t caret = {
                .bounds = {inner.x - offset + width + 1, inner.y + (inner.h - th->font_size_lg) / 2,
                           1, th->font_size_lg}, .bg_rgba = th->text_primary
            };
#ifndef GPUI_WEB_BUILD
            const uint32_t slot = scene->quad_count;
#endif
            (void)gpui_scene_push_quad(scene, &caret);
#ifndef GPUI_WEB_BUILD
            if (scene->quad_count > slot) gpui_agent_storage(ctx->win)->caret_quad = slot;
#endif
        }
        gpui_scene_pop_clip(scene);
    }
    emit_a11y(ctx, id, GPUI_A11Y_TEXT_INPUT, bounds, label, false, false, false, 0, BUTTON_ACTIONS);
}

bool gpui_kit_button(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *label,
    gpui_button_variant_t variant,
    bool disabled) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    bool hovered = !disabled && pointer_over(ctx, bounds);
    bool clicked = hovered && ctx->pointer_just_clicked;
#ifndef GPUI_WEB_BUILD
    if (!disabled && activate(ctx->win, id, GPUI_A11Y_BUTTON, BUTTON_ACTIONS, false)) clicked = true;
#endif
    if (clicked) {
        gpui_window_set_focus(ctx->win, id);
    }
    uint32_t bg = th->bg_surface;
    uint32_t fg = th->text_primary;
    uint32_t border = th->border_subtle;
    if (disabled) {
        bg = th->bg_elevated;
        fg = th->text_muted;
    } else if (variant == GPUI_BTN_PRIMARY || variant == GPUI_BTN_DANGER) {
        bg = accent_state(variant == GPUI_BTN_PRIMARY ? th->accent_primary : th->accent_danger,
                          hovered, ctx->pointer_down);
        fg = th->accent_primary_fg;
        border = 0;
    } else {
        if (variant == GPUI_BTN_GHOST) {
            bg = border = 0;
            fg = hovered ? th->text_primary : th->text_secondary;
        }
        if (hovered) bg = ctx->pointer_down ? th->bg_active : th->bg_hover;
    }

    gpui_quad_t q = {
        .bounds = bounds,
        .bg_rgba = bg,
        .border_rgba = border,
        .corner_radius = th->radius_md,
        .border_width = border ? 1.0f : 0.0f,
    };
    (void)gpui_scene_push_quad(scene, &q);
    if (!disabled) focus_outline(ctx, id, bounds, th->radius_md);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    paint_label(ctx, bounds, label, th->font_size_md, fg, true);

    emit_a11y(ctx, id, GPUI_A11Y_BUTTON, bounds, label, disabled, false, false, 0.0f, BUTTON_ACTIONS);
    return clicked;
}

bool gpui_kit_checkbox(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *label,
    bool *checked) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || checked == nullptr) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    bool hovered = pointer_over(ctx, bounds);
    bool toggled = hovered && ctx->pointer_just_clicked;
#ifndef GPUI_WEB_BUILD
    if (activate(ctx->win, id, GPUI_A11Y_CHECKBOX, TOGGLE_ACTIONS, *checked)) toggled = true;
#endif
    if (toggled) {
        *checked = !(*checked);
        gpui_window_set_focus(ctx->win, id);
    }

    gpui_rect_f_t box = {bounds.x, bounds.y + (bounds.h - 18) * 0.5f, 18, 18};
    gpui_quad_t q = {
        .bounds = box,
        .bg_rgba = *checked ? accent_state(th->accent_primary, hovered, ctx->pointer_down)
                            : (hovered ? th->bg_hover : th->bg_surface),
        .border_rgba = hovered ? th->border_focus : th->text_muted,
        .corner_radius = th->radius_sm,
        .border_width = *checked ? 0.0f : 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &q);
    focus_outline(ctx, id, box, th->radius_sm);
    if (*checked) {
        for (int i = -3; i <= 6; ++i) {
            stroke_point(scene, box.x + 7.5f + (float)i, box.y + 12 - fabsf((float)i), th->accent_primary_fg);
        }
    }
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    paint_label(ctx, label_area(bounds, 27, 0), label, th->font_size_md, th->text_primary, false);
    emit_a11y(ctx, id, GPUI_A11Y_CHECKBOX, bounds, label, false, *checked, false, 0.0f, TOGGLE_ACTIONS);
    return toggled;
}

/* A button fill has white text as its neighbor. A rail must also stand
 * out against the panel and the unfilled segment. Match only the built-in
 * color pairs so applications supplying their own colors retain them. */
static bool dark_accent(const gpui_theme_t *th) {
    return th->mode == GPUI_THEME_DARK &&
           th->accent_primary == gpui_rgba8(98, 89, 217, 255) &&
           th->accent_primary_fg == gpui_rgba8(255, 255, 255, 255);
}

typedef struct rail_colors {
    uint32_t track, fill, thumb;
} rail_colors_t;

static rail_colors_t rail_colors(const gpui_theme_t *th) {
    if (dark_accent(th) && th->border_subtle == gpui_rgba8(53, 55, 63, 255)) {
        return (rail_colors_t){gpui_rgba8(112, 116, 135, 255), gpui_rgba8(217, 212, 255, 255),
                               gpui_rgba8(16, 17, 20, 255)};
    }
    if (th->mode == GPUI_THEME_LIGHT && th->accent_primary == gpui_rgba8(87, 76, 201, 255) &&
        th->accent_primary_fg == gpui_rgba8(255, 255, 255, 255) &&
        th->border_subtle == gpui_rgba8(214, 216, 224, 255)) {
        return (rail_colors_t){gpui_rgba8(130, 134, 156, 255), gpui_rgba8(57, 39, 140, 255),
                               th->accent_primary_fg};
    }
    return (rail_colors_t){th->border_subtle, th->accent_primary, th->accent_primary_fg};
}

bool gpui_kit_switch(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *label,
    bool *on) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || on == nullptr) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    bool hovered = pointer_over(ctx, bounds);
    bool toggled = hovered && ctx->pointer_just_clicked;
#ifndef GPUI_WEB_BUILD
    if (activate(ctx->win, id, GPUI_A11Y_SWITCH, TOGGLE_ACTIONS, *on)) toggled = true;
#endif
    if (toggled) {
        *on = !(*on);
        gpui_window_set_focus(ctx->win, id);
    }

    const bool dark = dark_accent(th) && th->text_muted == gpui_rgba8(147, 150, 164, 255);
    const uint32_t active = dark ? gpui_rgba8(172, 165, 255, 255) : th->accent_primary;
    gpui_rect_f_t track = {bounds.x, bounds.y + (bounds.h - 22) * 0.5f, 40, 22};
    gpui_quad_t q = {
        .bounds = track,
        .bg_rgba = accent_state(*on ? active : th->text_muted, hovered, ctx->pointer_down),
        .corner_radius = 11,
    };
    (void)gpui_scene_push_quad(scene, &q);
    focus_outline(ctx, id, track, 11);

    float width = hovered && ctx->pointer_down ? 19.0f : 16.0f;
    gpui_quad_t thumb = {
        .bounds = {track.x + (*on ? track.w - width - 3 : 3), track.y + 3, width, 16},
        .bg_rgba = dark ? gpui_rgba8(16, 17, 20, 255) : th->accent_primary_fg,
        .corner_radius = 8,
    };
    (void)gpui_scene_push_quad(scene, &thumb);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    paint_label(ctx, label_area(bounds, 50, 0), label, th->font_size_md, th->text_primary, false);
    emit_a11y(ctx, id, GPUI_A11Y_SWITCH, bounds, label, false, *on, false, 0.0f, TOGGLE_ACTIONS);
    return toggled;
}

bool gpui_kit_slider(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    float min_val,
    float max_val,
    float *value) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || value == nullptr ||
        !GPUI_ISFINITE(min_val) || !GPUI_ISFINITE(max_val) || max_val <= min_val ||
        !GPUI_ISFINITE(bounds.w) || bounds.w <= 0.0f) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    bool changed = false;
    bool hovered = pointer_over(ctx, bounds);
    if ((ctx->pointer_down || ctx->pointer_just_clicked) && hovered) {
        float frac = (ctx->pointer_x - bounds.x) / bounds.w;
        if (!GPUI_ISFINITE(frac) || frac < 0.0f) { frac = 0.0f; }
        if (frac > 1.0f) { frac = 1.0f; }
        *value = min_val + frac * (max_val - min_val);
        gpui_window_set_focus(ctx->win, id);
        changed = true;
    }

#ifndef GPUI_WEB_BUILD
    if (activate(ctx->win, id, GPUI_A11Y_SLIDER, SLIDER_ACTIONS, false)) {
        float v = (float)gpui_agent_storage(ctx->win)->pending_value;
        v = fmaxf(min_val, fminf(v, max_val));
        changed = changed || *value != v;
        *value = v;
    }
#endif
    float norm = GPUI_ISFINITE(*value) ? ((*value - min_val) / (max_val - min_val)) : 0.0f;
    if (!GPUI_ISFINITE(norm) || norm < 0.0f) { norm = 0.0f; }
    if (norm > 1.0f) { norm = 1.0f; }

    float cy = bounds.y + bounds.h * 0.5f;
    float radius = hovered ? 8.0f : 7.0f;
    float filled = bounds.w * norm;
    const rail_colors_t colors = rail_colors(th);
    gpui_quad_t track = {
        .bounds = {bounds.x, cy - 2, bounds.w, 4}, .bg_rgba = colors.track, .corner_radius = 2
    };
    gpui_quad_t fill = {
        .bounds = {bounds.x, cy - 2, filled, 4}, .bg_rgba = colors.fill, .corner_radius = 2
    };
    gpui_quad_t knob = {
        .bounds = {bounds.x + filled - radius, cy - radius, radius * 2, radius * 2},
        .bg_rgba = colors.thumb,
        .border_rgba = colors.fill,
        .corner_radius = radius,
        .border_width = hovered && ctx->pointer_down ? 4.0f : 2.0f,
    };
    (void)gpui_scene_push_quad(scene, &track);
    if (filled > 0) (void)gpui_scene_push_quad(scene, &fill);
    (void)gpui_scene_push_quad(scene, &knob);
    focus_outline(ctx, id, knob.bounds, radius);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    emit_a11y(ctx, id, GPUI_A11Y_SLIDER, bounds, "Slider", false, false, false, *value, SLIDER_ACTIONS);
    return changed;
}

void gpui_kit_progress(gpui_widget_ctx_t *ctx, uint64_t id, gpui_rect_f_t bounds, float fraction) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return;
    }
    if (!GPUI_ISFINITE(fraction) || fraction < 0.0f) { fraction = 0.0f; }
    if (fraction > 1.0f) { fraction = 1.0f; }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    const rail_colors_t colors = rail_colors(th);
    gpui_quad_t bg = {.bounds = bounds, .bg_rgba = colors.track, .corner_radius = bounds.h * 0.5f};
    gpui_quad_t fg = {
        .bounds = {bounds.x, bounds.y, bounds.w * fraction, bounds.h},
        .bg_rgba = colors.fill,
        .corner_radius = bounds.h * 0.5f,
    };
    (void)gpui_scene_push_quad(scene, &bg);
    if (fraction > 0) (void)gpui_scene_push_quad(scene, &fg);
    emit_a11y(ctx, id, GPUI_A11Y_PROGRESS, bounds, "Progress", false, false, false, fraction, 0);
}

void gpui_kit_badge(gpui_widget_ctx_t *ctx, gpui_rect_f_t bounds, const char *text, uint32_t bg_rgba, uint32_t fg_rgba) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return;
    }
    gpui_quad_t q = {.bounds = bounds, .bg_rgba = bg_rgba, .corner_radius = bounds.h * 0.5f};
    (void)gpui_scene_push_quad(gpui_window_scene(ctx->win), &q);
    paint_label(ctx, bounds, text, ctx->theme->font_size_sm, fg_rgba, true);
#ifdef GPUI_WEB_BUILD
    if (ctx->a11y) {
        emit_a11y(ctx, UINT64_MAX - ctx->a11y->count, GPUI_A11Y_LABEL, bounds, text, false, false, false, 0, 0);
    }
#else
    emit_a11y(ctx, UINT64_MAX - gpui_agent_pending_count(ctx->win), GPUI_A11Y_LABEL,
              bounds, text, false, false, false, 0, 0);
#endif
}

bool gpui_kit_tabs(
    gpui_widget_ctx_t *ctx,
    uint64_t base_id,
    gpui_rect_f_t bounds,
    const char *const *labels,
    uint32_t tab_count,
    uint32_t *active_index) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr ||
        labels == nullptr || tab_count == 0U || active_index == nullptr ||
        !base_id || UINT64_MAX - base_id < tab_count - 1U) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    float tab_w = bounds.w / (float)tab_count;

    /* Pass 1: resolve clicked tab BEFORE painting to prevent double-active tab pills */
    bool changed = false;
#ifndef GPUI_WEB_BUILD
    const agent_state_t *agent = gpui_agent_read_storage(ctx->win);
    if (agent && agent->has_click && agent->pending_click >= base_id && agent->pending_click - base_id < tab_count &&
        activate(ctx->win, agent->pending_click, GPUI_A11Y_TAB, TAB_ACTIONS, false)) {
        uint32_t index = (uint32_t)(agent->pending_click - base_id);
        changed = *active_index != index;
        *active_index = index;
    } else
#endif
    if (ctx->pointer_just_clicked) {
        for (uint32_t i = 0U; i < tab_count; ++i) {
            gpui_rect_f_t tb = {bounds.x + (float)i * tab_w + 3.0f, bounds.y + 3.0f, tab_w - 6.0f, bounds.h - 6.0f};
            if (pointer_over(ctx, tb)) {
                changed = *active_index != i;
                *active_index = i;
                gpui_window_set_focus(ctx->win, base_id + i);
                break;
            }
        }
    }

    bool dark = th->mode == GPUI_THEME_DARK;
    gpui_quad_t bar = {
        .bounds = bounds,
        .bg_rgba = dark ? th->bg_canvas : th->bg_elevated,
        .corner_radius = th->radius_md,
    };
    (void)gpui_scene_push_quad(scene, &bar);

    for (uint32_t i = 0; i < tab_count; ++i) {
        gpui_rect_f_t tb = {bounds.x + (float)i * tab_w + 3, bounds.y + 3, tab_w - 6, bounds.h - 6};
        bool active = (*active_index == i);
        bool hovered = pointer_over(ctx, tb);
        bool focused = base_id + i != 0 && widget_focused(ctx, base_id + i);
        if (active || hovered || focused) {
            uint32_t fill = active ? (dark ? th->bg_active : th->bg_surface) : th->bg_hover;
            if (hovered && ctx->pointer_down) fill = th->bg_active;
            gpui_quad_t pill = {
                .bounds = tb,
                .bg_rgba = fill,
                .border_rgba = focused ? th->border_focus : th->border_subtle,
                .corner_radius = th->radius_sm,
                .border_width = active || focused ? 1.0f : 0.0f,
            };
#ifndef GPUI_WEB_BUILD
            if (focused) {
                push_focus_quad(ctx, &pill, active || hovered ? fill : 0,
                                th->border_subtle, active ? 1.0f : 0.0f);
            } else
#endif
            {
                (void)gpui_scene_push_quad(scene, &pill);
            }
        }
        (void)gpui_scene_push_hitbox(scene, base_id + i, tb, true);
        paint_label(ctx, tb, labels[i], th->font_size_md,
                    active || hovered ? th->text_primary : th->text_secondary, true);
        emit_a11y(ctx, base_id + i, GPUI_A11Y_TAB, tb, labels[i], false, active, active, (float)i, TAB_ACTIONS);
    }
    return changed;
}

bool gpui_kit_accordion_header(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t bounds,
    const char *title,
    bool *expanded) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || expanded == nullptr) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    bool hovered = pointer_over(ctx, bounds);
    bool toggled = hovered && ctx->pointer_just_clicked;
#ifndef GPUI_WEB_BUILD
    if (activate(ctx->win, id, GPUI_A11Y_BUTTON, ACCORDION_ACTIONS, *expanded)) toggled = true;
#endif
    if (toggled) {
        *expanded = !(*expanded);
        gpui_window_set_focus(ctx->win, id);
    }
    gpui_quad_t hdr = {
        .bounds = bounds,
        .bg_rgba = hovered ? (ctx->pointer_down ? th->bg_active : th->bg_hover) : th->bg_elevated,
        .corner_radius = th->radius_md,
    };
    (void)gpui_scene_push_quad(scene, &hdr);
    focus_outline(ctx, id, bounds, th->radius_md);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    float cx = bounds.x + bounds.w - 17;
    float cy = bounds.y + bounds.h * 0.5f;
    for (int i = -4; i <= 4; ++i) {
        float d = 2 - fabsf((float)i);
        stroke_point(scene, cx + (*expanded ? (float)i : d), cy + (*expanded ? d : (float)i),
                     th->text_secondary);
    }
    paint_label(ctx, label_area(bounds, 12, 32), title, th->font_size_md, th->text_primary, false);
    emit_a11y(ctx, id, GPUI_A11Y_BUTTON, bounds, title, false, false, *expanded, 0.0f, ACCORDION_ACTIONS);
    return toggled;
}

void gpui_kit_dialog_overlay(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_rect_f_t viewport,
    gpui_rect_f_t modal_bounds,
    const char *title,
    const char *body) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);

    gpui_quad_t scrim = {.bounds = viewport, .bg_rgba = gpui_rgba8(8, 9, 16, th->mode == GPUI_THEME_DARK ? 160 : 84)};
    gpui_shadow_t sh = {
        .bounds = modal_bounds,
        .color_rgba = gpui_rgba8(0, 0, 0, th->mode == GPUI_THEME_DARK ? 120 : 50),
        .corner_radius = th->radius_lg,
        .blur_radius = 16.0f,
        .offset_y = 6.0f,
    };
    gpui_quad_t card = {
        .bounds = modal_bounds,
        .bg_rgba = th->bg_surface,
        .border_rgba = th->border_subtle,
        .corner_radius = th->radius_lg,
        .border_width = 1.0f,
    };
#ifndef GPUI_WEB_BUILD
    /* The modal occludes earlier controls in this window. */
    agent_state_t *agents = gpui_agent_storage(ctx->win);
    /* Hide covered controls without clearing an earlier transaction error
     * or allowing a patch to mix with this dialog's built-in emission. */
    if (agents->collecting) {
        gpui_agent_clear_decoration(ctx->win);
        agents->painted_modal = id;
        agents->painted_overlay = true;
        gpui_id_map_reset(&agents->banks[1U - agents->current].index);
    }
    gpui_a11y_begin_frame(ctx->a11y);
#endif
    (void)gpui_scene_push_quad(scene, &scrim);
    (void)gpui_scene_push_hitbox(scene, id, viewport, true); /* Opaque scrim blocks click-through */
    (void)gpui_scene_push_shadow(scene, &sh);
    (void)gpui_scene_push_quad(scene, &card);
    gpui_rect_f_t content = label_area(modal_bounds, 20, 20);
    content.y += 16;
    float bottom = modal_bounds.y + modal_bounds.h;
    content.h = fminf(th->font_size_lg + 10, bottom - content.y);
    paint_label(ctx, content, title, th->font_size_lg, th->text_primary, false);
    if (title && *title) content.y += content.h + 4;
    content.h = fminf(th->font_size_md + 8, bottom - content.y);
    paint_label(ctx, content, body, th->font_size_md, th->text_secondary, false);
    emit_a11y(ctx, id, GPUI_A11Y_DIALOG, modal_bounds, title, false, false, true, 0.0f, 0);
}

void gpui_kit_toast(gpui_widget_ctx_t *ctx, gpui_rect_f_t bounds, const char *message, uint32_t accent_rgba) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    gpui_quad_t q = {
        .bounds = bounds,
        .bg_rgba = th->mode == GPUI_THEME_DARK ? th->bg_elevated : th->bg_surface,
        .border_rgba = th->border_subtle,
        .corner_radius = th->radius_md,
        .border_width = 1,
    };
    (void)gpui_scene_push_quad(scene, &q);
    gpui_quad_t dot = {
        .bounds = {bounds.x + 13, bounds.y + bounds.h * 0.5f - 4, 8, 8},
        .bg_rgba = accent_rgba, .corner_radius = 4,
    };
    (void)gpui_scene_push_quad(scene, &dot);
    paint_label(ctx, label_area(bounds, 31, 10), message, th->font_size_md, th->text_primary, false);
#ifdef GPUI_WEB_BUILD
    if (ctx->a11y) {
        emit_a11y(ctx, UINT64_MAX - ctx->a11y->count, GPUI_A11Y_LABEL, bounds, message, false, false, false, 0, 0);
    }
#else
    emit_a11y(ctx, UINT64_MAX - gpui_agent_pending_count(ctx->win), GPUI_A11Y_LABEL,
              bounds, message, false, false, false, 0, 0);
#endif
}

/* =========================================================================
 * Command Palette Fuzzy Scorer & Keyboard Focus Ring (zero heap allocs)
 * ========================================================================= */
static inline char ascii_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static inline bool is_word_sep(char c) {
    return c == ' ' || c == '_' || c == '-' || c == '/' || c == '.';
}

int32_t gpui_kit_fuzzy_score(const char *query, const char *candidate) {
    if (query == nullptr || candidate == nullptr) {
        return -1;
    }
    if (query[0] == '\0') {
        return 0;
    }
    int32_t score = 0;
    size_t qi = 0U;
    size_t prev_match = SIZE_MAX;
    for (size_t ci = 0U; candidate[ci] != '\0' && query[qi] != '\0'; ++ci) {
        if (ascii_lower(candidate[ci]) == ascii_lower(query[qi])) {
            score += 10;
            if (candidate[ci] == query[qi]) {
                score += 2; /* Exact case bonus */
            }
            if (ci == 0U || is_word_sep(candidate[ci - 1U]) ||
                (candidate[ci] >= 'A' && candidate[ci] <= 'Z')) {
                score += 12; /* Word-boundary / camelCase bonus */
            }
            if (prev_match != SIZE_MAX && ci == prev_match + 1U) {
                score += 15; /* Consecutive match bonus */
            }
            prev_match = ci;
            qi += 1U;
        } else if (prev_match != SIZE_MAX) {
            score -= 1; /* Mild gap penalty */
        }
    }
    if (query[qi] != '\0') {
        return -1; /* Not all query chars matched */
    }
    return score < 0 ? 0 : score;
}

void gpui_focus_ring_init(gpui_focus_ring_t *ring) {
    if (ring == nullptr) {
        return;
    }
    memset(ring, 0, sizeof(*ring));
}

void gpui_focus_ring_begin_frame(gpui_focus_ring_t *ring) {
    if (ring == nullptr) {
        return;
    }
    /* Only ids[0..count) are live. Until the final insertion, the last
     * slot can hold the old identity without growing the public struct. */
    const uint64_t old = gpui_focus_ring_current(ring);
    ring->count = 0U;
    ring->has_focus = false;
    ring->focused_idx = old ? GPUI_FOCUS_RING_MAX : 0U;
    if (old) ring->ids[GPUI_FOCUS_RING_MAX - 1U] = old;
}

gpui_status_t gpui_focus_ring_register(gpui_focus_ring_t *ring, uint64_t id) {
    if (ring == nullptr || id == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (ring->count >= GPUI_FOCUS_RING_MAX) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    if (ring->focused_idx == GPUI_FOCUS_RING_MAX) {
        const uint32_t last = GPUI_FOCUS_RING_MAX - 1U;
        if (ring->ids[last] == id) {
            ring->focused_idx = ring->count;
            ring->has_focus = true;
        } else if (ring->count == last) {
            ring->focused_idx = 0U;
        }
    }
    ring->ids[ring->count++] = id;
    return GPUI_OK;
}

uint64_t gpui_focus_ring_next(gpui_focus_ring_t *ring) {
    if (ring == nullptr || ring->count == 0U) {
        return 0U;
    }
    if (!ring->has_focus) {
        ring->has_focus = true;
        ring->focused_idx = 0U;
    } else {
        ring->focused_idx = (ring->focused_idx + 1U >= ring->count) ? 0U : (ring->focused_idx + 1U);
    }
    return ring->ids[ring->focused_idx];
}

uint64_t gpui_focus_ring_prev(gpui_focus_ring_t *ring) {
    if (ring == nullptr || ring->count == 0U) {
        return 0U;
    }
    if (!ring->has_focus) {
        ring->has_focus = true;
        ring->focused_idx = ring->count - 1U;
    } else {
        ring->focused_idx = (ring->focused_idx == 0U) ? (ring->count - 1U) : (ring->focused_idx - 1U);
    }
    return ring->ids[ring->focused_idx];
}

uint64_t gpui_focus_ring_current(const gpui_focus_ring_t *ring) {
    if (ring == nullptr || !ring->has_focus || ring->focused_idx >= ring->count) {
        return 0U;
    }
    return ring->ids[ring->focused_idx];
}

bool gpui_focus_ring_is_focused(const gpui_focus_ring_t *ring, uint64_t id) {
    return id != 0U && gpui_focus_ring_current(ring) == id;
}

