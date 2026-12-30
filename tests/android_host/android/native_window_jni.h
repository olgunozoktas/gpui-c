#pragma once
#include "native_window.h"
#include "jni.h"

static inline ANativeWindow *ANativeWindow_fromSurface(JNIEnv *env, jobject obj) {
    static ANativeWindow surface;
    if (!env || !obj) return NULL;
    ANativeWindow_acquire(&surface);
    return &surface;
}
