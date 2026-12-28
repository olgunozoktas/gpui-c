#ifndef GPUI_SCENE_H
#define GPUI_SCENE_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"
#include "gpui/simd.h"

GPUI_EXTERN_C_BEGIN

typedef enum gpui_prim_kind : uint8_t {
    GPUI_PRIM_QUAD = 0U,
    GPUI_PRIM_SHADOW = 1U,
    GPUI_PRIM_UNDERLINE = 2U,
    GPUI_PRIM_MONO_SPRITE = 3U,
    GPUI_PRIM_POLY_SPRITE = 4U
} gpui_prim_kind_t;

typedef struct gpui_quad {
    gpui_rect_f_t bounds;
    gpui_rect_f_t clip;
    uint32_t bg_rgba;      /* straight RGBA8; premultiplied internally by renderer */
    uint32_t border_rgba;
    float corner_radius;
    float border_width;
    uint32_t z_order;
} gpui_quad_t;

typedef struct gpui_shadow {
    gpui_rect_f_t bounds;
    gpui_rect_f_t clip;
    uint32_t color_rgba;
    float corner_radius;
    float blur_radius;
    float offset_x;
    float offset_y;
    uint32_t z_order;
} gpui_shadow_t;

typedef struct gpui_mono_sprite {
    gpui_rect_f_t bounds;
    gpui_rect_f_t clip;
    uint16_t atlas_x;
    uint16_t atlas_y;
    uint16_t atlas_w;
    uint16_t atlas_h;
    uint32_t color_rgba;
    uint32_t z_order;
} gpui_mono_sprite_t;

typedef struct gpui_scene_cmd {
    gpui_prim_kind_t kind;
    uint32_t index; /* Index into the typed primitive array */
    uint32_t z_order;
} gpui_scene_cmd_t;

typedef struct gpui_hitbox {
    uint64_t id;
    gpui_rect_f_t bounds;
    uint32_t z_order;
    bool opaque;
} gpui_hitbox_t;

typedef struct gpui_scene_stats {
    uint32_t quad_count;
    uint32_t shadow_count;
    uint32_t sprite_count;
    uint32_t culled_count;
    uint32_t batch_count;
    uint32_t dirty_rect_count;
} gpui_scene_stats_t;

typedef struct gpui_scene {
    gpui_quad_t *quads;
    uint32_t quad_count;
    uint32_t quad_cap;

    gpui_shadow_t *shadows;
    uint32_t shadow_count;
    uint32_t shadow_cap;

    gpui_mono_sprite_t *sprites;
    uint32_t sprite_count;
    uint32_t sprite_cap;

    gpui_scene_cmd_t *commands;
    uint32_t cmd_count;
    uint32_t cmd_cap;

    gpui_hitbox_t *hitboxes;
    uint32_t hitbox_count;
    uint32_t hitbox_cap;

    gpui_rect_f_t clip_stack[32];
    uint32_t clip_depth;
    gpui_rect_f_t viewport;

    gpui_rect_f_t dirty_rects[64];
    uint32_t dirty_rect_count;
    bool full_redraw;

    uint32_t next_z_order;
    uint32_t culled_count;
    uint32_t batch_count;
} gpui_scene_t;

/* Allocates scene arrays directly from frame arena (0 heap allocs in steady state!) */
GPUI_API gpui_status_t gpui_scene_begin(
    gpui_scene_t *scene,
    gpui_arena_t *frame_arena,
    float viewport_w,
    float viewport_h,
    uint32_t max_quads,
    uint32_t max_sprites);

GPUI_API gpui_status_t gpui_scene_push_clip(gpui_scene_t *scene, gpui_rect_f_t clip);
GPUI_API void gpui_scene_pop_clip(gpui_scene_t *scene);
GPUI_API gpui_rect_f_t gpui_scene_current_clip(const gpui_scene_t *scene);

GPUI_API gpui_status_t gpui_scene_push_quad(gpui_scene_t *scene, const gpui_quad_t *quad);
GPUI_API gpui_status_t gpui_scene_push_shadow(gpui_scene_t *scene, const gpui_shadow_t *shadow);
GPUI_API gpui_status_t gpui_scene_push_mono_sprite(gpui_scene_t *scene, const gpui_mono_sprite_t *sprite);
GPUI_API gpui_status_t gpui_scene_push_hitbox(gpui_scene_t *scene, uint64_t id, gpui_rect_f_t bounds, bool opaque);

GPUI_API void gpui_scene_add_dirty_rect(gpui_scene_t *scene, gpui_rect_f_t rect);
GPUI_API void gpui_scene_mark_full_redraw(gpui_scene_t *scene);
GPUI_API void gpui_scene_finish(gpui_scene_t *scene);
GPUI_API gpui_scene_stats_t gpui_scene_stats(const gpui_scene_t *scene);

/* =========================================================================
 * Quadtree / Spatial Hit-Testing Index (Z-order aware)
 * ========================================================================= */
typedef struct gpui_spatial_index gpui_spatial_index_t;

GPUI_API gpui_spatial_index_t *gpui_spatial_build(
    gpui_arena_t *frame_arena,
    const gpui_hitbox_t *hitboxes,
    uint32_t count,
    gpui_rect_f_t world_bounds);

/* Returns topmost hitbox IDs at (px, py) sorted descending by z_order */
GPUI_API uint32_t gpui_spatial_hit_test(
    const gpui_spatial_index_t *idx,
    float px,
    float py,
    uint64_t *out_ids,
    uint32_t max_out);

GPUI_EXTERN_C_END

#endif /* GPUI_SCENE_H */
