#include "gpui/kit.h"
#ifndef GPUI_WEB_BUILD
#include "../app/agent_internal.h"
#endif

#include <math.h>
#include <stdio.h>
#include <string.h>

gpui_status_t gpui_editor_init(gpui_code_editor_t *ed, const char *initial_utf8, size_t len, gpui_allocator_t backing) {
    if (ed == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(ed, 0, sizeof(*ed));
    ed->doc = gpui_piece_table_create(initial_utf8, len, backing);
    if (ed->doc == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    ed->line_height = 20.0f;
    return GPUI_OK;
}

void gpui_editor_destroy(gpui_code_editor_t *ed) {
    if (ed == nullptr) {
        return;
    }
    if (ed->doc != nullptr) {
        gpui_piece_table_destroy(ed->doc);
    }
    memset(ed, 0, sizeof(*ed));
}

gpui_status_t gpui_editor_insert_text(gpui_code_editor_t *ed, const char *utf8, size_t len) {
    if (ed == nullptr || ed->doc == nullptr || utf8 == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_status_t st = gpui_piece_table_insert(ed->doc, ed->cursor_offset, utf8, len);
    if (st == GPUI_OK) {
        ed->cursor_offset += len;
        ed->sel_anchor = ed->cursor_offset;
    }
    return st;
}

gpui_status_t gpui_editor_backspace(gpui_code_editor_t *ed) {
    if (ed == nullptr || ed->doc == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (ed->cursor_offset == 0U) {
        return GPUI_OK;
    }
    /* UTF-8 codepoint-aware backspace: step back over continuation bytes (10xxxxxx) */
    size_t window_start = ed->cursor_offset > 4U ? (ed->cursor_offset - 4U) : 0U;
    size_t window_len = ed->cursor_offset - window_start;
    char tail[4] = {0};
    (void)gpui_piece_table_read(ed->doc, window_start, tail, window_len);
    size_t del_len = 1U;
    while (del_len < window_len && (((uint8_t)tail[window_len - del_len] & 0xC0U) == 0x80U)) {
        del_len += 1U;
    }
    gpui_status_t st = gpui_piece_table_delete(ed->doc, ed->cursor_offset - del_len, del_len);
    if (st == GPUI_OK) {
        ed->cursor_offset -= del_len;
        ed->sel_anchor = ed->cursor_offset;
    }
    return st;
}

void gpui_editor_paint(gpui_widget_ctx_t *ctx, gpui_code_editor_t *ed, gpui_rect_f_t bounds) {
    if (ctx == nullptr || ctx->win == nullptr || ctx->theme == nullptr || ed == nullptr || ed->doc == nullptr) {
        return;
    }
    if (!GPUI_ISFINITE(bounds.w) || !GPUI_ISFINITE(bounds.h) || bounds.w <= 4.0f || bounds.h <= 4.0f ||
        !GPUI_ISFINITE(ed->line_height) || ed->line_height <= 1.0f) {
        return;
    }
#ifndef GPUI_WEB_BUILD
    gpui_a11y_node_t semantic = {
        .id = UINT64_MAX - gpui_agent_pending_count(ctx->win), .role = GPUI_A11Y_TEXT_INPUT,
        .bounds = bounds, .label = "Code editor",
    };
    (void)gpui_window_agent_emit(ctx->win, &semantic);
#endif
    const gpui_theme_t *th = ctx->theme;
    gpui_scene_t *scene = gpui_window_scene(ctx->win);

    gpui_quad_t bg = {
        .bounds = bounds,
        .bg_rgba = th->bg_canvas,
        .border_rgba = ed->focused ? th->border_focus : th->border_subtle,
        .corner_radius = th->radius_md,
        .border_width = 1.0f,
    };
    (void)gpui_scene_push_quad(scene, &bg);

    if (gpui_scene_push_clip(scene, (gpui_rect_f_t){bounds.x + 2.0f, bounds.y + 2.0f, bounds.w - 4.0f, bounds.h - 4.0f}) == GPUI_OK) {
        size_t total_lines = gpui_piece_table_line_count(ed->doc);
        float raw_lines = bounds.h / ed->line_height;
        if (!GPUI_ISFINITE(raw_lines) || raw_lines < 0.0f) { raw_lines = 0.0f; }
        if (raw_lines > 4095.0f) { raw_lines = 4095.0f; }
        size_t visible_lines = (size_t)raw_lines + 1U;
        char line_buf[256];
        char gutter_buf[32];

        gpui_quad_t gutter = {
            .bounds = {bounds.x + 2.0f, bounds.y + 2.0f, 52.0f, bounds.h - 4.0f},
            .bg_rgba = th->bg_surface,
        };
        (void)gpui_scene_push_quad(scene, &gutter);

        for (size_t i = 0U; i < visible_lines && ed->top_line <= total_lines && i < (total_lines - ed->top_line); ++i) {
            size_t ln = ed->top_line + i;
            float y = bounds.y + 6.0f + (float)i * ed->line_height;
            snprintf(gutter_buf, sizeof(gutter_buf), "%4zu", ln + 1U);
            (void)gpui_window_paint_text(ctx->win, bounds.x + 8.0f, y, gutter_buf, strlen(gutter_buf), th->font_size_sm, th->text_muted);

            /* Look one byte past the paint limit. If it continues a UTF-8
               sequence, exclude the whole split character from this prefix. */
            size_t n = gpui_piece_table_get_line(ed->doc, ln, line_buf, sizeof(line_buf));
            if (n == sizeof(line_buf)) {
                --n;
                while (n > 0U && ((uint8_t)line_buf[n] & 0xC0U) == 0x80U) { --n; }
            }
            if (n > 0U) {
                (void)gpui_window_paint_text(ctx->win, bounds.x + 62.0f, y, line_buf, n, th->font_size_sm, th->text_primary);
            }
        }
        gpui_scene_pop_clip(scene);
    }
}
