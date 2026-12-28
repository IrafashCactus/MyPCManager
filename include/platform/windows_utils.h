#ifndef MPM_PLATFORM_WINDOWS_UTILS_H
#define MPM_PLATFORM_WINDOWS_UTILS_H

/**
 * @file windows_utils.h
 * @brief Shared Windows-specific helper declarations.
 */

#include <stddef.h>
#include <windows.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Formats a Win32 error code into a human-readable wide string.
 *
 * @param error_code Error code returned by GetLastError().
 * @param buffer Destination buffer for the formatted message.
 * @param buffer_len Capacity of buffer in wchar_t elements.
 * @return MPM_OK if a message was written, or an error status otherwise.
 */
MpmStatus mpm_win32_format_error(DWORD error_code,
                                 wchar_t *buffer,
                                 size_t buffer_len);

#ifdef __cplusplus
}
#endif

#endif /* MPM_PLATFORM_WINDOWS_UTILS_H */
