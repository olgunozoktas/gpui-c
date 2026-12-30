#ifndef GPUI_PLATFORM_H
#define GPUI_PLATFORM_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/event.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

typedef enum gpui_platform_kind : uint8_t {
    GPUI_PLATFORM_HEADLESS = 0U,
    GPUI_PLATFORM_LINUX_X11 = 1U,
    GPUI_PLATFORM_LINUX_WAYLAND = 2U,
    GPUI_PLATFORM_WEB = 3U,
    GPUI_PLATFORM_WIN32 = 4U,
    GPUI_PLATFORM_MACOS = 5U,
    GPUI_PLATFORM_ANDROID = 6U,
    GPUI_PLATFORM_IOS = 7U,
    GPUI_PLATFORM_AUTO = 255U
} gpui_platform_kind_t;

typedef struct gpui_window_desc {
    const char *title;
    uint32_t width;
    uint32_t height;
    float scale_factor; /* DPI fractional scaling (e.g. 1.0, 1.25, 1.5, 2.0) */
    uint32_t target_hz; /* 60, 120, 144, 165, 240, 360 */
    gpui_platform_kind_t platform;
} gpui_window_desc_t;

typedef struct gpui_platform_window gpui_platform_window_t;

typedef struct gpui_platform_vtable {
    gpui_platform_kind_t kind;
    const char *name;
    gpui_status_t (*create_window)(const gpui_window_desc_t *desc, gpui_allocator_t backing, gpui_platform_window_t **out_win);
    void (*destroy_window)(gpui_platform_window_t *win);
    gpui_status_t (*poll_events)(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms);
    gpui_status_t (*present_rgba8)(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t w, uint32_t h);
    void (*get_size)(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale);
} gpui_platform_vtable_t;

GPUI_API const gpui_platform_vtable_t *gpui_platform_headless(void);
GPUI_API const gpui_platform_vtable_t *gpui_platform_x11(void);
GPUI_API bool gpui_platform_x11_available(void);
GPUI_API const gpui_platform_vtable_t *gpui_platform_wayland(void);
GPUI_API bool gpui_platform_wayland_available(void);
GPUI_API const gpui_platform_vtable_t *gpui_platform_win32(void);
GPUI_API bool gpui_platform_win32_available(void);
GPUI_API const gpui_platform_vtable_t *gpui_platform_macos(void);
GPUI_API bool gpui_platform_macos_available(void);
GPUI_API const gpui_platform_vtable_t *gpui_platform_android(void);
GPUI_API bool gpui_platform_android_available(void);
#if defined(__ANDROID__)
struct ANativeWindow;
/* Retains one surface reference until replacement, detach or destroy. */
GPUI_API bool gpui_platform_android_attach(gpui_platform_window_t *win, struct ANativeWindow *surface,
                                           uint32_t width, uint32_t height, float density);
#endif
GPUI_API const gpui_platform_vtable_t *gpui_platform_ios(void);
GPUI_API bool gpui_platform_ios_available(void);
GPUI_API const gpui_platform_vtable_t *gpui_platform_web(void);
GPUI_API gpui_status_t gpui_platform_web_push_event(gpui_platform_window_t *win, const gpui_event_t *ev);
GPUI_API const uint32_t *gpui_platform_web_last_fb(
    const gpui_platform_window_t *win,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_present_count);

GPUI_EXTERN_C_END

#endif /* GPUI_PLATFORM_H */
