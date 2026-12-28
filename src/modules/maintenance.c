/**
 * @file maintenance.c
 * @brief Read-only Windows startup application inspection.
 */

#include "modules/maintenance.h"

#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <psapi.h>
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

static int add_entry(MpmStartupEntry *entries,
                     size_t capacity,
                     size_t *count,
                     const wchar_t *source,
                     const wchar_t *name,
                     const wchar_t *command) {
    MpmStartupEntry *entry;

    if (*count >= capacity) {
        return 0;
    }

    entry = &entries[*count];
    copy_text(entry->name,
              sizeof(entry->name) / sizeof(entry->name[0]),
              name);
    copy_text(entry->command,
              sizeof(entry->command) / sizeof(entry->command[0]),
              command);
    copy_text(entry->source,
              sizeof(entry->source) / sizeof(entry->source[0]),
              source);
    entry->is_enabled = -1;
    ++(*count);
    return 1;
}

static void enumerate_run_key(HKEY hive,
                              const wchar_t *key_path,
                              const wchar_t *scope,
                              REGSAM registry_view,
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
                      KEY_QUERY_VALUE | registry_view,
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
                      KEY_WOW64_64KEY,
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_LOCAL_MACHINE,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      L"System Run: ",
                      KEY_WOW64_64KEY,
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_LOCAL_MACHINE,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      L"System Run (32-bit): ",
                      KEY_WOW64_32KEY,
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                      L"User RunOnce: ",
                      KEY_WOW64_64KEY,
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_LOCAL_MACHINE,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                      L"System RunOnce: ",
                      KEY_WOW64_64KEY,
                      entries,
                      capacity,
                      &count);
    enumerate_run_key(HKEY_LOCAL_MACHINE,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce",
                      L"System RunOnce (32-bit): ",
                      KEY_WOW64_32KEY,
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

MpmStatus mpm_maintenance_list_processes(MpmProcessInfo *entries,
                                         size_t capacity,
                                         size_t *out_count) {
    HANDLE snapshot;
    PROCESSENTRY32W process;
    size_t count = 0;

    if (entries == NULL || out_count == NULL || capacity == 0) {
        return MPM_ERR_INVALID_ARG;
    }
    *out_count = 0;

    snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return MPM_ERR_SYSTEM;
    }

    memset(&process, 0, sizeof(process));
    process.dwSize = sizeof(process);
    if (!Process32FirstW(snapshot, &process)) {
        CloseHandle(snapshot);
        return MPM_ERR_SYSTEM;
    }

    do {
        MpmProcessInfo *entry;
        HANDLE process_handle;

        if (count >= capacity) {
            break;
        }

        entry = &entries[count++];
        memset(entry, 0, sizeof(*entry));
        copy_text(entry->name,
                  sizeof(entry->name) / sizeof(entry->name[0]),
                  process.szExeFile);
        entry->process_id = process.th32ProcessID;

        process_handle = OpenProcess(PROCESS_QUERY_INFORMATION,
                                     FALSE,
                                     process.th32ProcessID);
        if (process_handle != NULL) {
            DWORD path_chars =
                (DWORD)(sizeof(entry->executable_path) /
                        sizeof(entry->executable_path[0]));
            DWORD exit_code = 0;
            PROCESS_MEMORY_COUNTERS_EX memory;

            if (QueryFullProcessImageNameW(process_handle,
                                           0,
                                           entry->executable_path,
                                           &path_chars)) {
                entry->path_valid = 1;
            }

            memset(&memory, 0, sizeof(memory));
            memory.cb = sizeof(memory);
            if (GetProcessMemoryInfo(process_handle,
                                     (PPROCESS_MEMORY_COUNTERS)&memory,
                                     sizeof(memory))) {
                entry->working_set_bytes = (uint64_t)memory.WorkingSetSize;
                entry->memory_valid = 1;
            }

            if (GetExitCodeProcess(process_handle, &exit_code)) {
                entry->status_valid = 1;
                entry->is_running = (exit_code == STILL_ACTIVE);
            }
            CloseHandle(process_handle);
        }
    } while (count < capacity && Process32NextW(snapshot, &process));

    CloseHandle(snapshot);
    *out_count = count;
    return MPM_OK;
}

static void query_service(SC_HANDLE manager,
                          const wchar_t *service_name,
                          MpmServiceInfo *info) {
    SC_HANDLE service;
    SERVICE_STATUS_PROCESS status;
    DWORD bytes_needed = 0;

    memset(info, 0, sizeof(*info));
    info->exists = -1;
    service = OpenServiceW(manager, service_name, SERVICE_QUERY_STATUS);
    if (service == NULL) {
        if (GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST) {
            info->exists = 0;
        }
        return;
    }

    info->exists = 1;
    if (QueryServiceStatusEx(service,
                             SC_STATUS_PROCESS_INFO,
                             (LPBYTE)&status,
                             sizeof(status),
                             &bytes_needed)) {
        info->status_valid = 1;
        info->state = status.dwCurrentState;
    }
    CloseServiceHandle(service);
}

MpmStatus mpm_maintenance_get_windows_update_info(MpmWindowsUpdateInfo *info) {
    SC_HANDLE manager;

    if (info == NULL) {
        return MPM_ERR_INVALID_ARG;
    }
    memset(info, 0, sizeof(*info));

    manager = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (manager == NULL) {
        info->windows_update.exists = -1;
        info->update_orchestrator.exists = -1;
        info->background_transfer.exists = -1;
        return MPM_ERR_SYSTEM;
    }

    query_service(manager, L"wuauserv", &info->windows_update);
    query_service(manager, L"UsoSvc", &info->update_orchestrator);
    query_service(manager, L"BITS", &info->background_transfer);
    CloseServiceHandle(manager);
    return MPM_OK;
}
