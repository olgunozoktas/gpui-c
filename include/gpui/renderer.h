#ifndef GPUI_RENDERER_H
#define GPUI_RENDERER_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"
#include "gpui/scene.h"

GPUI_EXTERN_C_BEGIN

typedef enum gpui_backend_kind : uint8_t {
    GPUI_BACKEND_AUTO = 0U,
    GPUI_BACKEND_SOFTWARE_SIMD = 1U,
    GPUI_BACKEND_VULKAN = 2U
} gpui_backend_kind_t;

typedef struct gpui_render_stats {
    uint64_t frames_rendered;
    uint32_t last_draw_calls;
    uint32_t last_tiles_drawn;
    uint32_t last_tiles_skipped;
    uint64_t last_pixels_shaded;
    double last_render_ms;
    gpui_backend_kind_t active_backend;
    char backend_name[96];
} gpui_render_stats_t;

typedef struct gpui_renderer gpui_renderer_t;

GPUI_API gpui_renderer_t *gpui_renderer_create(
    gpui_backend_kind_t preferred_backend,
    uint32_t width,
    uint32_t height,
    gpui_allocator_t backing);
GPUI_API void gpui_renderer_destroy(gpui_renderer_t *r);

GPUI_API gpui_status_t gpui_renderer_resize(gpui_renderer_t *r, uint32_t width, uint32_t height);

/* Renders scene using optional monochrome glyph atlas (A8 pixels) */
GPUI_API gpui_status_t gpui_renderer_render(
    gpui_renderer_t *r,
    const gpui_scene_t *scene,
    uint32_t clear_rgba,
    const uint8_t *glyph_atlas,
    uint32_t atlas_w,
    uint32_t atlas_h);

/* Device loss simulation & recovery (matches FrameSyncGpuLifecycle.tla) */
GPUI_API gpui_status_t gpui_renderer_simulate_device_loss(gpui_renderer_t *r);
GPUI_API gpui_status_t gpui_renderer_recover_device(gpui_renderer_t *r);

/* Framebuffer access & golden image visual regression helpers */
GPUI_API const uint32_t *gpui_renderer_framebuffer(const gpui_renderer_t *r, uint32_t *out_w, uint32_t *out_h);
GPUI_API gpui_status_t gpui_renderer_save_png(const gpui_renderer_t *r, const char *filepath);
GPUI_API uint64_t gpui_renderer_framebuffer_hash(const gpui_renderer_t *r);
GPUI_API gpui_render_stats_t gpui_renderer_stats(const gpui_renderer_t *r);

/* Pixel diff metric: returns number of differing pixels exceeding channel_tolerance */
GPUI_API uint64_t gpui_framebuffer_diff(
    const uint32_t *a,
    const uint32_t *b,
    uint32_t width,
    uint32_t height,
    uint8_t channel_tolerance);

/* Vulkan probe utility (checks if Vulkan 1.x ICD/device is actually available at runtime) */
GPUI_API bool gpui_vulkan_is_available(char *out_device_name, size_t name_cap);

GPUI_EXTERN_C_END

#endif /* GPUI_RENDERER_H */
