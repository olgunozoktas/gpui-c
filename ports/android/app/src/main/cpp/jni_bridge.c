#include "animated_dashboard_scene.h"
#include "account_host.h"

#if defined(__ANDROID__)
#include <android/native_window_jni.h>
#include <jni.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* One owner per activity. All calls, including accessibility queries, run on the UI thread. */
typedef struct android_app_state {
    gpui_app_t *app;
    gpui_window_t *win;
    union {
        gpui_dash_state_t dash;
        android_account_t account;
    };
    bool form, attached, resumed;
    uint64_t pressed;
    uint64_t revision;
} android_app_state_t;

static android_app_state_t *state(jlong handle) {
    return (android_app_state_t *)(uintptr_t)handle;
}

static void cancel(android_app_state_t *s) {
    if (s->form) {
        android_account_reset(&s->account);
        return;
    }
    s->pressed = 0;
    s->dash.ptr_down = s->dash.ptr_clicked = false;
    s->dash.ptr_x = s->dash.ptr_y = -1;
}

JNIEXPORT jlong JNICALL Java_io_gpui_c_GpuiActivity_nativeCreate(JNIEnv *env, jclass cls, jboolean account) {
    (void)env; (void)cls;
    android_app_state_t *s = calloc(1, sizeof(*s));
    if (!s) return 0;
    s->form = account != JNI_FALSE;
    if (s->form) account_init(&s->account.form);
    gpui_app_config_t cfg = gpui_app_config_default();
    s->app = gpui_app_create(&cfg);
    if (!s->app || (!s->form && gpui_dash_init(&s->dash, gpui_allocator_system()) != GPUI_OK)) {
        gpui_app_destroy(s->app);
        free(s);
        return 0;
    }
    cancel(s);
    return (jlong)(uintptr_t)s;
}

JNIEXPORT void JNICALL Java_io_gpui_c_GpuiActivity_nativeDestroy(JNIEnv *env, jclass cls, jlong handle) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    if (!s) return;
    gpui_window_destroy(s->win);
    if (!s->form) gpui_dash_destroy(&s->dash);
    gpui_app_destroy(s->app);
    free(s);
}

JNIEXPORT jboolean JNICALL Java_io_gpui_c_GpuiActivity_nativeSurface(
    JNIEnv *env, jclass cls, jlong handle, jobject surface, jint width, jint height, jfloat density) {
    (void)cls;
    android_app_state_t *s = state(handle);
    if (!s) return JNI_FALSE;
    cancel(s);
    s->attached = false;
    s->revision = 0;
    if (!surface || width <= 0 || height <= 0 || !isfinite(density) || density <= 0) {
        if (s->win && gpui_window_platform_kind(s->win) == GPUI_PLATFORM_ANDROID) {
            gpui_platform_android_attach(gpui_window_platform_window(s->win), nullptr, 0, 0, 1);
            gpui_event_t ev = {.kind = GPUI_EVENT_SURFACE_LOST};
            (void)gpui_window_inject_event(s->win, &ev);
        }
        if (!s->form) gpui_a11y_begin_frame(&s->dash.a11y);
        return JNI_FALSE;
    }
    uint32_t w = (uint32_t)width, h = (uint32_t)height;
    if (!s->win) {
        gpui_window_desc_t desc = {
            .title = "GPUI-C Android", .width = w, .height = h, .scale_factor = density,
            .target_hz = 60U, .platform = GPUI_PLATFORM_ANDROID,
        };
        s->win = gpui_window_create(s->app, &desc);
        if (!s->win) return JNI_FALSE;
        if (s->form) gpui_window_set_render_cb(s->win, android_account_paint, &s->account);
        else {
            gpui_window_set_render_cb(s->win, gpui_dash_render, &s->dash);
            gpui_window_set_animation_cb(s->win, gpui_dash_step_anim, &s->dash);
        }
    } else if (gpui_window_resize(s->win, w, h, density) != GPUI_OK) return JNI_FALSE;
    if (gpui_window_platform_kind(s->win) != GPUI_PLATFORM_ANDROID) return JNI_FALSE;
    ANativeWindow *nw = ANativeWindow_fromSurface(env, surface);
    if (!nw) return JNI_FALSE;
    bool ok = gpui_platform_android_attach(gpui_window_platform_window(s->win), nw, w, h, density);
    ANativeWindow_release(nw);
    if (!ok) return JNI_FALSE;
    gpui_event_t ev = {.kind = GPUI_EVENT_SURFACE_RECREATED};
    s->attached = gpui_window_inject_event(s->win, &ev) == GPUI_OK;
    return s->attached ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_io_gpui_c_GpuiActivity_nativeStepFrame(
    JNIEnv *env, jclass cls, jlong handle, jdouble now) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    if (!s || !s->win || !s->attached || !s->resumed) return 0;
    bool needs = false, rendered = false, clicked = !s->form && s->dash.ptr_clicked;
    if (gpui_window_step_frame_timed(s->win, now, 0xFF0C0E13U, &rendered, &needs) != GPUI_OK) {
        cancel(s);
        s->revision = 0;
        return 0;
    }
    /* A click can start an animation or change the theme during painting. */
    if (clicked) {
        cancel(s);
        gpui_window_invalidate(s->win);
    }
    gpui_agent_snapshot_t snapshot;
    uint64_t revision = s->revision;
    if (rendered) {
        revision = gpui_window_agent_snapshot(s->win, &snapshot) == GPUI_OK ? snapshot.revision : 0;
        if (s->form && (!revision || !android_account_publish(&s->account, s->win))) {
            android_account_reset(&s->account);
            revision = 0;
        }
    }
    bool changed = revision != s->revision;
    s->revision = revision;
    return ((needs || clicked) ? 1 : 0) | (changed ? 2 : 0) | (revision ? 4 : 0);
}

JNIEXPORT void JNICALL Java_io_gpui_c_GpuiActivity_nativeOnLifecycle(
    JNIEnv *env, jclass cls, jlong handle, jint kind) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    if (!s) return;
    if (kind == GPUI_EVENT_APP_SUSPEND || kind == GPUI_EVENT_APP_RESUME) {
        s->resumed = kind == GPUI_EVENT_APP_RESUME;
        s->revision = 0;
        cancel(s);
    }
    if (!s->win) return;
    gpui_event_t ev = {.kind = (gpui_event_kind_t)kind};
    (void)gpui_window_inject_event(s->win, &ev);
}

static bool actionable(const gpui_a11y_node_t *n) {
    return n && !n->disabled && (n->role == GPUI_A11Y_BUTTON || n->role == GPUI_A11Y_SWITCH);
}

JNIEXPORT jboolean JNICALL Java_io_gpui_c_GpuiActivity_nativeOnTouch(
    JNIEnv *env, jclass cls, jlong handle, jint action, jfloat x, jfloat y) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    if (!s || !s->revision) return JNI_FALSE;
    if (s->form) {
        return android_account_touch(&s->account, s->win, action, x, y) ? JNI_TRUE : JNI_FALSE;
    }
    gpui_dash_state_t *d = &s->dash;
    d->ptr_x = x;
    d->ptr_y = y;
    uint64_t hit = 0;
    for (uint32_t i = 0; i < d->a11y.count; ++i) {
        const gpui_a11y_node_t *n = &d->a11y.nodes[i];
        gpui_rect_f_t r = n->bounds;
        if (actionable(n) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) hit = n->id;
    }
    if (action == 0) {
        s->pressed = hit;
        d->ptr_down = true;
        d->ptr_clicked = false;
    } else if (action == 1) {
        d->ptr_clicked = d->ptr_down && hit && hit == s->pressed;
        d->ptr_down = false;
        s->pressed = 0;
    } else if (action != 2) cancel(s);
    gpui_window_invalidate(s->win);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_io_gpui_c_GpuiActivity_nativeKey(
    JNIEnv *env, jclass cls, jlong handle, jint code, jint scalar, jboolean shift) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    return s && s->revision && s->form &&
           android_account_key(&s->account, s->win, code, scalar, shift != JNI_FALSE)
           ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_io_gpui_c_GpuiActivity_nativeField(JNIEnv *env, jclass cls, jlong handle) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    if (!s || !s->revision || !s->form || !s->account.ready) return 0;
    uint64_t id = gpui_window_focused_id(s->win);
    return id == ACCOUNT_EMAIL || id == ACCOUNT_PASSWORD ? (jint)id : 0;
}

JNIEXPORT jboolean JNICALL Java_io_gpui_c_GpuiActivity_nativeReplace(
    JNIEnv *env, jclass cls, jlong handle, jint field, jint erase, jcharArray text) {
    (void)cls;
    android_app_state_t *s = state(handle);
    if (!s || !s->revision || !s->form || !text || field <= 0) return JNI_FALSE;
    jsize length = (*env)->GetArrayLength(env, text);
    if (length > 127) return JNI_FALSE;
    jchar units[127];
    if (length) (*env)->GetCharArrayRegion(env, text, 0, length, units);
    bool ok = !(*env)->ExceptionCheck(env) &&
              android_account_replace(&s->account, s->win, (uint64_t)field, erase, units, (size_t)length);
    for (jsize i = 0; i < length; ++i) ((volatile jchar *)units)[i] = 0;
    return ok ? JNI_TRUE : JNI_FALSE;
}

/* Map the agent's reserved anonymous labels above the dashboard's positive control IDs. */
static const gpui_a11y_node_t *lookup(android_app_state_t *s, jint id) {
    if (!s || !s->revision || id <= 0 || id == INT32_MAX) return nullptr;
    uint64_t key = id >= INT32_MAX - 512 ? UINT64_MAX - (uint64_t)(INT32_MAX - 1 - id) : (uint64_t)id;
    return gpui_window_agent_find(s->win, key);
}

JNIEXPORT jintArray JNICALL Java_io_gpui_c_GpuiActivity_nativeIds(JNIEnv *env, jclass cls, jlong handle) {
    (void)cls;
    android_app_state_t *s = state(handle);
    jint ids[128];
    jsize count = 0;
    gpui_agent_snapshot_t snapshot = {0};
    if (s && s->revision && s->form &&
        gpui_window_agent_snapshot(s->win, &snapshot) != GPUI_OK) return nullptr;
    if (s && s->revision && !s->form) {
        snapshot.nodes = s->dash.a11y.nodes;
        snapshot.count = s->dash.a11y.count;
    }
    for (uint32_t i = 0; i < snapshot.count && count < 128; ++i) {
        uint64_t id = snapshot.nodes[i].id;
        if (id && id < INT32_MAX - 512) ids[count++] = (jint)id;
        else if (id > UINT64_MAX - 512) ids[count++] = INT32_MAX - 1 - (jint)(UINT64_MAX - id);
    }
    jintArray result = (*env)->NewIntArray(env, count);
    if (result && count) (*env)->SetIntArrayRegion(env, result, 0, count, ids);
    return result;
}

JNIEXPORT jstring JNICALL Java_io_gpui_c_GpuiActivity_nativeNode(
    JNIEnv *env, jclass cls, jlong handle, jint id, jintArray data) {
    (void)cls;
    android_app_state_t *s = state(handle);
    if (!s || id <= 0 || !data || (*env)->GetArrayLength(env, data) < 8) return nullptr;
    const gpui_a11y_node_t *n = lookup(s, id);
    if (!n) return nullptr;
    gpui_rect_f_t r = n->bounds;
    jint values[] = {(jint)floorf(r.x), (jint)floorf(r.y), (jint)ceilf(r.x+r.w), (jint)ceilf(r.y+r.h),
                     n->role, n->disabled, n->checked, n->focused};
    (*env)->SetIntArrayRegion(env, data, 0, 8, values);
    return (*env)->NewStringUTF(env, strcmp(n->label, ">>") == 0 ? "Expand sidebar" : n->label);
}

JNIEXPORT jboolean JNICALL Java_io_gpui_c_GpuiActivity_nativeClick(
    JNIEnv *env, jclass cls, jlong handle, jint id) {
    (void)env; (void)cls;
    android_app_state_t *s = state(handle);
    if (!s || !s->win || id <= 0) return JNI_FALSE;
    const gpui_a11y_node_t *n = lookup(s, id);
    if (s->form) return n && android_account_click(&s->account, s->win, n->id) ? JNI_TRUE : JNI_FALSE;
    if (!actionable(n)) return JNI_FALSE;
    cancel(s);
    s->dash.ptr_x = n->bounds.x + n->bounds.w / 2;
    s->dash.ptr_y = n->bounds.y + n->bounds.h / 2;
    s->dash.ptr_clicked = true;
    gpui_window_invalidate(s->win);
    return JNI_TRUE;
}
#endif
