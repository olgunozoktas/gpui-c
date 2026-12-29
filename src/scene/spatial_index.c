#include "gpui/scene.h"

#include <math.h>
#include <string.h>

/*
 * Flat 8x8 Uniform-Grid Spatial Index allocated directly from the Frame Arena.
 * Zero heap allocations; combines coarse 8x8 spatial bucketing with Z-order descending lookup.
 */
#define GRID_DIM 8U
#define GRID_CELLS (GRID_DIM * GRID_DIM)

struct gpui_spatial_index {
    gpui_rect_f_t world;
    float inv_cell_w;
    float inv_cell_h;
    uint32_t count;
    const gpui_hitbox_t *hitboxes;
    uint32_t cell_offsets[GRID_CELLS + 1U];
    uint32_t *cell_entries;
};

static uint32_t coord_to_cell(float coord, float origin, float inv_cell) {
    if (!GPUI_ISFINITE(coord)) { return 0U; }
    float f = (coord - origin) * inv_cell;
    if (!GPUI_ISFINITE(f) || f <= 0.0f) { return 0U; }
    if (f >= (float)(GRID_DIM - 1U)) { return GRID_DIM - 1U; }
    return (uint32_t)f;
}

gpui_spatial_index_t *gpui_spatial_build(
    gpui_arena_t *frame_arena,
    const gpui_hitbox_t *hitboxes,
    uint32_t count,
    gpui_rect_f_t world_bounds) {
    if (frame_arena == nullptr ||
        !GPUI_ISFINITE(world_bounds.x) || !GPUI_ISFINITE(world_bounds.y) ||
        !GPUI_ISFINITE(world_bounds.w) || !GPUI_ISFINITE(world_bounds.h) ||
        world_bounds.w <= 0.0f || world_bounds.h <= 0.0f) {
        return nullptr;
    }
    gpui_spatial_index_t *idx = (gpui_spatial_index_t *)gpui_arena_calloc(
        frame_arena, 1U, sizeof(gpui_spatial_index_t), alignof(gpui_spatial_index_t));
    if (idx == nullptr) {
        return nullptr;
    }
    idx->world = world_bounds;
    idx->inv_cell_w = (float)GRID_DIM / world_bounds.w;
    idx->inv_cell_h = (float)GRID_DIM / world_bounds.h;
    idx->count = count;
    idx->hitboxes = hitboxes;

    if (count == 0U || hitboxes == nullptr) {
        return idx;
    }

    uint32_t counts[GRID_CELLS] = {0};
    for (uint32_t i = 0U; i < count; ++i) {
        gpui_rect_f_t b = hitboxes[i].bounds;
        if (!GPUI_ISFINITE(b.x) || !GPUI_ISFINITE(b.y) || !GPUI_ISFINITE(b.w) || !GPUI_ISFINITE(b.h) || b.w <= 0.0f || b.h <= 0.0f) {
            continue;
        }
        uint32_t x0 = coord_to_cell(b.x, world_bounds.x, idx->inv_cell_w);
        uint32_t y0 = coord_to_cell(b.y, world_bounds.y, idx->inv_cell_h);
        uint32_t x1 = coord_to_cell(b.x + b.w, world_bounds.x, idx->inv_cell_w);
        uint32_t y1 = coord_to_cell(b.y + b.h, world_bounds.y, idx->inv_cell_h);
        for (uint32_t cy = y0; cy <= y1; ++cy) {
            for (uint32_t cx = x0; cx <= x1; ++cx) {
                counts[cy * GRID_DIM + cx] += 1U;
            }
        }
    }

    size_t total_refs = 0U;
    for (uint32_t c = 0U; c < GRID_CELLS; ++c) {
        idx->cell_offsets[c] = (uint32_t)total_refs;
        if (gpui_ckd_add_size(&total_refs, total_refs, counts[c]) || total_refs > UINT32_MAX) {
            return nullptr;
        }
    }
    idx->cell_offsets[GRID_CELLS] = (uint32_t)total_refs;

    if (total_refs == 0U) {
        return idx;
    }

    size_t ref_bytes = 0U;
    if (gpui_ckd_mul_size(&ref_bytes, total_refs, sizeof(uint32_t))) {
        return nullptr;
    }
    idx->cell_entries = (uint32_t *)gpui_arena_alloc(frame_arena, ref_bytes, alignof(uint32_t));
    if (idx->cell_entries == nullptr) {
        return nullptr;
    }

    uint32_t write_pos[GRID_CELLS];
    memcpy(write_pos, idx->cell_offsets, GRID_CELLS * sizeof(uint32_t));
    for (uint32_t i = 0U; i < count; ++i) {
        gpui_rect_f_t b = hitboxes[i].bounds;
        if (!GPUI_ISFINITE(b.x) || !GPUI_ISFINITE(b.y) || !GPUI_ISFINITE(b.w) || !GPUI_ISFINITE(b.h) || b.w <= 0.0f || b.h <= 0.0f) {
            continue;
        }
        uint32_t x0 = coord_to_cell(b.x, world_bounds.x, idx->inv_cell_w);
        uint32_t y0 = coord_to_cell(b.y, world_bounds.y, idx->inv_cell_h);
        uint32_t x1 = coord_to_cell(b.x + b.w, world_bounds.x, idx->inv_cell_w);
        uint32_t y1 = coord_to_cell(b.y + b.h, world_bounds.y, idx->inv_cell_h);
        for (uint32_t cy = y0; cy <= y1; ++cy) {
            for (uint32_t cx = x0; cx <= x1; ++cx) {
                uint32_t cell = cy * GRID_DIM + cx;
                idx->cell_entries[write_pos[cell]++] = i;
            }
        }
    }
    return idx;
}

uint32_t gpui_spatial_hit_test(
    const gpui_spatial_index_t *idx,
    float px,
    float py,
    uint64_t *out_ids,
    uint32_t max_out) {
    if (idx == nullptr || idx->count == 0U || idx->cell_entries == nullptr ||
        out_ids == nullptr || max_out == 0U || !GPUI_ISFINITE(px) || !GPUI_ISFINITE(py)) {
        return 0U;
    }
    if (px < idx->world.x || py < idx->world.y ||
        px >= idx->world.x + idx->world.w || py >= idx->world.y + idx->world.h) {
        return 0U;
    }
    uint32_t cx = coord_to_cell(px, idx->world.x, idx->inv_cell_w);
    uint32_t cy = coord_to_cell(py, idx->world.y, idx->inv_cell_h);
    uint32_t cell = cy * GRID_DIM + cx;
    uint32_t start = idx->cell_offsets[cell];
    uint32_t end = idx->cell_offsets[cell + 1U];

    uint32_t found = 0U;
    /* Iterate backwards (descending z_order since hitboxes are pushed in paint order) */
    for (uint32_t k = end; k > start && found < max_out; --k) {
        const gpui_hitbox_t *hb = &idx->hitboxes[idx->cell_entries[k - 1U]];
        if (px >= hb->bounds.x && px < hb->bounds.x + hb->bounds.w &&
            py >= hb->bounds.y && py < hb->bounds.y + hb->bounds.h) {
            out_ids[found++] = hb->id;
            if (hb->opaque) {
                break;
            }
        }
    }
    return found;
}
