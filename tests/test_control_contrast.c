#include "gpui/gpui.h"
#include "test_framework.h"

enum { IDLE, HOVER, DOWN };
typedef struct sample {
    gpui_theme_t theme;
    bool custom;
    int state;
    float fraction;
} sample_t;

static const gpui_rect_f_t boxes[] = {
    {16, 4, 160, 24}, {16, 36, 160, 24}, {16, 68, 160, 24}, {16, 104, 160, 8}
};

static void paint(gpui_window_t *win, void *data) {
    sample_t *s = data;
    gpui_widget_ctx_t ctx = {.win=win, .theme=&s->theme, .pointer_down=s->state == DOWN};
    // Give each control its own pointer so a single frame captures the same state.
    for (unsigned i = 0; i < 2; ++i) {
        bool on = i == 1;
        ctx.pointer_x = s->state == IDLE ? 0 : 36;
        ctx.pointer_y = boxes[i].y + 12;
        (void)gpui_kit_switch(&ctx, i + 1, boxes[i], "Switch", &on);
    }
    ctx.pointer_x = s->state == IDLE ? 0 : 16 + 160 * s->fraction;
    ctx.pointer_y = 80;
    float value = s->fraction;
    (void)gpui_kit_slider(&ctx, 3, boxes[2], 0, 1, &value);
    gpui_kit_progress(&ctx, 4, boxes[3], s->fraction);
}

static double linear(uint32_t channel) {
    double v = (channel & 255U) / 255.0;
    return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
}

static double luminance(uint32_t rgba) {
    return 0.2126 * linear(rgba) + 0.7152 * linear(rgba >> 8) + 0.0722 * linear(rgba >> 16);
}

static double contrast(uint32_t a, uint32_t b) {
    double x = luminance(a), y = luminance(b);
    return (fmax(x, y) + 0.05) / (fmin(x, y) + 0.05);
}

static bool same_rect(gpui_rect_f_t a, gpui_rect_f_t b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static bool painted_quad(const gpui_scene_t *scene, gpui_rect_f_t bounds, uint32_t color) {
    for (uint32_t i = 0; i < scene->quad_count; ++i) {
        const gpui_quad_t *q = &scene->quads[i];
        if (same_rect(q->bounds, bounds) && q->bg_rgba == color) return true;
    }
    return false;
}

static void check_frame(gpui_window_t *win, sample_t *s, bool elevated) {
    uint32_t surface = elevated ? s->theme.bg_elevated : s->theme.bg_surface;
    bool painted = false;
    gpui_window_invalidate(win);
    TEST_ASSERT(gpui_window_step_frame(win, surface, &painted) == GPUI_OK && painted);
    const gpui_scene_t *scene = gpui_window_scene(win);
    TEST_ASSERT(scene->hitbox_count == 3);
    const gpui_a11y_role_t roles[] = {GPUI_A11Y_SWITCH, GPUI_A11Y_SWITCH, GPUI_A11Y_SLIDER, GPUI_A11Y_PROGRESS};
    const unsigned toggle = GPUI_AGENT_CLICK | GPUI_AGENT_FOCUS | GPUI_AGENT_SET_CHECKED;
    const unsigned actions[] = {toggle, toggle, GPUI_AGENT_SET_VALUE | GPUI_AGENT_FOCUS, 0};
    for (unsigned i = 0; i < 4; ++i) {
        const gpui_a11y_node_t *node = gpui_window_agent_find(win, i + 1);
        TEST_ASSERT(node && node->id == i + 1 && node->role == roles[i]);
        TEST_ASSERT(same_rect(node->bounds, boxes[i]));
        TEST_ASSERT(gpui_window_agent_actions(win, i + 1) == actions[i]);
        if (i < 2) TEST_ASSERT(node->checked == (i == 1));
        else TEST_ASSERT(node->value_num == s->fraction);
        if (i < 3) {
            TEST_ASSERT(scene->hitboxes[i].id == i + 1);
            TEST_ASSERT(same_rect(scene->hitboxes[i].bounds, boxes[i]));
        }
    }

    // Opaque interiors away from rounded edges, slider knob and focus ring.
    const uint32_t ys[] = {16, 48, 80, 108};
    double ratios[4], surface_min = (double)INFINITY;
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t left, right;
        TEST_ASSERT(gpui_window_agent_pixel(win, i < 2 ? 27 : 56, ys[i], &left) == GPUI_OK);
        TEST_ASSERT(gpui_window_agent_pixel(win, i < 2 ? 45 : 136, ys[i], &right) == GPUI_OK);
        if (i < 2) {
            float width = s->state == DOWN ? 19 : 16;
            gpui_rect_f_t track = {16, boxes[i].y + 1, 40, 22};
            gpui_rect_f_t thumb = {i == 0 ? 19 : 53 - width, track.y + 3, width, 16};
            TEST_ASSERT(painted_quad(scene, track, i == 0 ? right : left));
            TEST_ASSERT(painted_quad(scene, thumb, i == 0 ? left : right));
            uint32_t track_color = i == 0 ? right : left;
            surface_min = fmin(surface_min, contrast(track_color, surface));
            if (s->custom) {
                TEST_ASSERT(track_color == (i == 0 ? s->theme.text_muted : s->theme.accent_primary));
                TEST_ASSERT((i == 0 ? left : right) == s->theme.accent_primary_fg);
            }
        } else {
            gpui_rect_f_t bar = i == 2 ? (gpui_rect_f_t){16, 78, 160, 4} : boxes[i];
            if (s->fraction < 1) TEST_ASSERT(painted_quad(scene, bar, right));
            bar.w *= s->fraction;
            if (bar.w > 0) TEST_ASSERT(painted_quad(scene, bar, left));
            if (s->fraction != 0.5f) TEST_ASSERT(left == right);
            surface_min = fmin(surface_min, fmin(contrast(left, surface), contrast(right, surface)));
            if (s->custom) {
                TEST_ASSERT(left == s->theme.accent_primary);
                TEST_ASSERT(right == s->theme.border_subtle);
            }
        }
        ratios[i] = contrast(left, right);
    }
    if (s->custom) return;
    if (s->fraction == 0.5f) {
        const char *states[] = {"idle", "hover", "down"};
        printf("%s %s %s: off %.3f on %.3f slider %.3f progress %.3f min vs surface %.3f\n",
               s->theme.mode == GPUI_THEME_DARK ? "dark" : "light",
               elevated ? "elevated" : "surface", states[s->state],
               ratios[0], ratios[1], ratios[2], ratios[3], surface_min);
        for (unsigned i = 0; i < 4; ++i) TEST_ASSERT(ratios[i] >= 3.0);
    }
    TEST_ASSERT(surface_min >= 3.0);
}

static void control_contrast(void) {
    gpui_app_t *app = gpui_app_create(nullptr);
    TEST_ASSERT(app);
    gpui_window_desc_t desc = {.title="contrast", .width=192, .height=120, .scale_factor=1,
                               .target_hz=60, .platform=GPUI_PLATFORM_HEADLESS};
    gpui_window_t *win = gpui_window_create(app, &desc);
    TEST_ASSERT(win);
    sample_t s = {0};
    gpui_window_set_render_cb(win, paint, &s);
    for (int dark = 0; dark <= 1; ++dark) {
        s.theme = dark ? gpui_kit_theme_dark() : gpui_kit_theme_light();
        for (int elevated = 0; elevated <= 1; ++elevated) {
            s.state = IDLE;
            s.fraction = 0;
            check_frame(win, &s, elevated);
            s.fraction = 1;
            check_frame(win, &s, elevated);
            s.fraction = 0.5f;
            for (s.state = IDLE; s.state <= DOWN; ++s.state) check_frame(win, &s, elevated);
        }
    }
    // Custom palette choices remain under application control.
    s.state = IDLE;
    s.custom = true;
    s.theme.accent_primary = gpui_rgba8(64, 100, 142, 255);
    s.theme.accent_primary_fg = gpui_rgba8(244, 241, 239, 255);
    s.theme.text_muted = gpui_rgba8(160, 163, 167, 255);
    s.theme.border_subtle = gpui_rgba8(42, 54, 64, 255);
    check_frame(win, &s, false);
    gpui_window_destroy(win);
    gpui_app_destroy(app);
}

int main(void) {
    RUN_TEST(control_contrast);
    TEST_SUMMARY();
}
