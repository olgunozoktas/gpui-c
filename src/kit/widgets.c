#include "gpui/kit.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static bool pt_in_rect(float px, float py, gpui_rect_f_t r) {
    return px >= r.x && px < (r.x + r.w) && py >= r.y && py < (r.y + r.h);
}

static void emit_a11y(
    gpui_widget_ctx_t *ctx,
    uint64_t id,
    gpui_a11y_role_t role,
    gpui_rect_f_t bounds,
    const char *label,
    bool disabled,
    bool checked,
    bool expanded,
    float value_num) {
    if (ctx == nullptr || ctx->a11y == nullptr) {
        return;
    }
    gpui_a11y_node_t n = {
        .id = id,
        .parent_id = 0U,
        .role = role,
        .focused = (gpui_window_focused_id(ctx->win) == id),
        .disabled = disabled,
        .checked = checked,
        .expanded = expanded,
        .value_num = value_num,
        .bounds = bounds,
    };
    if (label != nullptr) {
        snprintf(n.label, sizeof(n.label), "%s", label);
    }
    (void)gpui_a11y_push(ctx->a11y, &n);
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
    bool hovered = !disabled && pt_in_rect(ctx->pointer_x, ctx->pointer_y, bounds);
    bool clicked = hovered && ctx->pointer_just_clicked;
    if (clicked) {
        gpui_window_set_focus(ctx->win, id);
    }
    bool focused = (gpui_window_focused_id(ctx->win) == id);

    uint32_t bg = th->bg_surface;
    uint32_t fg = th->text_primary;
    uint32_t border = focused ? th->border_focus : th->border_subtle;
    if (variant == GPUI_BTN_PRIMARY) {
        bg = th->accent_primary;
        fg = th->accent_primary_fg;
        border = focused ? th->text_primary : th->accent_primary;
    } else if (variant == GPUI_BTN_DANGER) {
        bg = th->accent_danger;
        fg = th->accent_primary_fg;
        border = focused ? th->text_primary : th->accent_danger;
    } else if (variant == GPUI_BTN_GHOST) {
        bg = hovered ? th->bg_hover : gpui_rgba8(0U, 0U, 0U, 0U);
        border = focused ? th->border_focus : gpui_rgba8(0U, 0U, 0U, 0U);
    } else if (hovered) {
        bg = th->bg_hover;
    }
    if (disabled) {
        bg = th->bg_elevated;
        fg = th->text_muted;
    }

    gpui_quad_t q = {
        .bounds = bounds,
        .bg_rgba = bg,
        .border_rgba = border,
        .corner_radius = th->radius_md,
        .border_width = focused ? 2.0f : 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &q);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);

    if (label != nullptr) {
        float tw = 0.0f, th_px = 0.0f;
        size_t len = strlen(label);
        (void)gpui_text_measure(gpui_window_text(ctx->win), label, len, th->font_size_md, &tw, &th_px);
        float tx = bounds.x + (bounds.w - tw) * 0.5f;
        float ty = bounds.y + (bounds.h - th_px) * 0.5f;
        (void)gpui_window_paint_text(ctx->win, tx, ty, label, len, th->font_size_md, fg);
    }

    emit_a11y(ctx, id, GPUI_A11Y_BUTTON, bounds, label, disabled, false, false, 0.0f);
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
    bool toggled = pt_in_rect(ctx->pointer_x, ctx->pointer_y, bounds) && ctx->pointer_just_clicked;
    if (toggled) {
        *checked = !(*checked);
        gpui_window_set_focus(ctx->win, id);
    }

    gpui_rect_f_t box = {bounds.x, bounds.y + (bounds.h - 18.0f) * 0.5f, 18.0f, 18.0f};
    gpui_quad_t q = {
        .bounds = box,
        .bg_rgba = *checked ? th->accent_primary : th->bg_surface,
        .border_rgba = *checked ? th->accent_primary : th->border_subtle,
        .corner_radius = th->radius_sm,
        .border_width = 1.5f,
    };
    (void)gpui_scene_push_quad(scene, &q);
    if (*checked) {
        gpui_quad_t inner = {
            .bounds = {box.x + 5.0f, box.y + 5.0f, 8.0f, 8.0f},
            .bg_rgba = th->accent_primary_fg,
            .corner_radius = 2.0f,
        };
        (void)gpui_scene_push_quad(scene, &inner);
    }
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    if (label != nullptr) {
        (void)gpui_window_paint_text(
            ctx->win, bounds.x + 26.0f, bounds.y + (bounds.h - th->font_size_md * 1.25f) * 0.5f,
            label, strlen(label), th->font_size_md, th->text_primary);
    }
    emit_a11y(ctx, id, GPUI_A11Y_CHECKBOX, bounds, label, false, *checked, false, 0.0f);
    return toggled;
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
    bool toggled = pt_in_rect(ctx->pointer_x, ctx->pointer_y, bounds) && ctx->pointer_just_clicked;
    if (toggled) {
        *on = !(*on);
        gpui_window_set_focus(ctx->win, id);
    }

    gpui_rect_f_t track = {bounds.x, bounds.y + (bounds.h - 22.0f) * 0.5f, 40.0f, 22.0f};
    gpui_quad_t q = {
        .bounds = track,
        .bg_rgba = *on ? th->accent_success : th->bg_elevated,
        .border_rgba = th->border_subtle,
        .corner_radius = 11.0f,
        .border_width = 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &q);

    float thumb_x = *on ? (track.x + 20.0f) : (track.x + 3.0f);
    gpui_quad_t thumb = {
        .bounds = {thumb_x, track.y + 3.0f, 16.0f, 16.0f},
        .bg_rgba = th->accent_primary_fg,
        .corner_radius = 8.0f,
    };
    (void)gpui_scene_push_quad(scene, &thumb);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    if (label != nullptr) {
        (void)gpui_window_paint_text(
            ctx->win, bounds.x + 48.0f, bounds.y + (bounds.h - th->font_size_md * 1.25f) * 0.5f,
            label, strlen(label), th->font_size_md, th->text_primary);
    }
    emit_a11y(ctx, id, GPUI_A11Y_SWITCH, bounds, label, false, *on, false, 0.0f);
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
    if (ctx->pointer_down && pt_in_rect(ctx->pointer_x, ctx->pointer_y, bounds)) {
        float frac = (ctx->pointer_x - bounds.x) / bounds.w;
        if (!GPUI_ISFINITE(frac) || frac < 0.0f) { frac = 0.0f; }
        if (frac > 1.0f) { frac = 1.0f; }
        *value = min_val + frac * (max_val - min_val);
        gpui_window_set_focus(ctx->win, id);
        changed = true;
    }

    float norm = GPUI_ISFINITE(*value) ? ((*value - min_val) / (max_val - min_val)) : 0.0f;
    if (!GPUI_ISFINITE(norm) || norm < 0.0f) { norm = 0.0f; }
    if (norm > 1.0f) { norm = 1.0f; }

    float ty = bounds.y + (bounds.h - 6.0f) * 0.5f;
    gpui_quad_t track = {.bounds = {bounds.x, ty, bounds.w, 6.0f}, .bg_rgba = th->bg_elevated, .corner_radius = 3.0f};
    gpui_quad_t fill = {.bounds = {bounds.x, ty, bounds.w * norm, 6.0f}, .bg_rgba = th->accent_primary, .corner_radius = 3.0f};
    gpui_quad_t knob = {
        .bounds = {bounds.x + bounds.w * norm - 8.0f, bounds.y + (bounds.h - 16.0f) * 0.5f, 16.0f, 16.0f},
        .bg_rgba = th->accent_primary_fg,
        .border_rgba = th->accent_primary,
        .corner_radius = 8.0f,
        .border_width = 2.0f,
    };
    (void)gpui_scene_push_quad(scene, &track);
    (void)gpui_scene_push_quad(scene, &fill);
    (void)gpui_scene_push_quad(scene, &knob);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    emit_a11y(ctx, id, GPUI_A11Y_SLIDER, bounds, "Slider", false, false, false, *value);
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
    gpui_quad_t bg = {.bounds = bounds, .bg_rgba = th->bg_elevated, .corner_radius = bounds.h * 0.5f};
    gpui_quad_t fg = {
        .bounds = {bounds.x, bounds.y, bounds.w * fraction, bounds.h},
        .bg_rgba = th->accent_primary,
        .corner_radius = bounds.h * 0.5f,
    };
    (void)gpui_scene_push_quad(scene, &bg);
    (void)gpui_scene_push_quad(scene, &fg);
    emit_a11y(ctx, id, GPUI_A11Y_PROGRESS, bounds, "Progress", false, false, false, fraction);
}

void gpui_kit_badge(gpui_widget_ctx_t *ctx, gpui_rect_f_t bounds, const char *text, uint32_t bg_rgba, uint32_t fg_rgba) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return;
    }
    gpui_quad_t q = {.bounds = bounds, .bg_rgba = bg_rgba, .corner_radius = bounds.h * 0.5f};
    (void)gpui_scene_push_quad(gpui_window_scene(ctx->win), &q);
    if (text != nullptr) {
        (void)gpui_window_paint_text(
            ctx->win, bounds.x + 8.0f, bounds.y + 3.0f, text, strlen(text), ctx->theme->font_size_sm, fg_rgba);
    }
}

bool gpui_kit_tabs(
    gpui_widget_ctx_t *ctx,
    uint64_t base_id,
    gpui_rect_f_t bounds,
    const char *const *labels,
    uint32_t tab_count,
    uint32_t *active_index) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr ||
        labels == nullptr || tab_count == 0U || active_index == nullptr) {
        return false;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    float tab_w = bounds.w / (float)tab_count;

    /* Pass 1: resolve clicked tab BEFORE painting to prevent double-active tab pills */
    bool changed = false;
    if (ctx->pointer_just_clicked) {
        for (uint32_t i = 0U; i < tab_count; ++i) {
            gpui_rect_f_t tb = {bounds.x + (float)i * tab_w + 3.0f, bounds.y + 3.0f, tab_w - 6.0f, bounds.h - 6.0f};
            if (pt_in_rect(ctx->pointer_x, ctx->pointer_y, tb) && *active_index != i) {
                *active_index = i;
                gpui_window_set_focus(ctx->win, base_id + i);
                changed = true;
                break;
            }
        }
    }

    gpui_quad_t bar = {
        .bounds = bounds,
        .bg_rgba = th->bg_surface,
        .border_rgba = th->border_subtle,
        .corner_radius = th->radius_md,
        .border_width = 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &bar);

    /* Pass 2: paint tabs with single authoritative active_index */
    for (uint32_t i = 0U; i < tab_count; ++i) {
        gpui_rect_f_t tb = {bounds.x + (float)i * tab_w + 3.0f, bounds.y + 3.0f, tab_w - 6.0f, bounds.h - 6.0f};
        bool active = (*active_index == i);
        if (active) {
            gpui_quad_t pill = {.bounds = tb, .bg_rgba = th->accent_primary, .corner_radius = th->radius_sm};
            (void)gpui_scene_push_quad(scene, &pill);
        }
        (void)gpui_scene_push_hitbox(scene, base_id + i, tb, true);
        if (labels[i] != nullptr) {
            (void)gpui_window_paint_text(
                ctx->win, tb.x + 10.0f, tb.y + (tb.h - th->font_size_md * 1.25f) * 0.5f,
                labels[i], strlen(labels[i]), th->font_size_md,
                active ? th->accent_primary_fg : th->text_secondary);
        }
        emit_a11y(ctx, base_id + i, GPUI_A11Y_TAB, tb, labels[i], false, active, active, (float)i);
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
    bool toggled = pt_in_rect(ctx->pointer_x, ctx->pointer_y, bounds) && ctx->pointer_just_clicked;
    if (toggled) {
        *expanded = !(*expanded);
        gpui_window_set_focus(ctx->win, id);
    }
    gpui_quad_t hdr = {
        .bounds = bounds,
        .bg_rgba = th->bg_elevated,
        .border_rgba = th->border_subtle,
        .corner_radius = th->radius_sm,
        .border_width = 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &hdr);
    (void)gpui_scene_push_hitbox(scene, id, bounds, true);
    if (title != nullptr) {
        char buf[96];
        snprintf(buf, sizeof(buf), "%s %s", *expanded ? "v" : ">", title);
        (void)gpui_window_paint_text(
            ctx->win, bounds.x + 10.0f, bounds.y + 6.0f, buf, strlen(buf), th->font_size_md, th->text_primary);
    }
    emit_a11y(ctx, id, GPUI_A11Y_BUTTON, bounds, title, false, false, *expanded, 0.0f);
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

    gpui_quad_t scrim = {.bounds = viewport, .bg_rgba = gpui_rgba8(0U, 0U, 0U, 150U)};
    gpui_shadow_t sh = {
        .bounds = modal_bounds,
        .color_rgba = gpui_rgba8(0U, 0U, 0U, 140U),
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
    (void)gpui_scene_push_quad(scene, &scrim);
    (void)gpui_scene_push_hitbox(scene, id, viewport, true); /* Opaque scrim blocks click-through */
    (void)gpui_scene_push_shadow(scene, &sh);
    (void)gpui_scene_push_quad(scene, &card);
    if (title != nullptr) {
        (void)gpui_window_paint_text(
            ctx->win, modal_bounds.x + 16.0f, modal_bounds.y + 14.0f,
            title, strlen(title), th->font_size_lg, th->text_primary);
    }
    if (body != nullptr) {
        (void)gpui_window_paint_text(
            ctx->win, modal_bounds.x + 16.0f, modal_bounds.y + 46.0f,
            body, strlen(body), th->font_size_md, th->text_secondary);
    }
    emit_a11y(ctx, id, GPUI_A11Y_DIALOG, modal_bounds, title, false, false, true, 0.0f);
}

void gpui_kit_toast(gpui_widget_ctx_t *ctx, gpui_rect_f_t bounds, const char *message, uint32_t accent_rgba) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr) {
        return;
    }
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);
    gpui_quad_t q = {
        .bounds = bounds,
        .bg_rgba = th->bg_elevated,
        .border_rgba = accent_rgba,
        .corner_radius = th->radius_md,
        .border_width = 1.5f,
    };
    (void)gpui_scene_push_quad(scene, &q);
    if (message != nullptr) {
        (void)gpui_window_paint_text(
            ctx->win, bounds.x + 12.0f, bounds.y + (bounds.h - th->font_size_md * 1.25f) * 0.5f,
            message, strlen(message), th->font_size_md, th->text_primary);
    }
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
    ring->count = 0U;
}

gpui_status_t gpui_focus_ring_register(gpui_focus_ring_t *ring, uint64_t id) {
    if (ring == nullptr || id == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (ring->count >= GPUI_FOCUS_RING_MAX) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    ring->ids[ring->count++] = id;
    if (ring->has_focus && ring->focused_idx >= ring->count) {
        ring->focused_idx = 0U;
    }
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

