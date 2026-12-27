/**
 * @file windows_utils.c
 * @brief Shared Windows API utility helpers.
 */

#include "platform/windows_utils.h"

MpmStatus mpm_win32_format_error(DWORD error_code,
                                 wchar_t *buffer,
                                 size_t buffer_len) {
    DWORD written;

    if (buffer == NULL || buffer_len == 0 || buffer_len > (size_t)MAXDWORD) {
        return MPM_ERR_INVALID_ARG;
    }

    buffer[0] = L'\0';

    written = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM |
                                 FORMAT_MESSAGE_IGNORE_INSERTS,
                             NULL,
                             error_code,
                             MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                             buffer,
                             (DWORD)buffer_len,
                             NULL);
    if (written == 0) {
        return MPM_ERR_SYSTEM;
    }

    /* TODO: Add privilege-check and known-folder path helpers as modules need them. */
    return MPM_OK;
}
