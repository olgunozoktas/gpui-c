#include "gpui/error.h"

const char *gpui_status_str(gpui_status_t status) {
    switch (status) {
        case GPUI_OK: return "OK";
        case GPUI_ERR_INVALID_ARG: return "INVALID_ARG";
        case GPUI_ERR_OUT_OF_MEMORY: return "OUT_OF_MEMORY";
        case GPUI_ERR_OVERFLOW: return "OVERFLOW";
        case GPUI_ERR_INVALID_HANDLE: return "INVALID_HANDLE";
        case GPUI_ERR_CAPACITY_EXCEEDED: return "CAPACITY_EXCEEDED";
        case GPUI_ERR_NOT_FOUND: return "NOT_FOUND";
        case GPUI_ERR_ALREADY_EXISTS: return "ALREADY_EXISTS";
        case GPUI_ERR_CYCLE_DETECTED: return "CYCLE_DETECTED";
        case GPUI_ERR_INVALID_UTF8: return "INVALID_UTF8";
        case GPUI_ERR_IO: return "IO";
        case GPUI_ERR_BACKEND_UNAVAILABLE: return "BACKEND_UNAVAILABLE";
        case GPUI_ERR_DEVICE_LOST: return "DEVICE_LOST";
        case GPUI_ERR_INVALID_STATE: return "INVALID_STATE";
        case GPUI_ERR_TIMEOUT: return "TIMEOUT";
        case GPUI_ERR_CANCELLED: return "CANCELLED";
    }
    return "UNKNOWN_STATUS";
}

uint32_t gpui_abi_version(void) {
    return GPUI_ABI_VERSION;
}
