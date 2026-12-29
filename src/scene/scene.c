#include "gpui/scene.h"

#include <math.h>
#include <string.h>

static bool rect_is_valid(gpui_rect_f_t r) {
    return GPUI_ISFINITE(r.x) && GPUI_ISFINITE(r.y) && GPUI_ISFINITE(r.w) && GPUI_ISFINITE(r.h) && r.w > 0.0f && r.h > 0.0f;
}

static gpui_rect_f_t rect_intersect(gpui_rect_f_t a, gpui_rect_f_t b) {
    if (!rect_is_valid(a) || !rect_is_valid(b)) {
        return (gpui_rect_f_t){0.0f, 0.0f, 0.0f, 0.0f};
    }
    float x0 = a.x > b.x ? a.x : b.x;
    float y0 = a.y > b.y ? a.y : b.y;
    float x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    float y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    gpui_rect_f_t r = {
        .x = x0,
        .y = y0,
        .w = (x1 > x0) ? (x1 - x0) : 0.0f,
        .h = (y1 > y0) ? (y1 - y0) : 0.0f,
    };
    return r;
}

static bool rect_is_empty(gpui_rect_f_t r) {
    return !rect_is_valid(r);
}

gpui_status_t gpui_scene_begin(
    gpui_scene_t *scene,
    gpui_arena_t *frame_arena,
    float viewport_w,
    float viewport_h,
    uint32_t max_quads,
    uint32_t max_sprites) {
    if (scene == nullptr || frame_arena == nullptr ||
        !GPUI_ISFINITE(viewport_w) || !GPUI_ISFINITE(viewport_h) || viewport_w <= 0.0f || viewport_h <= 0.0f) {
        return GPUI_ERR_INVALID_ARG;
    }
    memset(scene, 0, sizeof(*scene));
    size_t max_shadows = (size_t)(max_quads / 4U) + 64U;
    size_t max_cmds_s = 0U;
    size_t tmp_s = 0U;
    size_t max_hitboxes = (size_t)(max_quads / 2U) + 64U;
    if (gpui_ckd_add_size(&tmp_s, (size_t)max_quads, (size_t)max_sprites) ||
        gpui_ckd_add_size(&max_cmds_s, tmp_s, max_shadows) ||
        max_cmds_s > UINT32_MAX || max_shadows > UINT32_MAX || max_hitboxes > UINT32_MAX) {
        return GPUI_ERR_OVERFLOW;
    }

    size_t q_bytes = 0U, s_bytes = 0U, sp_bytes = 0U, c_bytes = 0U, h_bytes = 0U;
    if (gpui_ckd_mul_size(&q_bytes, (size_t)max_quads, sizeof(gpui_quad_t)) ||
        gpui_ckd_mul_size(&s_bytes, max_shadows, sizeof(gpui_shadow_t)) ||
        gpui_ckd_mul_size(&sp_bytes, (size_t)max_sprites, sizeof(gpui_mono_sprite_t)) ||
        gpui_ckd_mul_size(&c_bytes, max_cmds_s, sizeof(gpui_scene_cmd_t)) ||
        gpui_ckd_mul_size(&h_bytes, max_hitboxes, sizeof(gpui_hitbox_t))) {
        return GPUI_ERR_OVERFLOW;
    }

    size_t mark = gpui_arena_mark(frame_arena);
    scene->quads = (gpui_quad_t *)gpui_arena_alloc(frame_arena, q_bytes, GPUI_CACHE_LINE_SIZE);
    scene->shadows = (gpui_shadow_t *)gpui_arena_alloc(frame_arena, s_bytes, GPUI_CACHE_LINE_SIZE);
    scene->sprites = (gpui_mono_sprite_t *)gpui_arena_alloc(frame_arena, sp_bytes, GPUI_CACHE_LINE_SIZE);
    scene->commands = (gpui_scene_cmd_t *)gpui_arena_alloc(frame_arena, c_bytes, GPUI_CACHE_LINE_SIZE);
    scene->hitboxes = (gpui_hitbox_t *)gpui_arena_alloc(frame_arena, h_bytes, GPUI_CACHE_LINE_SIZE);

    if (scene->quads == nullptr || scene->shadows == nullptr || scene->sprites == nullptr ||
        scene->commands == nullptr || scene->hitboxes == nullptr) {
        gpui_arena_rewind(frame_arena, mark);
        memset(scene, 0, sizeof(*scene));
        return GPUI_ERR_OUT_OF_MEMORY;
    }

    scene->quad_cap = max_quads;
    scene->shadow_cap = (uint32_t)max_shadows;
    scene->sprite_cap = max_sprites;
    scene->cmd_cap = (uint32_t)max_cmds_s;
    scene->hitbox_cap = (uint32_t)max_hitboxes;

    scene->viewport = (gpui_rect_f_t){0.0f, 0.0f, viewport_w, viewport_h};
    scene->clip_stack[0] = scene->viewport;
    scene->clip_depth = 1U;
    scene->full_redraw = true;
    return GPUI_OK;
}

gpui_status_t gpui_scene_push_clip(gpui_scene_t *scene, gpui_rect_f_t clip) {
    if (scene == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (scene->clip_depth >= 32U) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    gpui_rect_f_t parent = scene->clip_stack[scene->clip_depth - 1U];
    scene->clip_stack[scene->clip_depth++] = rect_intersect(parent, clip);
    return GPUI_OK;
}

void gpui_scene_pop_clip(gpui_scene_t *scene) {
    if (scene != nullptr && scene->clip_depth > 1U) {
        scene->clip_depth -= 1U;
    }
}

gpui_rect_f_t gpui_scene_current_clip(const gpui_scene_t *scene) {
    if (scene == nullptr || scene->clip_depth == 0U) {
        return (gpui_rect_f_t){0.0f, 0.0f, 0.0f, 0.0f};
    }
    return scene->clip_stack[scene->clip_depth - 1U];
}

gpui_status_t gpui_scene_push_quad(gpui_scene_t *scene, const gpui_quad_t *quad) {
    if (scene == nullptr || quad == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (!rect_is_valid(quad->bounds)) {
        scene->culled_count += 1U;
        return GPUI_OK;
    }
    gpui_rect_f_t clip = gpui_scene_current_clip(scene);
    gpui_rect_f_t vis = rect_intersect(quad->bounds, clip);
    if (rect_is_empty(vis)) {
        scene->culled_count += 1U;
        return GPUI_OK;
    }
    if (scene->quad_count >= scene->quad_cap || scene->cmd_count >= scene->cmd_cap) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint32_t idx = scene->quad_count++;
    gpui_quad_t q = *quad;
    if (!GPUI_ISFINITE(q.corner_radius) || q.corner_radius < 0.0f) { q.corner_radius = 0.0f; }
    if (!GPUI_ISFINITE(q.border_width) || q.border_width < 0.0f) { q.border_width = 0.0f; }
    q.clip = clip;
    q.z_order = scene->next_z_order++;
    scene->quads[idx] = q;

    scene->commands[scene->cmd_count++] = (gpui_scene_cmd_t){
        .kind = GPUI_PRIM_QUAD,
        .index = idx,
        .z_order = q.z_order,
    };
    return GPUI_OK;
}

gpui_status_t gpui_scene_push_shadow(gpui_scene_t *scene, const gpui_shadow_t *shadow) {
    if (scene == nullptr || shadow == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_rect_f_t clip = gpui_scene_current_clip(scene);
    float blur = GPUI_ISFINITE(shadow->blur_radius) && shadow->blur_radius > 1 ? shadow->blur_radius : 1;
    gpui_rect_f_t expanded = {
        .x = shadow->bounds.x + shadow->offset_x - blur,
        .y = shadow->bounds.y + shadow->offset_y - blur,
        .w = shadow->bounds.w + 2.0f * blur,
        .h = shadow->bounds.h + 2.0f * blur,
    };
    if (rect_is_empty(rect_intersect(expanded, clip))) {
        scene->culled_count += 1U;
        return GPUI_OK;
    }
    if (scene->shadow_count >= scene->shadow_cap || scene->cmd_count >= scene->cmd_cap) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint32_t idx = scene->shadow_count++;
    gpui_shadow_t s = *shadow;
    s.clip = clip;
    s.z_order = scene->next_z_order++;
    scene->shadows[idx] = s;

    scene->commands[scene->cmd_count++] = (gpui_scene_cmd_t){
        .kind = GPUI_PRIM_SHADOW,
        .index = idx,
        .z_order = s.z_order,
    };
    return GPUI_OK;
}

gpui_status_t gpui_scene_push_mono_sprite(gpui_scene_t *scene, const gpui_mono_sprite_t *sprite) {
    if (scene == nullptr || sprite == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    gpui_rect_f_t clip = gpui_scene_current_clip(scene);
    if (rect_is_empty(rect_intersect(sprite->bounds, clip))) {
        scene->culled_count += 1U;
        return GPUI_OK;
    }
    if (scene->sprite_count >= scene->sprite_cap || scene->cmd_count >= scene->cmd_cap) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint32_t idx = scene->sprite_count++;
    gpui_mono_sprite_t sp = *sprite;
    sp.clip = clip;
    sp.z_order = scene->next_z_order++;
    scene->sprites[idx] = sp;

    scene->commands[scene->cmd_count++] = (gpui_scene_cmd_t){
        .kind = GPUI_PRIM_MONO_SPRITE,
        .index = idx,
        .z_order = sp.z_order,
    };
    return GPUI_OK;
}

gpui_status_t gpui_scene_push_hitbox(gpui_scene_t *scene, uint64_t id, gpui_rect_f_t bounds, bool opaque) {
    if (scene == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    if (scene->hitbox_count >= scene->hitbox_cap) {
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    gpui_rect_f_t vis = rect_intersect(bounds, gpui_scene_current_clip(scene));
    if (rect_is_empty(vis)) {
        return GPUI_OK;
    }
    scene->hitboxes[scene->hitbox_count++] = (gpui_hitbox_t){
        .id = id,
        .bounds = vis,
        .z_order = scene->next_z_order,
        .opaque = opaque,
    };
    return GPUI_OK;
}

void gpui_scene_add_dirty_rect(gpui_scene_t *scene, gpui_rect_f_t rect) {
    if (scene == nullptr) {
        return;
    }
    gpui_rect_f_t clipped = rect_intersect(rect, scene->viewport);
    if (rect_is_empty(clipped)) {
        return;
    }
    if (scene->dirty_rect_count == 0U) {
        scene->full_redraw = false;
    }
    if (scene->dirty_rect_count < 64U) {
        scene->dirty_rects[scene->dirty_rect_count++] = clipped;
    } else {
        scene->full_redraw = true;
    }
}

void gpui_scene_mark_full_redraw(gpui_scene_t *scene) {
    if (scene != nullptr) {
        scene->full_redraw = true;
        scene->dirty_rect_count = 0U;
    }
}

void gpui_scene_finish(gpui_scene_t *scene) {
    if (scene == nullptr || scene->cmd_count == 0U) {
        return;
    }
    /* Count contiguous primitive-kind batches (preserving exact z-order & alpha blending) */
    uint32_t batches = 1U;
    gpui_prim_kind_t cur_kind = scene->commands[0].kind;
    for (uint32_t i = 1U; i < scene->cmd_count; ++i) {
        if (scene->commands[i].kind != cur_kind) {
            batches += 1U;
            cur_kind = scene->commands[i].kind;
        }
    }
    scene->batch_count = batches;
}

gpui_scene_stats_t gpui_scene_stats(const gpui_scene_t *scene) {
    gpui_scene_stats_t s = {0};
    if (scene != nullptr) {
        s.quad_count = scene->quad_count;
        s.shadow_count = scene->shadow_count;
        s.sprite_count = scene->sprite_count;
        s.culled_count = scene->culled_count;
        s.batch_count = scene->batch_count;
        s.dirty_rect_count = scene->dirty_rect_count;
    }
    return s;
}
