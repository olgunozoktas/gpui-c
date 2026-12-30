/* Linux-only stand-in for the NDK buffer and reference lifetime. */
#pragma once
#include <stdint.h>
#include <stdlib.h>

typedef struct ANativeWindow { int refs; } ANativeWindow;
typedef struct { int32_t width, height, stride; void *bits; } ANativeWindow_Buffer;
#define WINDOW_FORMAT_RGBA_8888 1

static inline int ANativeWindow_setBuffersGeometry(ANativeWindow *window, int w, int h, int format) {
    return !window || w || h || format != WINDOW_FORMAT_RGBA_8888;
}

static inline void ANativeWindow_acquire(ANativeWindow *window) {
    ++window->refs;
}

static inline void ANativeWindow_release(ANativeWindow *window) {
    if (window->refs <= 0) abort();
    --window->refs;
}

static inline int ANativeWindow_lock(ANativeWindow *window, ANativeWindow_Buffer *dest, void *dirty) {
    static uint32_t pixels[800*720];
    if (window->refs != 1 || dirty) abort();
    *dest = (ANativeWindow_Buffer){800, 720, 800, pixels};
    return 0;
}

static inline int ANativeWindow_unlockAndPost(ANativeWindow *window) {
    return window->refs != 1;
}
