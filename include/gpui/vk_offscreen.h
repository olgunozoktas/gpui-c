#ifndef GPUI_VK_OFFSCREEN_H
#define GPUI_VK_OFFSCREEN_H

#include "gpui/scene.h"

GPUI_EXTERN_C_BEGIN

/* Optional Vulkan 1.3 dynamic-rendering target. Use each surface from one thread. */
typedef struct gpui_vk_surface gpui_vk_surface_t;
GPUI_API gpui_vk_surface_t *gpui_vk_surface_create(uint32_t width, uint32_t height);
GPUI_API void gpui_vk_surface_destroy(gpui_vk_surface_t *surface);
GPUI_API const char *gpui_vk_surface_device(const gpui_vk_surface_t *surface);

/* Full redraw on opaque black in scene command order. Supports only opaque,
 * square-cornered, borderless quads with integral bounds and clips. Returns
 * nullptr on error or unsupported input. Tightly packed RGBA8 pixels remain
 * owned by the surface and are valid until the next draw or destruction. */
GPUI_API const uint32_t *gpui_vk_surface_draw(gpui_vk_surface_t *surface, const gpui_scene_t *scene);

/* Execute a separate render pass without image readback. Return false when
 * the queue has no timestamps, the input is unsupported or submission fails. */
GPUI_API bool gpui_vk_surface_profile(gpui_vk_surface_t *surface, const gpui_scene_t *scene, uint64_t *ns);

GPUI_EXTERN_C_END

#endif
