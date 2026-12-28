#include "gpui/kit.h"

gpui_theme_t gpui_kit_theme_dark(void) {
    gpui_theme_t t = {
        .mode = GPUI_THEME_DARK,
        .bg_canvas = gpui_rgba8(18U, 20U, 26U, 255U),
        .bg_surface = gpui_rgba8(28U, 31U, 41U, 255U),
        .bg_elevated = gpui_rgba8(38U, 42U, 56U, 255U),
        .bg_hover = gpui_rgba8(48U, 54U, 72U, 255U),
        .bg_active = gpui_rgba8(62U, 70U, 92U, 255U),
        .border_subtle = gpui_rgba8(60U, 66U, 84U, 255U),
        .border_focus = gpui_rgba8(96U, 165U, 250U, 255U),
        .text_primary = gpui_rgba8(241U, 245U, 249U, 255U),
        .text_secondary = gpui_rgba8(148U, 163U, 184U, 255U),
        .text_muted = gpui_rgba8(100U, 116U, 139U, 255U),
        .accent_primary = gpui_rgba8(59U, 130U, 246U, 255U),
        .accent_primary_fg = gpui_rgba8(255U, 255U, 255U, 255U),
        .accent_success = gpui_rgba8(34U, 197U, 94U, 255U),
        .accent_warning = gpui_rgba8(245U, 158U, 11U, 255U),
        .accent_danger = gpui_rgba8(239U, 68U, 68U, 255U),
        .radius_sm = 4.0f,
        .radius_md = 8.0f,
        .radius_lg = 12.0f,
        .font_size_sm = 12.0f,
        .font_size_md = 14.0f,
        .font_size_lg = 18.0f,
    };
    return t;
}

gpui_theme_t gpui_kit_theme_light(void) {
    gpui_theme_t t = {
        .mode = GPUI_THEME_LIGHT,
        .bg_canvas = gpui_rgba8(248U, 250U, 252U, 255U),
        .bg_surface = gpui_rgba8(255U, 255U, 255U, 255U),
        .bg_elevated = gpui_rgba8(241U, 245U, 249U, 255U),
        .bg_hover = gpui_rgba8(226U, 232U, 240U, 255U),
        .bg_active = gpui_rgba8(203U, 213U, 225U, 255U),
        .border_subtle = gpui_rgba8(203U, 213U, 225U, 255U),
        .border_focus = gpui_rgba8(37U, 99U, 235U, 255U),
        .text_primary = gpui_rgba8(15U, 23U, 42U, 255U),
        .text_secondary = gpui_rgba8(71U, 85U, 105U, 255U),
        .text_muted = gpui_rgba8(148U, 163U, 184U, 255U),
        .accent_primary = gpui_rgba8(37U, 99U, 235U, 255U),
        .accent_primary_fg = gpui_rgba8(255U, 255U, 255U, 255U),
        .accent_success = gpui_rgba8(22U, 163U, 74U, 255U),
        .accent_warning = gpui_rgba8(217U, 119U, 6U, 255U),
        .accent_danger = gpui_rgba8(220U, 38U, 38U, 255U),
        .radius_sm = 4.0f,
        .radius_md = 8.0f,
        .radius_lg = 12.0f,
        .font_size_sm = 12.0f,
        .font_size_md = 14.0f,
        .font_size_lg = 18.0f,
    };
    return t;
}
