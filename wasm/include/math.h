#ifndef GPUI_WASM_MATH_H
#define GPUI_WASM_MATH_H

#define NAN (__builtin_nanf(""))
#define INFINITY (__builtin_inff())

#define isfinite(x) __builtin_isfinite(x)
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
static inline float fabsf(float x) {
    return __builtin_fabsf(x);
}
static inline double fabs(double x) {
    return __builtin_fabs(x);
}
static inline float sqrtf(float x) {
    return __builtin_sqrtf(x);
}
static inline float floorf(float x) {
    return __builtin_floorf(x);
}
static inline float ceilf(float x) {
    return __builtin_ceilf(x);
}
static inline float fminf(float a, float b) {
    return a < b ? a : b;
}
static inline float fmaxf(float a, float b) {
    return a > b ? a : b;
}
static inline long lroundf(float x) {
    return (long)(x >= 0.0f ? (x + 0.5f) : (x - 0.5f));
}
float exp2f(float x);
float powf(float base, float exp);

#endif
