#include "gpui/platform.h"

#if !defined(__APPLE__)
bool gpui_platform_macos_available(void) {
    return false;
}

const gpui_platform_vtable_t *gpui_platform_macos(void) {
    return gpui_platform_headless();
}

bool gpui_platform_ios_available(void) {
    return false;
}

const gpui_platform_vtable_t *gpui_platform_ios(void) {
    return gpui_platform_headless();
}
#endif
