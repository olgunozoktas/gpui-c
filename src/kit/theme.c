#include "gpui/kit.h"

static uint32_t rgb(uint32_t hex) {
    return gpui_rgba8((uint8_t)(hex >> 16U), (uint8_t)(hex >> 8U), (uint8_t)hex, 255U);
}

gpui_theme_t gpui_kit_theme_dark(void) {
    gpui_theme_t t = {
        .mode = GPUI_THEME_DARK,
        .bg_canvas = rgb(0x101114U),
        .bg_surface = rgb(0x191A1FU),
        .bg_elevated = rgb(0x23252CU),
        .bg_hover = rgb(0x2B2D36U),
        .bg_active = rgb(0x353844U),
        .border_subtle = rgb(0x35373FU),
        .border_focus = rgb(0xACA5FFU),
        .text_primary = rgb(0xF4F4F6U),
        .text_secondary = rgb(0xB9BBC6U),
        .text_muted = rgb(0x9396A4U),
        .accent_primary = rgb(0x6259D9U),
        .accent_primary_fg = rgb(0xFFFFFFU),
        .accent_success = rgb(0x17805FU),
        .accent_warning = rgb(0xAC630BU),
        .accent_danger = rgb(0xC53E50U),
        .radius_sm = 4.0f,
        .radius_md = 7.0f,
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
        .bg_canvas = rgb(0xF5F6F8U),
        .bg_surface = rgb(0xFFFFFFU),
        .bg_elevated = rgb(0xEFF0F4U),
        .bg_hover = rgb(0xE8E9EEU),
        .bg_active = rgb(0xDDDFE8U),
        .border_subtle = rgb(0xD6D8E0U),
        .border_focus = rgb(0x6559D9U),
        .text_primary = rgb(0x1B1C22U),
        .text_secondary = rgb(0x505362U),
        .text_muted = rgb(0x656977U),
        .accent_primary = rgb(0x574CC9U),
        .accent_primary_fg = rgb(0xFFFFFFU),
        .accent_success = rgb(0x17805FU),
        .accent_warning = rgb(0xAC630BU),
        .accent_danger = rgb(0xC53E50U),
        .radius_sm = 4.0f,
        .radius_md = 7.0f,
        .radius_lg = 12.0f,
        .font_size_sm = 12.0f,
        .font_size_md = 14.0f,
        .font_size_lg = 18.0f,
    };
    return t;
}
