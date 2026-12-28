/**
 * @file maintenance.c
 * @brief Read-only Windows startup application inspection.
 */

#include "modules/maintenance.h"

#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_text(wchar_t *dst, size_t cap, const wchar_t *src) {
    size_t len;

    if (dst == NULL || cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = L'\0';
        return;
    }

    len = wcslen(src);
    if (len >= cap) {
        len = cap - 1;
    }
    memcpy(dst, src, len * sizeof(*dst));
    dst[len] = L'\0';
}

static void make_display_name(wchar_t *dst,
                              size_t cap,
                              const wchar_t *scope,
                              const wchar_t *name) {
    if (cap == 0) {
        return;
    }
    swprintf(dst, cap, L"%ls%ls", scope, name);
    dst[cap - 1] = L'\0';
}

static int add_entry(MpmStartupEntry *entries,
                     size_t capacity,
                     size_t *count,
                     const wchar_t *scope,
                     const wchar_t *name,
                     const wchar_t *command) {
    MpmStartupEntry *entry;

    if (*count >= capacity) {
        return 0;
    }

    entry = &entries[*count];
    make_display_name(entry->name,
                      sizeof(entry->name) / sizeof(entry->name[0]),
                      scope,
                      name);
    copy_text(entry->command,
              sizeof(entry->command) / sizeof(entry->command[0]),
              command);
    entry->is_enabled = 1;
    ++(*count);
    return 1;
}

static void enumerate_run_key(HKEY hive,
                              const wchar_t *key_path,
                              const wchar_t *scope,
                              MpmStartupEntry *entries,
                              size_t capacity,
                              size_t *count) {
    HKEY key;
    DWORD index;
    LONG rc;

    if (*count >= capacity ||
        RegOpenKeyExW(hive,
                      key_path,
                      0,
                      KEY_QUERY_VALUE | KEY_WOW64_64KEY,
                      &key) != ERROR_SUCCESS) {
        return;
    }

    for (index = 0; *count < capacity; ++index) {
        wchar_t value_name[128];
        wchar_t value_data[1024];
        DWORD name_chars = (DWORD)(sizeof(value_name) / sizeof(value_name[0]));
        DWORD data_bytes = sizeof(value_data) - sizeof(value_data[0]);
        DWORD type = 0;

        memset(value_name, 0, sizeof(value_name));
        memset(value_data, 0, sizeof(value_data));
        rc = RegEnumValueW(key,
                           index,
                           value_name,
                           &name_chars,
                           NULL,
                           &type,
                           (LPBYTE)value_data,
                           &data_bytes);
        if (rc == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (rc != ERROR_SUCCESS || value_name[0] == L'\0' ||
            (type != REG_SZ && type != REG_EXPAND_SZ)) {
            continue;
        }

        value_data[(sizeof(value_data) / sizeof(value_data[0])) - 1] = L'\0';
        if (type == REG_EXPAND_SZ) {
            wchar_t expanded[512];
            DWORD expanded_chars = ExpandEnvironmentStringsW(value_data,
                                                               expanded,
                                                               (DWORD)(sizeof(expanded) / sizeof(expanded[0])));
            if (expanded_chars > 0 &&
                expanded_chars <= sizeof(expanded) / sizeof(expanded[0])) {
                add_entry(entries, capacity, count, scope, value_name, expanded);
                continue;
            }
        }
        add_entry(entries, capacity, count, scope, value_name, value_data);
    }

    RegCloseKey(key);
}

static void enumerate_startup_folder(REFKNOWNFOLDERID folder_id,
                                     const wchar_t *scope,
                                     MpmStartupEntry *entries,
                                     size_t capacity,
                                     size_t *count) {
    PWSTR folder = NULL;
    wchar_t *pattern;
    size_t folder_len;
    WIN32_FIND_DATAW find_data;
    HANDLE search;

    if (*count >= capacity ||
        FAILED(SHGetKnownFolderPath(folder_id, KF_FLAG_DEFAULT, NULL, &folder))) {
        return;
    }

    folder_len = wcslen(folder);
    pattern = (wchar_t *)malloc((folder_len + 3) * sizeof(wchar_t));
    if (pattern == NULL) {
        CoTaskMemFree(folder);
        return;
    }
    swprintf(pattern, folder_len + 3, L"%ls\\*", folder);

    search = FindFirstFileW(pattern, &find_data);
    free(pattern);
    if (search == INVALID_HANDLE_VALUE) {
        CoTaskMemFree(folder);
        return;
    }

    do {
        wchar_t full_path[512];
        if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ||
            wcscmp(find_data.cFileName, L".") == 0 ||
            wcscmp(find_data.cFileName, L"..") == 0) {
            continue;
        }

        if (swprintf(full_path,
                     sizeof(full_path) / sizeof(full_path[0]),
                     L"%ls\\%ls",
                     folder,
                     find_data.cFileName) >= 0) {
            add_entry(entries,
                      capacity,
                      count,
                      scope,
                      find_data.cFileName,
                      full_path);
        }
    } while (*count < capacity && FindNextFileW(search, &find_data));

    FindClose(search);
    CoTaskMemFree(folder);
}

MpmStatus mpm_maintenance_list_startup_apps(MpmStartupEntry *entries,
                                            size_t capacity,
                                            size_t *out_count) {
    size_t count = 0;

    if (entries == NULL || out_count == NULL || capacity == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    *out_count = 0;
    enumerate_run_key(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      L"User Run: ",
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_LOCAL_MACHINE,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      L"System Run: ",
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                      L"User RunOnce: ",
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_LOCAL_MACHINE,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                      L"System RunOnce: ",
                      entries,
                      capacity,
                      &count);

    enumerate_startup_folder(&FOLDERID_Startup,
                             L"User Startup: ",
                             entries,
                             capacity,
                             &count);
    enumerate_startup_folder(&FOLDERID_CommonStartup,
                             L"All Users Startup: ",
                             entries,
                             capacity,
                             &count);

    *out_count = count;
    return MPM_OK;
}
