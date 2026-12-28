/**
 * @file logger.c
 * @brief Minimal bounded, local-only activity logger for My PC Manager.
 */

#include "modules/logger.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define MPM_LOG_MAX_BYTES (1024u * 1024u) /* 1 MiB rotation threshold */

static SRWLOCK log_lock = SRWLOCK_INIT;

static const char *log_level_to_tag(MpmLogLevel level) {
    switch (level) {
        case MPM_LOG_INFO:    return "INFO";
        case MPM_LOG_WARNING: return "WARN";
        case MPM_LOG_ERROR:   return "ERROR";
        default:              return "INFO";
    }
}

/**
 * @brief Resolves %LOCALAPPDATA%\MyPCManager\activity.log dynamically.
 */
static int resolve_log_path(wchar_t *out_dir,
                            size_t dir_cap,
                            wchar_t *out_file,
                            size_t file_cap) {
    wchar_t local_app_data[MAX_PATH];
    DWORD len;

    len = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return 0;
    }

    if (swprintf(out_dir, dir_cap, L"%ls\\MyPCManager", local_app_data) < 0) {
        return 0;
    }

    if (swprintf(out_file, file_cap, L"%ls\\activity.log", out_dir) < 0) {
        return 0;
    }

    return 1;
}

static void rotate_log_if_needed(const wchar_t *dir_path,
                                 const wchar_t *log_path) {
    WIN32_FILE_ATTRIBUTE_DATA data;
    uint64_t size;

    if (!GetFileAttributesExW(log_path, GetFileExInfoStandard, &data)) {
        return;
    }

    size = ((uint64_t)data.nFileSizeHigh << 32) | (uint64_t)data.nFileSizeLow;
    if (size >= MPM_LOG_MAX_BYTES) {
        wchar_t backup_path[MAX_PATH + 32];
        if (swprintf(backup_path,
                     sizeof(backup_path) / sizeof(backup_path[0]),
                     L"%ls\\activity.log.old",
                     dir_path) >= 0) {
            MoveFileExW(log_path, backup_path, MOVEFILE_REPLACE_EXISTING);
        }
    }
}

MpmStatus mpm_logger_init(void) {
    wchar_t dir_path[MAX_PATH + 32];
    wchar_t file_path[MAX_PATH + 64];

    if (!resolve_log_path(dir_path,
                          sizeof(dir_path) / sizeof(dir_path[0]),
                          file_path,
                          sizeof(file_path) / sizeof(file_path[0]))) {
        return MPM_ERR_IO;
    }

    if (!CreateDirectoryW(dir_path, NULL) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        return MPM_ERR_IO;
    }

    return MPM_OK;
}

MpmStatus mpm_logger_write(MpmLogLevel level,
                           const char *module,
                           const wchar_t *message) {
    wchar_t dir_path[MAX_PATH + 32];
    wchar_t file_path[MAX_PATH + 64];
    SYSTEMTIME utc;
    wchar_t line_wide[768];
    char line_utf8[1536];
    int utf8_len;
    HANDLE file;
    DWORD written = 0;

    if (module == NULL || message == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    AcquireSRWLockExclusive(&log_lock);

    if (!resolve_log_path(dir_path,
                          sizeof(dir_path) / sizeof(dir_path[0]),
                          file_path,
                          sizeof(file_path) / sizeof(file_path[0]))) {
        ReleaseSRWLockExclusive(&log_lock);
        return MPM_ERR_IO;
    }

    if (!CreateDirectoryW(dir_path, NULL) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        ReleaseSRWLockExclusive(&log_lock);
        return MPM_ERR_IO;
    }

    rotate_log_if_needed(dir_path, file_path);

    GetSystemTime(&utc);
    swprintf(line_wide,
             sizeof(line_wide) / sizeof(line_wide[0]),
             L"%04u-%02u-%02uT%02u:%02u:%02uZ [%hs] [%hs] %ls\r\n",
             (unsigned int)utc.wYear,
             (unsigned int)utc.wMonth,
             (unsigned int)utc.wDay,
             (unsigned int)utc.wHour,
             (unsigned int)utc.wMinute,
             (unsigned int)utc.wSecond,
             log_level_to_tag(level),
             module,
             message);

    utf8_len = WideCharToMultiByte(CP_UTF8,
                                   0,
                                   line_wide,
                                   -1,
                                   line_utf8,
                                   (int)sizeof(line_utf8),
                                   NULL,
                                   NULL);
    if (utf8_len <= 1) {
        ReleaseSRWLockExclusive(&log_lock);
        return MPM_ERR_SYSTEM;
    }

    file = CreateFileW(file_path,
                       FILE_APPEND_DATA,
                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL,
                       OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL,
                       NULL);
    if (file == INVALID_HANDLE_VALUE) {
        ReleaseSRWLockExclusive(&log_lock);
        return MPM_ERR_IO;
    }

    /* Exclude trailing NUL byte (utf8_len - 1). */
    WriteFile(file, line_utf8, (DWORD)(utf8_len - 1), &written, NULL);
    CloseHandle(file);

    MpmStatus status =
        (written == (DWORD)(utf8_len - 1)) ? MPM_OK : MPM_ERR_IO;
    ReleaseSRWLockExclusive(&log_lock);
    return status;
}

void mpm_logger_shutdown(void) {
    /* Each log entry opens, appends, and closes its handle immediately. */
}
