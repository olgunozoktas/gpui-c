#include "gpui/platform.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <windowsx.h>

typedef struct win32_window_impl {
    HWND hwnd;
    HDC hdc;
    uint32_t width;
    uint32_t height;
    float scale;
    uint32_t *bgra_scratch;
    size_t bgra_cap_pixels;
    gpui_event_t pending_evs[128];
    uint32_t pending_head;
    uint32_t pending_tail;
    uint32_t pending_count;
    gpui_allocator_t backing;
} win32_window_impl_t;

static void win32_enqueue(win32_window_impl_t *w, const gpui_event_t *ev) {
    if (w == nullptr || ev == nullptr || w->pending_count >= 128U) {
        return;
    }
    w->pending_evs[w->pending_tail & 127U] = *ev;
    w->pending_tail += 1U;
    w->pending_count += 1U;
}

static uint8_t win32_current_mods(void) {
    uint8_t m = 0U;
    if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) { m |= GPUI_MOD_SHIFT; }
    if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) { m |= GPUI_MOD_CTRL; }
    if ((GetKeyState(VK_MENU) & 0x8000) != 0) { m |= GPUI_MOD_ALT; }
    return m;
}

static LRESULT CALLBACK gpui_win32_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    win32_window_impl_t *w = (win32_window_impl_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (w == nullptr) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    gpui_event_t ev = {0};
    switch (msg) {
        case WM_CLOSE:
            ev.kind = GPUI_EVENT_WINDOW_CLOSE;
            win32_enqueue(w, &ev);
            return 0;
        case WM_SIZE: {
            uint32_t nw = (uint32_t)LOWORD(lp);
            uint32_t nh = (uint32_t)HIWORD(lp);
            if (wp == SIZE_MINIMIZED) {
                ev.kind = GPUI_EVENT_APP_SUSPEND;
                win32_enqueue(w, &ev);
            } else if (nw > 0U && nh > 0U) {
                w->width = nw;
                w->height = nh;
                ev.kind = GPUI_EVENT_WINDOW_RESIZE;
                ev.width = nw;
                ev.height = nh;
                win32_enqueue(w, &ev);
            }
            return 0;
        }
        case WM_DPICHANGED: {
            uint32_t dpi = (uint32_t)HIWORD(wp);
            if (dpi >= 96U) {
                w->scale = (float)dpi / 96.0f;
            }
            const RECT *suggested = (const RECT *)lp;
            if (suggested != nullptr) {
                SetWindowPos(
                    hwnd, nullptr,
                    suggested->left, suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            ev.kind = GPUI_EVENT_POINTER_MOVE;
            ev.x = (float)GET_X_LPARAM(lp);
            ev.y = (float)GET_Y_LPARAM(lp);
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            SetCapture(hwnd);
            ev.kind = GPUI_EVENT_POINTER_DOWN;
            ev.button = (msg == WM_LBUTTONDOWN) ? 1U : 3U;
            ev.x = (float)GET_X_LPARAM(lp);
            ev.y = (float)GET_Y_LPARAM(lp);
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            ReleaseCapture();
            ev.kind = GPUI_EVENT_POINTER_UP;
            ev.button = (msg == WM_LBUTTONUP) ? 1U : 3U;
            ev.x = (float)GET_X_LPARAM(lp);
            ev.y = (float)GET_Y_LPARAM(lp);
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_MOUSEWHEEL:
            ev.kind = GPUI_EVENT_SCROLL;
            ev.delta_y = -(float)GET_WHEEL_DELTA_WPARAM(wp) / 3.0f;
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_KEYDOWN:
        case WM_KEYUP:
            ev.kind = (msg == WM_KEYDOWN) ? GPUI_EVENT_KEY_DOWN : GPUI_EVENT_KEY_UP;
            ev.key_code = (uint32_t)wp;
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_CHAR: {
            wchar_t wc = (wchar_t)wp;
            char utf8[8] = {0};
            int n = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, utf8, (int)sizeof(utf8), nullptr, nullptr);
            if (n > 0 && n <= (int)sizeof(ev.text)) {
                ev.kind = GPUI_EVENT_TEXT_INPUT;
                memcpy(ev.text, utf8, (size_t)n);
                ev.text_len = (uint8_t)n;
                win32_enqueue(w, &ev);
            }
            return 0;
        }
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            ev.kind = GPUI_EVENT_FOCUS_CHANGE;
            ev.button = (msg == WM_SETFOCUS) ? 1U : 0U;
            win32_enqueue(w, &ev);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool gpui_platform_win32_available(void) {
    return true;
}

static gpui_status_t win32_create(
    const gpui_window_desc_t *desc,
    gpui_allocator_t backing,
    gpui_platform_window_t **out_win) {
    if (desc == nullptr || out_win == nullptr || backing.alloc == nullptr || backing.free == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    HINSTANCE hinst = GetModuleHandleW(nullptr);
    static bool class_reg = false;
    static const wchar_t kClassName[] = L"GpuiCWin32WindowClass";
    if (!class_reg) {
        WNDCLASSEXW wc = {
            .cbSize = sizeof(WNDCLASSEXW),
            .style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW,
            .lpfnWndProc = gpui_win32_wndproc,
            .hInstance = hinst,
            .hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)),
            .lpszClassName = kClassName,
        };
        if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return GPUI_ERR_BACKEND_UNAVAILABLE;
        }
        class_reg = true;
    }

    win32_window_impl_t *w = (win32_window_impl_t *)backing.alloc(
        backing.ctx, sizeof(win32_window_impl_t), alignof(win32_window_impl_t));
    if (w == nullptr) {
        return GPUI_ERR_OUT_OF_MEMORY;
    }
    memset(w, 0, sizeof(*w));
    w->width = desc->width > 0U ? desc->width : 800U;
    w->height = desc->height > 0U ? desc->height : 600U;
    w->scale = desc->scale_factor > 0.0f ? desc->scale_factor : 1.0f;
    w->backing = backing;

    wchar_t wtitle[256] = L"GPUI-C";
    if (desc->title != nullptr && desc->title[0] != '\0') {
        (void)MultiByteToWideChar(CP_UTF8, 0, desc->title, -1, wtitle, 255);
        wtitle[255] = L'\0';
    }

    RECT rc = {0, 0, (LONG)w->width, (LONG)w->height};
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0UL);
    w->hwnd = CreateWindowExW(
        0UL, kClassName, wtitle, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hinst, nullptr);
    if (w->hwnd == nullptr) {
        backing.free(backing.ctx, w, sizeof(win32_window_impl_t));
        return GPUI_ERR_BACKEND_UNAVAILABLE;
    }
    SetWindowLongPtrW(w->hwnd, GWLP_USERDATA, (LONG_PTR)w);
    w->hdc = GetDC(w->hwnd);
    ShowWindow(w->hwnd, SW_SHOWDEFAULT);
    UpdateWindow(w->hwnd);

    *out_win = (gpui_platform_window_t *)w;
    return GPUI_OK;
}

static void win32_destroy(gpui_platform_window_t *win) {
    if (win == nullptr) { return; }
    win32_window_impl_t *w = (win32_window_impl_t *)win;
    gpui_allocator_t b = w->backing;
    if (w->bgra_scratch != nullptr) {
        b.free(b.ctx, w->bgra_scratch, w->bgra_cap_pixels * sizeof(uint32_t));
    }
    if (w->hwnd != nullptr) {
        SetWindowLongPtrW(w->hwnd, GWLP_USERDATA, 0);
        if (w->hdc != nullptr) { ReleaseDC(w->hwnd, w->hdc); }
        DestroyWindow(w->hwnd);
    }
    b.free(b.ctx, w, sizeof(win32_window_impl_t));
}

static gpui_status_t win32_poll(gpui_platform_window_t *win, gpui_event_queue_t *out_queue, uint32_t wait_timeout_ms) {
    if (win == nullptr || out_queue == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    win32_window_impl_t *w = (win32_window_impl_t *)win;
    MSG msg;
    if (wait_timeout_ms > 0U && !PeekMessageW(&msg, nullptr, 0U, 0U, PM_NOREMOVE)) {
        (void)MsgWaitForMultipleObjects(0UL, nullptr, FALSE, wait_timeout_ms, QS_ALLINPUT);
    }
    while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    while (w->pending_count > 0U) {
        gpui_event_t ev = w->pending_evs[w->pending_head & 127U];
        w->pending_head += 1U;
        w->pending_count -= 1U;
        (void)gpui_event_push(out_queue, &ev);
    }
    return GPUI_OK;
}

static gpui_status_t win32_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    win32_window_impl_t *w = (win32_window_impl_t *)win;
    size_t n = 0U, bytes = 0U;
    if (gpui_ckd_mul_size(&n, (size_t)width, (size_t)height) ||
        gpui_ckd_mul_size(&bytes, n, sizeof(uint32_t))) {
        return GPUI_ERR_OVERFLOW;
    }
    if (n > w->bgra_cap_pixels) {
        uint32_t *fresh = (uint32_t *)w->backing.alloc(w->backing.ctx, bytes, GPUI_CACHE_LINE_SIZE);
        if (fresh == nullptr) {
            return GPUI_ERR_OUT_OF_MEMORY;
        }
        if (w->bgra_scratch != nullptr) {
            w->backing.free(w->backing.ctx, w->bgra_scratch, w->bgra_cap_pixels * sizeof(uint32_t));
        }
        w->bgra_scratch = fresh;
        w->bgra_cap_pixels = n;
    }
    for (size_t i = 0U; i < n; ++i) {
        uint32_t p = pixels[i];
        w->bgra_scratch[i] = ((p & 0x000000FFU) << 16U) |
                             (p & 0x0000FF00U) |
                             ((p & 0x00FF0000U) >> 16U) |
                             (p & 0xFF000000U);
    }
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)height; /* Top-down DIB matching GPUI-C origin */
    bmi.bmiHeader.biPlanes = 1U;
    bmi.bmiHeader.biBitCount = 32U;
    bmi.bmiHeader.biCompression = BI_RGB;
    (void)StretchDIBits(
        w->hdc, 0, 0, (int)w->width, (int)w->height,
        0, 0, (int)width, (int)height,
        w->bgra_scratch, &bmi, DIB_RGB_COLORS, SRCCOPY);
    return GPUI_OK;
}

static void win32_get_size(const gpui_platform_window_t *win, uint32_t *out_w, uint32_t *out_h, float *out_scale) {
    if (win == nullptr) { return; }
    const win32_window_impl_t *w = (const win32_window_impl_t *)win;
    if (out_w != nullptr) { *out_w = w->width; }
    if (out_h != nullptr) { *out_h = w->height; }
    if (out_scale != nullptr) { *out_scale = w->scale; }
}

static const gpui_platform_vtable_t kWin32Vtable = {
    .kind = GPUI_PLATFORM_WIN32,
    .name = "Windows Win32 Native Platform",
    .create_window = win32_create,
    .destroy_window = win32_destroy,
    .poll_events = win32_poll,
    .present_rgba8 = win32_present,
    .get_size = win32_get_size,
};

const gpui_platform_vtable_t *gpui_platform_win32(void) {
    return &kWin32Vtable;
}
#else
bool gpui_platform_win32_available(void) {
    return false;
}
const gpui_platform_vtable_t *gpui_platform_win32(void) {
    return gpui_platform_headless();
}
#endif
