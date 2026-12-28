/**
 * @file power.c
 * @brief Safe Windows power management using native Win32 APIs.
 */

#include "modules/power.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "platform/windows_utils.h"

/**
 * @brief Enables SE_SHUTDOWN_NAME on the current process token only for a
 *        single power operation.
 *
 * Always checks GetLastError() after AdjustTokenPrivileges(), because Windows
 * returns TRUE even when the requested privilege was not actually assigned
 * (ERROR_NOT_ALL_ASSIGNED).
 */
static MpmStatus acquire_shutdown_privilege(HANDLE *out_token,
                                            TOKEN_PRIVILEGES *out_prev,
                                            DWORD *out_win32_error) {
    HANDLE token = NULL;
    LUID luid;
    TOKEN_PRIVILEGES requested;
    DWORD prev_size = sizeof(*out_prev);
    DWORD last_err;

    *out_token = NULL;
    memset(out_prev, 0, sizeof(*out_prev));
    if (out_win32_error != NULL) {
        *out_win32_error = ERROR_SUCCESS;
    }

    if (!OpenProcessToken(GetCurrentProcess(),
                          TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY,
                          &token)) {
        last_err = GetLastError();
        if (out_win32_error != NULL) {
            *out_win32_error = last_err;
        }
        return (last_err == ERROR_ACCESS_DENIED)
                   ? MPM_ERR_ACCESS_DENIED
                   : MPM_ERR_SYSTEM;
    }

    if (!LookupPrivilegeValueW(NULL, SE_SHUTDOWN_NAME, &luid)) {
        last_err = GetLastError();
        CloseHandle(token);
        if (out_win32_error != NULL) {
            *out_win32_error = last_err;
        }
        return MPM_ERR_SYSTEM;
    }

    memset(&requested, 0, sizeof(requested));
    requested.PrivilegeCount = 1;
    requested.Privileges[0].Luid = luid;
    requested.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    SetLastError(ERROR_SUCCESS);
    if (!AdjustTokenPrivileges(token,
                               FALSE,
                               &requested,
                               sizeof(*out_prev),
                               out_prev,
                               &prev_size)) {
        last_err = GetLastError();
        CloseHandle(token);
        if (out_win32_error != NULL) {
            *out_win32_error = last_err;
        }
        return (last_err == ERROR_ACCESS_DENIED ||
                last_err == ERROR_PRIVILEGE_NOT_HELD)
                   ? MPM_ERR_ACCESS_DENIED
                   : MPM_ERR_SYSTEM;
    }

    /* Critical check: TRUE does not guarantee the privilege was assigned. */
    last_err = GetLastError();
    if (last_err != ERROR_SUCCESS) {
        CloseHandle(token);
        if (out_win32_error != NULL) {
            *out_win32_error = last_err;
        }
        return (last_err == ERROR_NOT_ALL_ASSIGNED ||
                last_err == ERROR_PRIVILEGE_NOT_HELD ||
                last_err == ERROR_ACCESS_DENIED)
                   ? MPM_ERR_ACCESS_DENIED
                   : MPM_ERR_SYSTEM;
    }

    *out_token = token;
    return MPM_OK;
}

/**
 * @brief Restores the previous privilege state and closes the token handle.
 */
static void release_shutdown_privilege(HANDLE token,
                                       TOKEN_PRIVILEGES *prev_state) {
    if (token == NULL) {
        return;
    }

    if (prev_state != NULL && prev_state->PrivilegeCount > 0) {
        AdjustTokenPrivileges(token, FALSE, prev_state, 0, NULL, NULL);
    }

    CloseHandle(token);
}

static MpmStatus initiate_power_action(uint32_t delay_seconds,
                                       int is_restart,
                                       uint32_t *out_win32_error) {
    HANDLE token = NULL;
    TOKEN_PRIVILEGES prev_state;
    MpmStatus priv_status;
    DWORD last_err = ERROR_SUCCESS;
    DWORD win32_err_local = ERROR_SUCCESS;
    LPWSTR notice;

    if (out_win32_error != NULL) {
        *out_win32_error = 0;
    }

    if (delay_seconds > MPM_POWER_MAX_DELAY_SECONDS) {
        return MPM_ERR_INVALID_ARG;
    }

    priv_status = acquire_shutdown_privilege(&token,
                                             &prev_state,
                                             &win32_err_local);
    if (priv_status != MPM_OK) {
        if (out_win32_error != NULL) {
            *out_win32_error = win32_err_local;
        }
        return priv_status;
    }

    notice = is_restart
                 ? (LPWSTR)L"My PC Manager scheduled a system restart."
                 : (LPWSTR)L"My PC Manager scheduled a system shutdown.";

    /* bForceAppsClosed is FALSE so open apps can prompt users to save work. */
    if (!InitiateSystemShutdownExW(NULL,
                                   notice,
                                   (DWORD)delay_seconds,
                                   FALSE,
                                   is_restart ? TRUE : FALSE,
                                   SHTDN_REASON_MAJOR_OTHER |
                                       SHTDN_REASON_MINOR_OTHER |
                                       SHTDN_REASON_FLAG_PLANNED)) {
        last_err = GetLastError();
        release_shutdown_privilege(token, &prev_state);
        if (out_win32_error != NULL) {
            *out_win32_error = (uint32_t)last_err;
        }
        return (last_err == ERROR_ACCESS_DENIED ||
                last_err == ERROR_PRIVILEGE_NOT_HELD)
                   ? MPM_ERR_ACCESS_DENIED
                   : MPM_ERR_SYSTEM;
    }

    release_shutdown_privilege(token, &prev_state);
    return MPM_OK;
}

MpmStatus mpm_power_schedule_shutdown_ex(uint32_t delay_seconds,
                                         uint32_t *out_win32_error) {
    return initiate_power_action(delay_seconds, 0, out_win32_error);
}

MpmStatus mpm_power_schedule_shutdown(uint32_t delay_seconds) {
    return mpm_power_schedule_shutdown_ex(delay_seconds, NULL);
}

MpmStatus mpm_power_schedule_restart_ex(uint32_t delay_seconds,
                                        uint32_t *out_win32_error) {
    return initiate_power_action(delay_seconds, 1, out_win32_error);
}

MpmStatus mpm_power_schedule_restart(uint32_t delay_seconds) {
    return mpm_power_schedule_restart_ex(delay_seconds, NULL);
}

MpmStatus mpm_power_cancel_scheduled_ex(uint32_t *out_win32_error) {
    HANDLE token = NULL;
    TOKEN_PRIVILEGES prev_state;
    MpmStatus priv_status;
    DWORD last_err = ERROR_SUCCESS;
    DWORD win32_err_local = ERROR_SUCCESS;

    if (out_win32_error != NULL) {
        *out_win32_error = 0;
    }

    priv_status = acquire_shutdown_privilege(&token,
                                             &prev_state,
                                             &win32_err_local);
    if (priv_status != MPM_OK) {
        if (out_win32_error != NULL) {
            *out_win32_error = win32_err_local;
        }
        return priv_status;
    }

    if (!AbortSystemShutdownW(NULL)) {
        last_err = GetLastError();
        release_shutdown_privilege(token, &prev_state);
        if (out_win32_error != NULL) {
            *out_win32_error = (uint32_t)last_err;
        }
        return (last_err == ERROR_ACCESS_DENIED ||
                last_err == ERROR_PRIVILEGE_NOT_HELD)
                   ? MPM_ERR_ACCESS_DENIED
                   : MPM_ERR_SYSTEM;
    }

    release_shutdown_privilege(token, &prev_state);
    return MPM_OK;
}

MpmStatus mpm_power_cancel_scheduled(void) {
    return mpm_power_cancel_scheduled_ex(NULL);
}

MpmStatus mpm_power_parse_delay(const wchar_t *text,
                                MpmDelayUnit unit,
                                uint32_t *out_seconds) {
    const wchar_t *p = text;
    uint64_t value = 0;
    uint64_t multiplier;
    uint64_t total_seconds;
    int saw_digit = 0;

    if (text == NULL || out_seconds == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    *out_seconds = 0;

    switch (unit) {
        case MPM_DELAY_SECONDS: multiplier = 1u;    break;
        case MPM_DELAY_MINUTES: multiplier = 60u;   break;
        case MPM_DELAY_HOURS:   multiplier = 3600u; break;
        default:                return MPM_ERR_INVALID_ARG;
    }

    while (*p == L' ' || *p == L'\t') {
        ++p;
    }

    while (*p >= L'0' && *p <= L'9') {
        uint64_t digit = (uint64_t)(*p - L'0');
        saw_digit = 1;

        /* Overflow check before multiply-add. */
        if (value > (MPM_POWER_MAX_DELAY_SECONDS - digit) / 10u) {
            return MPM_ERR_INVALID_ARG;
        }

        value = (value * 10u) + digit;
        ++p;
    }

    while (*p == L' ' || *p == L'\t') {
        ++p;
    }

    if (!saw_digit || *p != L'\0' || value == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    if (value > MPM_POWER_MAX_DELAY_SECONDS / multiplier) {
        return MPM_ERR_INVALID_ARG;
    }

    total_seconds = value * multiplier;
    *out_seconds = (uint32_t)total_seconds;
    return MPM_OK;
}

void mpm_power_schedule_begin(MpmPowerSchedule *schedule,
                              MpmPowerAction action,
                              uint32_t delay_seconds) {
    if (schedule == NULL) {
        return;
    }

    schedule->is_active = 1;
    schedule->action = action;
    schedule->initial_delay_seconds = delay_seconds;
    schedule->target_tick_ms = (uint64_t)GetTickCount64() +
                               ((uint64_t)delay_seconds * 1000u);
}

void mpm_power_schedule_clear(MpmPowerSchedule *schedule) {
    if (schedule == NULL) {
        return;
    }

    memset(schedule, 0, sizeof(*schedule));
}

int mpm_power_get_remaining_seconds(const MpmPowerSchedule *schedule,
                                    uint64_t *out_seconds) {
    uint64_t now_ms;

    if (out_seconds != NULL) {
        *out_seconds = 0;
    }

    if (schedule == NULL || !schedule->is_active) {
        return 0;
    }

    now_ms = (uint64_t)GetTickCount64();
    if (out_seconds != NULL) {
        if (now_ms >= schedule->target_tick_ms) {
            *out_seconds = 0;
        } else {
            *out_seconds = (schedule->target_tick_ms - now_ms + 999u) / 1000u;
        }
    }

    return 1;
}

void mpm_power_format_countdown(uint64_t remaining_seconds,
                                wchar_t *buffer,
                                size_t buffer_len) {
    uint64_t days;
    uint64_t hours;
    uint64_t minutes;
    uint64_t seconds;

    if (buffer == NULL || buffer_len == 0) {
        return;
    }

    days = remaining_seconds / 86400u;
    hours = (remaining_seconds % 86400u) / 3600u;
    minutes = (remaining_seconds % 3600u) / 60u;
    seconds = remaining_seconds % 60u;

    if (days > 0) {
        swprintf(buffer,
                 buffer_len,
                 L"%llud %02llu:%02llu:%02llu",
                 (unsigned long long)days,
                 (unsigned long long)hours,
                 (unsigned long long)minutes,
                 (unsigned long long)seconds);
    } else {
        swprintf(buffer,
                 buffer_len,
                 L"%02llu:%02llu:%02llu",
                 (unsigned long long)hours,
                 (unsigned long long)minutes,
                 (unsigned long long)seconds);
    }
}

void mpm_power_format_error(MpmStatus status,
                            uint32_t win32_error,
                            wchar_t *buffer,
                            size_t buffer_len) {
    wchar_t sys_msg[256];

    if (buffer == NULL || buffer_len == 0) {
        return;
    }

    if (status == MPM_ERR_INVALID_ARG) {
        swprintf(buffer,
                 buffer_len,
                 L"Invalid delay. Enter a positive whole number within Windows limits (max 10 years).");
        return;
    }

    if (status == MPM_ERR_ACCESS_DENIED) {
        swprintf(buffer,
                 buffer_len,
                 L"Permission denied: Windows did not grant the shutdown privilege "
                 L"(error %u). Try running My PC Manager as administrator only when needed.",
                 (unsigned int)win32_error);
        return;
    }

    if (win32_error == ERROR_SHUTDOWN_IN_PROGRESS) {
        swprintf(buffer,
                 buffer_len,
                 L"A system shutdown or restart is already in progress. Cancel it first.");
        return;
    }

    if (win32_error == ERROR_NO_SHUTDOWN_IN_PROGRESS) {
        swprintf(buffer,
                 buffer_len,
                 L"No scheduled Windows shutdown or restart is currently in progress.");
        return;
    }

    if (win32_error != 0 &&
        mpm_win32_format_error((DWORD)win32_error,
                               sys_msg,
                               sizeof(sys_msg) / sizeof(sys_msg[0])) == MPM_OK) {
        swprintf(buffer,
                 buffer_len,
                 L"Windows error %u: %ls",
                 (unsigned int)win32_error,
                 sys_msg);
        return;
    }

    swprintf(buffer,
             buffer_len,
             L"Power operation failed (status %d, error %u).",
             (int)status,
             (unsigned int)win32_error);
}
