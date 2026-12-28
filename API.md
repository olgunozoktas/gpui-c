# GPUI-C Public API Reference

All public symbols are declared under `include/gpui/*.h` with explicit `GPUI_API` export visibility and C++20 `extern "C"` compatibility (`#include "gpui/gpui.h"`).

## Header Map

| Header | Domain | Key Types & Functions |
|---|---|---|
| `include/gpui/gpui.h` | Umbrella header | Includes all 16 subsystem headers |
| `include/gpui/config.h` | Platform, ABI & checked math | `GPUI_API`, `GPUI_ABI_VERSION`, `gpui_ckd_{add,sub,mul}_size`, `gpui_align_up_checked`, `gpui_abi_version()` |
| `include/gpui/error.h` | Status codes | `gpui_status_t : int32_t`, `gpui_status_string()`, `gpui_error_t` |
| `include/gpui/memory.h` | Allocators & arenas | `gpui_allocator_t`, `gpui_arena_t`, `gpui_frame_arena_t`, `gpui_slab_t`, `gpui_debug_allocator_t`, `gpui_interner_t`, `gpui_time_now_ns()` |
| `include/gpui/handle.h` | Generational handles | `gpui_handle_t`, `gpui_handle_pack/index/gen/tag`, `gpui_slot_map_t` |
| `include/gpui/collections.h` | Data structures & queues | `gpui_swiss_map_t`, `gpui_sparse_set_t`, `gpui_fenwick_t`, `gpui_spsc_queue_t`, `gpui_mpsc_queue_t` |
| `include/gpui/simd.h` | Runtime-dispatched SIMD | `gpui_simd_level_t`, `gpui_simd_ops_t`, `gpui_simd_get()`, `gpui_simd_get_for_level()`, `gpui_rgba8_premultiply()` |
| `include/gpui/reactive.h` | Entities & reactive DAG | `gpui_entity_store_t`, `gpui_reactive_graph_t`, `gpui_reactive_mark_dirty()`, `gpui_reactive_flush()`, `gpui_reactive_epoch()` |
| `include/gpui/layout.h` | SoA Flex/Grid layout | `gpui_layout_engine_t`, `gpui_layout_style_t`, `gpui_layout_add_node()`, `gpui_layout_set_style()`, `gpui_layout_compute()`, `gpui_layout_get_rect()` |
| `include/gpui/text.h` | Text & Piece Table | `gpui_piece_table_t`, `gpui_text_engine_t`, `gpui_text_shape()`, `gpui_text_rasterize_glyph()`, `gpui_text_measure()` |
| `include/gpui/scene.h` | Display list & spatial index | `gpui_scene_t`, `gpui_quad_t`, `gpui_shadow_t`, `gpui_mono_sprite_t`, `gpui_scene_begin/push_*/finish`, `gpui_spatial_build/hit_test` |
| `include/gpui/renderer.h` | Tile SIMD SW + Vulkan probe | `gpui_renderer_t`, `gpui_renderer_create/render/resize/save_png`, `gpui_renderer_simulate_device_loss/recover_device`, `gpui_vulkan_is_available()` |
| `include/gpui/event.h` | Events & keymaps | `gpui_event_queue_t`, `gpui_event_push/pop`, `gpui_keymap_t`, `gpui_keymap_bind/dispatch` |
| `include/gpui/scheduler.h` | Worker pool & idle sleep | `gpui_scheduler_t`, `gpui_scheduler_submit/cancel/wait_idle/sleep_until_event/request_shutdown` |
| `include/gpui/platform.h` | Platform abstraction vtable | `gpui_platform_vtable_t`, `gpui_platform_headless()`, `gpui_platform_x11()` |
| `include/gpui/app.h` | App, Window, Animations | `gpui_app_t`, `gpui_window_t`, `gpui_window_step_frame()`, `gpui_window_paint_text()`, `gpui_ease_eval()`, `gpui_spring_step()` |
| `include/gpui/kit.h` | GPUI-Kit C widgets | `gpui_theme_t`, `gpui_a11y_tree_t`, `gpui_kit_{button,checkbox,switch,slider,progress,badge,tabs,accordion_header,dialog_overlay,toast}`, `gpui_virtual_list_t`, `gpui_data_table_t`, `gpui_code_editor_t`, `gpui_dock_tree_t` |

## Minimal Usage Example

```c
#include "gpui/gpui.h"

static void on_render(gpui_window_t *win, void *ctx) {
    gpui_theme_t *th = (gpui_theme_t *)ctx;
    gpui_widget_ctx_t wctx = {.win = win, .theme = th};
    gpui_kit_badge(&wctx, (gpui_rect_f_t){24.0f, 24.0f, 120.0f, 28.0f},
                   "GPUI-C", th->accent_primary, th->accent_primary_fg);
}

int main(void) {
    gpui_app_config_t cfg = gpui_app_config_default();
    gpui_app_t *app = gpui_app_create(&cfg);
    gpui_window_desc_t wd = {
        .title = "Hello GPUI-C", .width = 800U, .height = 600U,
        .scale_factor = 1.0f, .target_hz = 120U, .platform = GPUI_PLATFORM_HEADLESS,
    };
    gpui_window_t *win = gpui_window_create(app, &wd);
    gpui_theme_t theme = gpui_kit_theme_dark();
    gpui_window_set_render_cb(win, on_render, &theme);
    bool rendered = false;
    (void)gpui_window_step_frame(win, theme.bg_canvas, &rendered);
    (void)gpui_renderer_save_png(gpui_window_renderer(win), "/tmp/hello.png");
    gpui_window_destroy(win);
    gpui_app_destroy(app);
    return 0;
}
```
