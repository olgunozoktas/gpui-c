#include "gpui/platform.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include "bgra_rows.h"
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
    uint32_t cached_width, cached_height; /* Zero until a successful full blit. */
    wchar_t high_surrogate;
    bool minimized, input_lost, close_pending, captured;
    gpui_event_t pending_evs[512];
    uint32_t pending_head;
    uint32_t pending_tail;
    uint32_t pending_count;
    gpui_allocator_t backing;
} win32_window_impl_t;

static void win32_enqueue(win32_window_impl_t *w, const gpui_event_t *ev) {
    if (w->input_lost || w->close_pending) return;
    if ((ev->kind == GPUI_EVENT_POINTER_MOVE || ev->kind == GPUI_EVENT_WINDOW_RESIZE) &&
        w->pending_count &&
        w->pending_evs[(w->pending_tail - 1U) & 511U].kind == ev->kind) {
        w->pending_evs[(w->pending_tail - 1U) & 511U] = *ev;
        return;
    }
    if (w->pending_count >= 512U) {
        /* A partial edit followed by submit must never reach the host. */
        w->input_lost = true;
        return;
    }
    w->pending_evs[w->pending_tail & 511U] = *ev;
    w->pending_tail += 1U;
    w->pending_count += 1U;
}

static uint8_t win32_current_mods(void) {
    uint8_t m = 0U;
    if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) { m |= GPUI_MOD_SHIFT; }
    if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) { m |= GPUI_MOD_CTRL; }
    if ((GetKeyState(VK_MENU) & 0x8000) != 0) { m |= GPUI_MOD_ALT; }
    if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) m |= GPUI_MOD_SUPER;
    return m;
}

/* A Unicode window receives UTF-16 code units. Keep only an unfinished
 * high surrogate across calls, including across separate frame polls. */
static void win32_char(win32_window_impl_t *w, wchar_t wc, unsigned repeats) {
    wchar_t pair[2] = {w->high_surrogate, wc};
    w->high_surrogate = 0;
    if (wc >= 0xd800 && wc <= 0xdbff) {
        w->high_surrogate = wc;
        return;
    }
    bool low = wc >= 0xdc00 && wc <= 0xdfff;
    if ((low && !pair[0]) || wc < 32 || (wc >= 127 && wc < 160)) return;
    gpui_event_t ev = {.kind = GPUI_EVENT_TEXT_INPUT, .modifiers = win32_current_mods()};
    /* Windows layouts can represent AltGr as Ctrl+Right Alt. */
    if ((ev.modifiers & GPUI_MOD_SUPER) ||
        ((ev.modifiers & GPUI_MOD_CTRL) && !(GetKeyState(VK_RMENU) & 0x8000))) return;
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, low ? pair : pair + 1,
                                low ? 2 : 1, ev.text, (int)sizeof(ev.text), nullptr, nullptr);
    if (n <= 0) return;
    ev.text_len = (uint8_t)n;
    for (unsigned i = 0; i < repeats && !w->input_lost; ++i) win32_enqueue(w, &ev);
}

/* Use a top-down subimage so the source origin is always zero. Scaled
 * frames must use the complete source to preserve the sampling grid. */
static bool win32_blit(HDC dc, const uint32_t *bgra, uint32_t width, uint32_t rows,
                       uint32_t y, uint32_t dst_width, uint32_t dst_height) {
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)rows;
    bmi.bmiHeader.biPlanes = 1U;
    bmi.bmiHeader.biBitCount = 32U;
    bmi.bmiHeader.biCompression = BI_RGB;
    return StretchDIBits(dc, 0, (int)y, (int)dst_width, (int)dst_height,
                         0, 0, (int)width, (int)rows, bgra, &bmi, DIB_RGB_COLORS, SRCCOPY) > 0;
}

static LRESULT CALLBACK gpui_win32_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    win32_window_impl_t *w = (win32_window_impl_t *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (w == nullptr) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    gpui_event_t ev = {0};
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT paint = {0};
            HDC dc = BeginPaint(hwnd, &paint);
            /* BeginPaint clips the full cached DIB to the exposed region.
             * On failure request one fresh frame outside the paint loop. */
            if (w->cached_width && !w->minimized &&
                (!dc || (!IsRectEmpty(&paint.rcPaint) &&
                         !win32_blit(dc, w->bgra_scratch, w->cached_width, w->cached_height,
                                     0, w->width, w->height)))) {
                w->cached_width = 0;
                win32_enqueue(w, &(gpui_event_t){.kind = GPUI_EVENT_SURFACE_RECREATED});
            }
            if (dc) EndPaint(hwnd, &paint);
            return 0;
        }
        case WM_CLOSE:
            w->high_surrogate = 0;
            w->close_pending = true;
            return 0;
        case WM_SIZE: {
            uint32_t nw = (uint32_t)LOWORD(lp);
            uint32_t nh = (uint32_t)HIWORD(lp);
            if (wp == SIZE_MINIMIZED) {
                w->cached_width = 0;
                w->minimized = true;
                w->high_surrogate = 0;
                ev.kind = GPUI_EVENT_APP_SUSPEND;
                win32_enqueue(w, &ev);
            } else if (nw > 0U && nh > 0U) {
                if (w->minimized) {
                    w->minimized = false;
                    win32_enqueue(w, &(gpui_event_t){.kind = GPUI_EVENT_APP_RESUME});
                }
                if (nw != w->width || nh != w->height) w->cached_width = 0;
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
            /* Only a resulting WM_SIZE changes the cached pixel mapping. */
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
            w->captured = GetCapture() == hwnd;
            ev.kind = GPUI_EVENT_POINTER_DOWN;
            ev.button = (msg == WM_LBUTTONDOWN) ? 1U : 3U;
            ev.x = (float)GET_X_LPARAM(lp);
            ev.y = (float)GET_Y_LPARAM(lp);
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            /* ReleaseCapture sends WM_CAPTURECHANGED synchronously. */
            w->captured = false;
            if (GetCapture() == hwnd) ReleaseCapture();
            ev.kind = GPUI_EVENT_POINTER_UP;
            ev.button = (msg == WM_LBUTTONUP) ? 1U : 3U;
            ev.x = (float)GET_X_LPARAM(lp);
            ev.y = (float)GET_Y_LPARAM(lp);
            ev.modifiers = win32_current_mods();
            win32_enqueue(w, &ev);
            return 0;
        case WM_CAPTURECHANGED:
            if (w->captured) {
                w->captured = false;
                ev.kind = GPUI_EVENT_POINTER_CANCEL;
                win32_enqueue(w, &ev);
            }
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
            if (msg == WM_KEYDOWN) {
                switch (wp) {
                    case VK_TAB: ev.text[0] = '\t'; break;
                    case VK_RETURN: ev.text[0] = '\r'; break;
                    case VK_BACK: ev.text[0] = '\b'; break;
                    case VK_ESCAPE: ev.text[0] = '\x1b'; break;
                    default: break;
                }
                if (ev.text[0]) {
                    w->high_surrogate = 0;
                    ev.text_len = 1;
                }
            }
            if (wp == VK_BACK && msg == WM_KEYDOWN) {
                for (unsigned i = 1; i < LOWORD(lp) && !w->input_lost; ++i) win32_enqueue(w, &ev);
            }
            win32_enqueue(w, &ev);
            return 0;
        case WM_CHAR:
            win32_char(w, (wchar_t)wp, LOWORD(lp) ? LOWORD(lp) : 1U);
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            w->high_surrogate = 0;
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
    if (wait_timeout_ms > 0U && !w->pending_count && !w->close_pending && !PeekMessageW(&msg, nullptr, 0U, 0U, PM_NOREMOVE)) {
        (void)MsgWaitForMultipleObjects(0UL, nullptr, FALSE, wait_timeout_ms, QS_ALLINPUT);
    }
    while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (w->input_lost) return GPUI_ERR_IO;
    while (w->pending_count > 0U) {
        gpui_event_t ev = w->pending_evs[w->pending_head & 511U];
        if (gpui_event_push(out_queue, &ev) != GPUI_OK) return GPUI_ERR_CAPACITY_EXCEEDED;
        w->pending_head += 1U;
        w->pending_count -= 1U;
    }
    if (w->close_pending) {
        if (gpui_event_push(out_queue, &(gpui_event_t){.kind = GPUI_EVENT_WINDOW_CLOSE}) != GPUI_OK)
            return GPUI_ERR_CAPACITY_EXCEEDED;
        w->close_pending = false;
    }
    return GPUI_OK;
}

static gpui_status_t win32_present(gpui_platform_window_t *win, const uint32_t *pixels, uint32_t width, uint32_t height) {
    if (win == nullptr || pixels == nullptr || width == 0U || height == 0U) {
        return GPUI_ERR_INVALID_ARG;
    }
    win32_window_impl_t *w = (win32_window_impl_t *)win;
    size_t n = 0U, bytes = 0U;
    if (width > INT32_MAX / 4U || height > INT32_MAX || w->width > INT32_MAX ||
        w->height > INT32_MAX) return GPUI_ERR_OVERFLOW;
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
    uint32_t first = 0, end = height;
    const bool unscaled = width == w->width && height == w->height;
    if (unscaled && width == w->cached_width && height == w->cached_height) {
        gpui_bgra_changed_rows(w->bgra_scratch, pixels, width, height, &first, &end);
        if (first == end) return GPUI_OK;
    }
    const size_t offset = (size_t)first * width;
    for (size_t i = offset; i < (size_t)end * width; ++i) {
        w->bgra_scratch[i] = gpui_bgra_pixel(pixels[i]);
    }
    w->cached_width = 0;
    if (!win32_blit(w->hdc, w->bgra_scratch + offset, width, end - first, first,
                    w->width, unscaled ? end - first : w->height)) return GPUI_ERR_IO;
    w->cached_width = width;
    w->cached_height = height;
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
