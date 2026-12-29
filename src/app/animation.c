#include "gpui/app.h"

#include <math.h>

float gpui_ease_eval(gpui_easing_t easing, float t) {
    if (!GPUI_ISFINITE(t) || t <= 0.0f) { return 0.0f; }
    if (t >= 1.0f) { return 1.0f; }
    switch (easing) {
        case GPUI_EASE_LINEAR:
            return t;
        case GPUI_EASE_IN_OUT_CUBIC:
            return t < 0.5f ? (4.0f * t * t * t) : (1.0f - powf(-2.0f * t + 2.0f, 3.0f) * 0.5f);
        case GPUI_EASE_OUT_EXPO:
            return 1.0f - powf(2.0f, -10.0f * t);
        case GPUI_EASE_SPRING: {
            float c = 1.70158f;
            float u = t - 1.0f;
            return 1.0f + (c + 1.0f) * u * u * u + c * u * u;
        }
    }
    return t;
}

void gpui_spring_step(gpui_spring_state_t *spring, float dt_sec) {
    if (spring == nullptr || !GPUI_ISFINITE(dt_sec) || dt_sec <= 0.0f || spring->settled) {
        return;
    }
    if (dt_sec > 0.033f) {
        dt_sec = 0.033f;
    }
    float disp = spring->position - spring->target;
    float accel = (-spring->stiffness * disp) - (spring->damping * spring->velocity);
    spring->velocity += accel * dt_sec;
    spring->position += spring->velocity * dt_sec;

    if (fabsf(spring->position - spring->target) < 0.001f && fabsf(spring->velocity) < 0.001f) {
        spring->position = spring->target;
        spring->velocity = 0.0f;
        spring->settled = true;
    }
}
