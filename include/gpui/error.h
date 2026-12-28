#ifndef GPUI_ERROR_H
#define GPUI_ERROR_H

#include "gpui/config.h"

GPUI_EXTERN_C_BEGIN

typedef enum gpui_status : int32_t {
    GPUI_OK = 0,
    GPUI_ERR_INVALID_ARG = -1,
    GPUI_ERR_OUT_OF_MEMORY = -2,
    GPUI_ERR_OVERFLOW = -3,
    GPUI_ERR_INVALID_HANDLE = -4,
    GPUI_ERR_CAPACITY_EXCEEDED = -5,
    GPUI_ERR_NOT_FOUND = -6,
    GPUI_ERR_ALREADY_EXISTS = -7,
    GPUI_ERR_CYCLE_DETECTED = -8,
    GPUI_ERR_INVALID_UTF8 = -9,
    GPUI_ERR_IO = -10,
    GPUI_ERR_BACKEND_UNAVAILABLE = -11,
    GPUI_ERR_DEVICE_LOST = -12,
    GPUI_ERR_INVALID_STATE = -13,
    GPUI_ERR_TIMEOUT = -14,
    GPUI_ERR_CANCELLED = -15
} gpui_status_t;

GPUI_API const char *gpui_status_str(gpui_status_t status);
GPUI_API uint32_t gpui_abi_version(void);

GPUI_EXTERN_C_END

#endif /* GPUI_ERROR_H */
