#include "gpui/gpui.h"
#include "animated_dashboard_scene.h"

#if defined(__ANDROID__)
#include <android/native_window_jni.h>
#include <jni.h>

extern void gpui_platform_android_set_native_window(void *anative_window, float density);

typedef struct android_app_state {
    gpui_app_t *app;
    gpui_window_t *win;
    gpui_dash_state_t dash;
    bool initialized;
} android_app_state_t;

static android_app_state_t g_state = {0};

static void android_render_cb(gpui_window_t *win, void *ctx) {
    gpui_dash_render(win, ctx);
}

static void android_anim_cb(double dt_sec, uint64_t token, void *ctx, bool *out_changed, bool *out_needs) {
    gpui_dash_step_anim(dt_sec, token, ctx, out_changed, out_needs);
}

JNIEXPORT void JNICALL Java_io_gpui_c_GpuiActivity_nativeOnSurfaceCreated(
    JNIEnv *env, jobject thiz, jobject surface, jint width, jint height, jfloat density) {
    (void)thiz;
    ANativeWindow *nw = ANativeWindow_fromSurface(env, surface);
    gpui_platform_android_set_native_window(nw, density);
    if (!g_state.initialized) {
        gpui_app_config_t cfg = gpui_app_config_default();
        g_state.app = gpui_app_create(&cfg);
        gpui_window_desc_t wd = {
            .title = "GPUI-C Android",
            .width = width > 0 ? (uint32_t)width : 1080U,
            .height = height > 0 ? (uint32_t)height : 1920U,
            .scale_factor = density > 0.0f ? density : 2.0f,
            .target_hz = 60U,
            .platform = GPUI_PLATFORM_ANDROID,
        };
        g_state.win = gpui_window_create(g_state.app, &wd);
        (void)gpui_dash_init(&g_state.dash, gpui_allocator_system());
        gpui_window_set_render_cb(g_state.win, android_render_cb, &g_state.dash);
        gpui_window_set_animation_cb(g_state.win, android_anim_cb, &g_state.dash);
        g_state.initialized = true;
    } else if (g_state.win != nullptr) {
        gpui_event_t ev = {.kind = GPUI_EVENT_SURFACE_RECREATED};
        (void)gpui_window_inject_event(g_state.win, &ev);
    }
    if (nw != nullptr) { ANativeWindow_release(nw); }
}

JNIEXPORT void JNICALL Java_io_gpui_c_GpuiActivity_nativeOnSurfaceDestroyed(JNIEnv *env, jobject thiz) {
    (void)env; (void)thiz;
    gpui_platform_android_set_native_window(nullptr, 1.0f);
    if (g_state.win != nullptr) {
        gpui_event_t ev = {.kind = GPUI_EVENT_SURFACE_LOST};
        (void)gpui_window_inject_event(g_state.win, &ev);
    }
}

JNIEXPORT jboolean JNICALL Java_io_gpui_c_GpuiActivity_nativeStepFrame(
    JNIEnv *env, jobject thiz, jdouble now_sec) {
    (void)env; (void)thiz;
    if (g_state.win == nullptr) { return JNI_FALSE; }
    bool rendered = false, needs = false;
    (void)gpui_window_step_frame_timed(g_state.win, now_sec, 0xFF0C0E13U, &rendered, &needs);
    return needs ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_io_gpui_c_GpuiActivity_nativeOnLifecycle(
    JNIEnv *env, jobject thiz, jint kind) {
    (void)env; (void)thiz;
    if (g_state.win == nullptr) { return; }
    gpui_event_t ev = {.kind = (gpui_event_kind_t)kind};
    (void)gpui_window_inject_event(g_state.win, &ev);
}

JNIEXPORT void JNICALL Java_io_gpui_c_GpuiActivity_nativeOnTouch(
    JNIEnv *env, jobject thiz, jint action, jint pointer_id, jfloat x, jfloat y) {
    (void)env; (void)thiz;
    if (g_state.win == nullptr) { return; }
    gpui_event_t ev = {.x = x, .y = y, .button = (uint8_t)(pointer_id & 0xFF)};
    if (action == 0) { ev.kind = GPUI_EVENT_POINTER_DOWN; }
    else if (action == 1) { ev.kind = GPUI_EVENT_POINTER_UP; }
    else if (action == 2) { ev.kind = GPUI_EVENT_POINTER_MOVE; }
    else { ev.kind = GPUI_EVENT_POINTER_CANCEL; }
    (void)gpui_window_inject_event(g_state.win, &ev);
}
#endif
