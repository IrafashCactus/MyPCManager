/**
 * @file window.c
 * @brief Native Win32 main window for System Monitor and Storage Scanner.
 */

#include "app/window.h"

#include <objbase.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define MPM_MONITOR_TIMER_ID     1
#define MPM_MONITOR_INTERVAL_MS  1000
#define MPM_BYTES_PER_GIB        (1024.0 * 1024.0 * 1024.0)
#define MPM_WINDOW_PADDING_PX    20
#define MPM_MONITOR_AREA_HEIGHT  172
#define MPM_MAX_DRIVES_DISPLAY   32

#define MPM_ID_STORAGE_BROWSE    1001
#define MPM_ID_STORAGE_SCAN      1002
#define MPM_ID_STORAGE_CANCEL    1003

#define MPM_WM_SCAN_PROGRESS     (WM_APP + 1)
#define MPM_WM_SCAN_DONE         (WM_APP + 2)

static const wchar_t *const MPM_WINDOW_CLASS_NAME = L"MyPCManagerMainWindow";

/**
 * @brief Appends formatted text safely to a fixed-size wide buffer.
 */
static void append_wstr(wchar_t *dst, size_t dst_cap, const wchar_t *src) {
    size_t cur_len;
    size_t src_len;
    size_t copy_len;

    if (dst == NULL || src == NULL || dst_cap == 0) {
        return;
    }

    cur_len = wcslen(dst);
    if (cur_len >= dst_cap - 1) {
        return;
    }

    src_len = wcslen(src);
    copy_len = dst_cap - 1 - cur_len;
    if (src_len < copy_len) {
        copy_len = src_len;
    }

    memcpy(dst + cur_len, src, copy_len * sizeof(wchar_t));
    dst[cur_len + copy_len] = L'\0';
}

/* -------------------------------------------------------------------------- */
/* System Monitor helpers (unchanged logic)                                    */
/* -------------------------------------------------------------------------- */

static void mpm_window_refresh_metrics(MpmWindow *window) {
    if (window == NULL) {
        return;
    }

    window->monitor_status = mpm_monitor_sample(&window->cpu_sampler,
                                                &window->snapshot);
    window->battery_status = mpm_battery_query(&window->battery);
}

static void mpm_window_format_metrics(const MpmWindow *window,
                                      wchar_t *buffer,
                                      size_t buffer_len) {
    wchar_t cpu_line[128];
    wchar_t ram_line[160];
    wchar_t disk_line[192];
    wchar_t battery_line[192];
    const wchar_t *refresh_note;

    if (window == NULL || buffer == NULL || buffer_len == 0) {
        return;
    }

    if (window->monitor_status == MPM_OK && window->snapshot.cpu_valid) {
        swprintf(cpu_line,
                 sizeof(cpu_line) / sizeof(cpu_line[0]),
                 L"CPU Usage: %.1f%%",
                 window->snapshot.cpu_usage_percent);
    } else if (window->cpu_sampler.has_previous) {
        swprintf(cpu_line,
                 sizeof(cpu_line) / sizeof(cpu_line[0]),
                 L"CPU Usage: Calculating (waiting for next sample)...");
    } else {
        swprintf(cpu_line,
                 sizeof(cpu_line) / sizeof(cpu_line[0]),
                 L"CPU Usage: Unavailable");
    }

    if (window->snapshot.memory_valid) {
        double used_gib = (double)window->snapshot.memory_used_bytes /
                          MPM_BYTES_PER_GIB;
        double total_gib = (double)window->snapshot.memory_total_bytes /
                           MPM_BYTES_PER_GIB;
        swprintf(ram_line,
                 sizeof(ram_line) / sizeof(ram_line[0]),
                 L"RAM Usage: %.2f GiB / %.2f GiB (%.1f%%)",
                 used_gib,
                 total_gib,
                 window->snapshot.memory_usage_percent);
    } else {
        swprintf(ram_line,
                 sizeof(ram_line) / sizeof(ram_line[0]),
                 L"RAM Usage: Unavailable");
    }

    if (window->snapshot.disk_valid) {
        double total_gib = (double)window->snapshot.disk_total_bytes /
                           MPM_BYTES_PER_GIB;
        double used_gib = (double)window->snapshot.disk_used_bytes /
                          MPM_BYTES_PER_GIB;
        double free_gib = (double)window->snapshot.disk_free_bytes /
                          MPM_BYTES_PER_GIB;
        swprintf(disk_line,
                 sizeof(disk_line) / sizeof(disk_line[0]),
                 L"System Disk (%ls):  Used: %.2f GiB / %.2f GiB (%.1f%%)  |  Free: %.2f GiB",
                 window->snapshot.system_drive,
                 used_gib,
                 total_gib,
                 window->snapshot.disk_usage_percent,
                 free_gib);
    } else {
        swprintf(disk_line,
                 sizeof(disk_line) / sizeof(disk_line[0]),
                 L"System Disk: Unavailable");
    }

    if (window->battery_status != MPM_OK) {
        swprintf(battery_line,
                 sizeof(battery_line) / sizeof(battery_line[0]),
                 L"Battery: Unavailable (system query failed)");
    } else if (!window->battery.is_present) {
        if (window->battery.is_plugged_in == 1) {
            swprintf(battery_line,
                     sizeof(battery_line) / sizeof(battery_line[0]),
                     L"Battery: Not available (no battery detected, AC power)");
        } else {
            swprintf(battery_line,
                     sizeof(battery_line) / sizeof(battery_line[0]),
                     L"Battery: Not available");
        }
    } else {
        const wchar_t *charge_state;
        if (window->battery.is_charging) {
            charge_state = L"Charging";
        } else if (window->battery.is_plugged_in == 1) {
            charge_state = L"Plugged in (not charging)";
        } else if (window->battery.is_plugged_in == 0) {
            charge_state = L"Discharging (on battery)";
        } else {
            charge_state = L"Status unknown";
        }

        if (window->battery.percent_valid) {
            swprintf(battery_line,
                     sizeof(battery_line) / sizeof(battery_line[0]),
                     L"Battery: %u%% (%ls)",
                     (unsigned int)window->battery.charge_percent,
                     charge_state);
        } else {
            swprintf(battery_line,
                     sizeof(battery_line) / sizeof(battery_line[0]),
                     L"Battery: Percentage unknown (%ls)",
                     charge_state);
        }
    }

    refresh_note = window->timer_active
        ? L"Updates automatically every 1 second."
        : L"Warning: Auto-refresh timer could not be started.";

    swprintf(buffer,
             buffer_len,
             L"System Monitor\r\n"
             L"----------------------------------------------------------------------\r\n"
             L"%ls\r\n"
             L"%ls\r\n"
             L"%ls\r\n"
             L"%ls\r\n"
             L"%ls",
             cpu_line,
             ram_line,
             disk_line,
             battery_line,
             refresh_note);
}

static void mpm_window_paint(HWND hwnd, const MpmWindow *window) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);

    if (hdc != NULL) {
        RECT rect;
        wchar_t text[1024];
        HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
        HGDIOBJ old_font = NULL;

        GetClientRect(hwnd, &rect);
        rect.left += MPM_WINDOW_PADDING_PX;
        rect.top += 14;
        rect.right -= MPM_WINDOW_PADDING_PX;
        rect.bottom = MPM_MONITOR_AREA_HEIGHT;

        if (font != NULL) {
            old_font = SelectObject(hdc, font);
        }

        mpm_window_format_metrics(window,
                                  text,
                                  sizeof(text) / sizeof(text[0]));

        SetBkMode(hdc, TRANSPARENT);
        DrawTextW(hdc, text, -1, &rect, DT_LEFT | DT_TOP | DT_WORDBREAK);

        if (old_font != NULL) {
            SelectObject(hdc, old_font);
        }
    }

    EndPaint(hwnd, &ps);
}

/* -------------------------------------------------------------------------- */
/* Storage Scanner helpers                                                    */
/* -------------------------------------------------------------------------- */

static void mpm_window_populate_drives(MpmWindow *window) {
    MpmVolumeInfo volumes[MPM_MAX_DRIVES_DISPLAY];
    size_t count = 0;
    wchar_t text[4096];
    MpmStatus status;
    size_t i;

    if (window == NULL || window->drives_edit == NULL) {
        return;
    }

    text[0] = L'\0';
    status = mpm_storage_list_volumes(volumes, MPM_MAX_DRIVES_DISPLAY, &count);
    if (status != MPM_OK || count == 0) {
        SetWindowTextW(window->drives_edit, L"Unable to detect drives.");
        return;
    }

    for (i = 0; i < count; ++i) {
        wchar_t line[512];
        const wchar_t *label = (volumes[i].volume_name[0] != L'\0')
                                   ? volumes[i].volume_name
                                   : L"Local/No label";

        if (volumes[i].capacity_available) {
            wchar_t total_str[32];
            wchar_t used_str[32];
            wchar_t free_str[32];
            double pct = 0.0;

            mpm_storage_format_size(volumes[i].total_bytes,
                                    total_str,
                                    sizeof(total_str) / sizeof(total_str[0]));
            mpm_storage_format_size(volumes[i].used_bytes,
                                    used_str,
                                    sizeof(used_str) / sizeof(used_str[0]));
            mpm_storage_format_size(volumes[i].free_bytes,
                                    free_str,
                                    sizeof(free_str) / sizeof(free_str[0]));

            if (volumes[i].total_bytes > 0) {
                pct = ((double)volumes[i].used_bytes * 100.0) /
                      (double)volumes[i].total_bytes;
            }

            swprintf(line,
                     sizeof(line) / sizeof(line[0]),
                     L"%ls  [%ls]  —  Total: %ls  |  Used: %ls (%.1f%%)  |  Free: %ls\r\n",
                     volumes[i].root_path,
                     label,
                     total_str,
                     used_str,
                     pct,
                     free_str);
        } else {
            swprintf(line,
                     sizeof(line) / sizeof(line[0]),
                     L"%ls  [%ls]  —  Unavailable\r\n",
                     volumes[i].root_path,
                     label);
        }

        append_wstr(text, sizeof(text) / sizeof(text[0]), line);
    }

    SetWindowTextW(window->drives_edit, text);
}

static void mpm_window_set_scan_buttons(MpmWindow *window, int scanning) {
    if (window->browse_button != NULL) {
        EnableWindow(window->browse_button, !scanning);
    }
    if (window->scan_button != NULL) {
        EnableWindow(window->scan_button, !scanning);
    }
    if (window->cancel_button != NULL) {
        EnableWindow(window->cancel_button, scanning);
    }
}

static void mpm_window_pick_folder(MpmWindow *window) {
    HRESULT hr;
    BROWSEINFOW bi;
    PIDLIST_ABSOLUTE pidl;
    wchar_t chosen_path[MPM_STORAGE_PATH_MAX];

    if (window == NULL || window->scan_running) {
        return;
    }

    hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED |
                                  COINIT_DISABLE_OLE1DDE);

    memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = window->handle;
    bi.lpszTitle = L"Select a folder to scan (read-only)";
    bi.ulFlags = BIF_RETURNONLYFSDIRS |
                 BIF_NEWDIALOGSTYLE |
                 BIF_NONEWFOLDERBUTTON;

    pidl = SHBrowseForFolderW(&bi);
    if (pidl != NULL) {
        if (SHGetPathFromIDListW(pidl, chosen_path)) {
            size_t len = wcslen(chosen_path);
            if (len >= MPM_STORAGE_PATH_MAX) {
                len = MPM_STORAGE_PATH_MAX - 1;
            }
            memcpy(window->selected_folder,
                   chosen_path,
                   len * sizeof(wchar_t));
            window->selected_folder[len] = L'\0';

            SetWindowTextW(window->folder_edit, window->selected_folder);
            SetWindowTextW(window->status_label,
                           L"Folder selected. Click Scan to analyze.");
        } else {
            SetWindowTextW(window->status_label,
                           L"Selected item does not have a filesystem path.");
        }
        CoTaskMemFree(pidl);
    }

    if (SUCCEEDED(hr)) {
        CoUninitialize();
    }
}

static int mpm_scan_should_cancel(void *user_data) {
    MpmWindow *window = (MpmWindow *)user_data;
    return InterlockedCompareExchange(&window->scan_cancel_flag, 0, 0) != 0;
}

static void mpm_scan_progress_cb(const MpmStorageScanResult *partial,
                                 void *user_data) {
    MpmWindow *window = (MpmWindow *)user_data;

    if (window == NULL || partial == NULL || !window->scan_cs_ready) {
        return;
    }

    EnterCriticalSection(&window->scan_cs);
    window->scan_shared_result = *partial;
    LeaveCriticalSection(&window->scan_cs);

    PostMessageW(window->handle, MPM_WM_SCAN_PROGRESS, 0, 0);
}

static DWORD WINAPI mpm_scan_thread_proc(LPVOID param) {
    MpmWindow *window = (MpmWindow *)param;
    MpmStorageScanResult local_result;
    MpmStatus status;

    memset(&local_result, 0, sizeof(local_result));

    status = mpm_storage_scan_folder(window->scan_folder_copy,
                                     mpm_scan_should_cancel,
                                     mpm_scan_progress_cb,
                                     window,
                                     &local_result);

    if (window->scan_cs_ready) {
        EnterCriticalSection(&window->scan_cs);
        window->scan_shared_result = local_result;
        window->scan_final_status = status;
        LeaveCriticalSection(&window->scan_cs);
    }

    PostMessageW(window->handle, MPM_WM_SCAN_DONE, 0, 0);
    return 0;
}

static void mpm_window_start_scan(MpmWindow *window) {
    size_t len;

    if (window == NULL || window->scan_running || !window->scan_cs_ready) {
        return;
    }

    if (window->selected_folder[0] == L'\0') {
        SetWindowTextW(window->status_label,
                       L"Please select a folder first using Browse...");
        return;
    }

    len = wcslen(window->selected_folder);
    if (len >= MPM_STORAGE_PATH_MAX) {
        len = MPM_STORAGE_PATH_MAX - 1;
    }
    memcpy(window->scan_folder_copy,
           window->selected_folder,
           len * sizeof(wchar_t));
    window->scan_folder_copy[len] = L'\0';

    InterlockedExchange(&window->scan_cancel_flag, 0);

    EnterCriticalSection(&window->scan_cs);
    memset(&window->scan_shared_result, 0, sizeof(window->scan_shared_result));
    window->scan_final_status = MPM_OK;
    LeaveCriticalSection(&window->scan_cs);

    window->scan_running = 1;
    mpm_window_set_scan_buttons(window, 1);
    SetWindowTextW(window->status_label, L"Scanning...");
    SetWindowTextW(window->results_edit, L"");

    window->scan_thread = CreateThread(NULL,
                                       0,
                                       mpm_scan_thread_proc,
                                       window,
                                       0,
                                       NULL);
    if (window->scan_thread == NULL) {
        window->scan_running = 0;
        mpm_window_set_scan_buttons(window, 0);
        SetWindowTextW(window->status_label,
                       L"Failed to start scan worker thread.");
    }
}

static void mpm_window_cancel_scan(MpmWindow *window) {
    if (window == NULL || !window->scan_running) {
        return;
    }

    InterlockedExchange(&window->scan_cancel_flag, 1);
    if (window->cancel_button != NULL) {
        EnableWindow(window->cancel_button, FALSE);
    }
    SetWindowTextW(window->status_label, L"Cancelling scan...");
}

static void mpm_window_format_scan_results(const MpmStorageScanResult *res,
                                           MpmStatus status,
                                           wchar_t *buffer,
                                           size_t buffer_cap) {
    wchar_t size_str[32];
    wchar_t line[1400];
    size_t i;

    if (buffer == NULL || buffer_cap == 0 || res == NULL) {
        return;
    }

    buffer[0] = L'\0';

    if (status == MPM_ERR_IO) {
        append_wstr(buffer,
                    buffer_cap,
                    L"The selected folder could not be accessed or no longer exists.\r\n");
        return;
    }

    if (status == MPM_ERR_INVALID_ARG) {
        append_wstr(buffer,
                    buffer_cap,
                    L"The selected path is not a valid directory.\r\n");
        return;
    }

    if (status == MPM_ERR_OUT_OF_MEMORY) {
        append_wstr(buffer,
                    buffer_cap,
                    L"Scan stopped early due to low memory. Partial totals below.\r\n\r\n");
    }

    mpm_storage_format_size(res->total_bytes,
                            size_str,
                            sizeof(size_str) / sizeof(size_str[0]));

    swprintf(line,
             sizeof(line) / sizeof(line[0]),
             L"Total Size: %ls (%llu bytes)\r\n"
             L"Files: %llu   |   Folders: %llu   |   Skipped/Inaccessible: %llu\r\n\r\n"
             L"Top %zu Largest Files:\r\n"
             L"----------------------------------------------------------------------\r\n",
             size_str,
             (unsigned long long)res->total_bytes,
             (unsigned long long)res->file_count,
             (unsigned long long)res->folder_count,
             (unsigned long long)res->skipped_count,
             res->largest_count);
    append_wstr(buffer, buffer_cap, line);

    if (res->largest_count == 0) {
        append_wstr(buffer, buffer_cap, L"(No files found.)\r\n");
        return;
    }

    for (i = 0; i < res->largest_count; ++i) {
        mpm_storage_format_size(res->largest_files[i].size_bytes,
                                size_str,
                                sizeof(size_str) / sizeof(size_str[0]));
        swprintf(line,
                 sizeof(line) / sizeof(line[0]),
                 L"%2zu. %ls  (%ls)\r\n    %ls\r\n",
                 i + 1,
                 res->largest_files[i].name,
                 size_str,
                 res->largest_files[i].path);
        append_wstr(buffer, buffer_cap, line);
    }
}

static void mpm_window_apply_font(HWND control, HGDIOBJ font) {
    if (control != NULL && font != NULL) {
        SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    }
}

static void mpm_window_layout_storage_controls(MpmWindow *window,
                                               int client_width,
                                               int client_height) {
    int pad = MPM_WINDOW_PADDING_PX;
    int inner_w = client_width - (pad * 2);
    int y = MPM_MONITOR_AREA_HEIGHT + 8;
    int btn_w = 82;
    int btn_gap = 8;
    int row_h = 26;
    int drives_h = 92;
    int results_h;
    int folder_edit_w;

    if (inner_w < 260) {
        inner_w = 260;
    }

    if (window->storage_heading != NULL) {
        MoveWindow(window->storage_heading, pad, y, inner_w, 20, TRUE);
    }
    y += 22;

    if (window->drives_edit != NULL) {
        MoveWindow(window->drives_edit, pad, y, inner_w, drives_h, TRUE);
    }
    y += drives_h + 10;

    folder_edit_w = inner_w - (btn_w * 3) - (btn_gap * 3);
    if (folder_edit_w < 100) {
        folder_edit_w = 100;
    }

    if (window->folder_edit != NULL) {
        MoveWindow(window->folder_edit, pad, y, folder_edit_w, row_h, TRUE);
    }
    if (window->browse_button != NULL) {
        MoveWindow(window->browse_button,
                   pad + folder_edit_w + btn_gap,
                   y,
                   btn_w,
                   row_h,
                   TRUE);
    }
    if (window->scan_button != NULL) {
        MoveWindow(window->scan_button,
                   pad + folder_edit_w + btn_w + (btn_gap * 2),
                   y,
                   btn_w,
                   row_h,
                   TRUE);
    }
    if (window->cancel_button != NULL) {
        MoveWindow(window->cancel_button,
                   pad + folder_edit_w + (btn_w * 2) + (btn_gap * 3),
                   y,
                   btn_w,
                   row_h,
                   TRUE);
    }
    y += row_h + 8;

    if (window->status_label != NULL) {
        MoveWindow(window->status_label, pad, y, inner_w, 20, TRUE);
    }
    y += 22;

    results_h = client_height - y - pad;
    if (results_h < 80) {
        results_h = 80;
    }

    if (window->results_edit != NULL) {
        MoveWindow(window->results_edit, pad, y, inner_w, results_h, TRUE);
    }
}

static void mpm_window_create_storage_controls(HWND hwnd, MpmWindow *window) {
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
    RECT client;

    window->storage_heading = CreateWindowExW(
        0, L"STATIC",
        L"Storage Scanner (Read-Only)  —  Available Drives & Folder Analysis",
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->drives_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->folder_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_READONLY | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->browse_button = CreateWindowExW(
        0, L"BUTTON", L"Browse...",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_STORAGE_BROWSE, window->instance, NULL);

    window->scan_button = CreateWindowExW(
        0, L"BUTTON", L"Scan",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_STORAGE_SCAN, window->instance, NULL);

    window->cancel_button = CreateWindowExW(
        0, L"BUTTON", L"Cancel",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | WS_DISABLED,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_STORAGE_CANCEL, window->instance, NULL);

    window->status_label = CreateWindowExW(
        0, L"STATIC", L"Ready — select a folder to scan.",
        WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->results_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    mpm_window_apply_font(window->storage_heading, font);
    mpm_window_apply_font(window->drives_edit, font);
    mpm_window_apply_font(window->folder_edit, font);
    mpm_window_apply_font(window->browse_button, font);
    mpm_window_apply_font(window->scan_button, font);
    mpm_window_apply_font(window->cancel_button, font);
    mpm_window_apply_font(window->status_label, font);
    mpm_window_apply_font(window->results_edit, font);

    GetClientRect(hwnd, &client);
    mpm_window_layout_storage_controls(window, client.right, client.bottom);
    mpm_window_populate_drives(window);
}

static void mpm_window_stop_scan_thread(MpmWindow *window) {
    if (window->scan_thread != NULL) {
        InterlockedExchange(&window->scan_cancel_flag, 1);
        WaitForSingleObject(window->scan_thread, INFINITE);
        CloseHandle(window->scan_thread);
        window->scan_thread = NULL;
    }
    window->scan_running = 0;
}

/* -------------------------------------------------------------------------- */
/* Window procedure & lifecycle                                               */
/* -------------------------------------------------------------------------- */

static LRESULT CALLBACK mpm_window_proc(HWND hwnd,
                                        UINT message,
                                        WPARAM wparam,
                                        LPARAM lparam) {
    MpmWindow *window;

    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create_struct = (CREATESTRUCTW *)lparam;
        window = (MpmWindow *)create_struct->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)window);
        if (window != NULL) {
            window->handle = hwnd;
        }
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

    window = (MpmWindow *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (message) {
        case WM_CREATE:
            if (window != NULL) {
                InitializeCriticalSection(&window->scan_cs);
                window->scan_cs_ready = 1;

                mpm_monitor_init_cpu_sampler(&window->cpu_sampler);
                mpm_window_refresh_metrics(window);
                if (SetTimer(hwnd,
                             MPM_MONITOR_TIMER_ID,
                             MPM_MONITOR_INTERVAL_MS,
                             NULL) != 0) {
                    window->timer_active = 1;
                }

                mpm_window_create_storage_controls(hwnd, window);
            }
            return 0;

        case WM_SIZE:
            if (window != NULL) {
                mpm_window_layout_storage_controls(window,
                                                   (int)LOWORD(lparam),
                                                   (int)HIWORD(lparam));
            }
            return 0;

        case WM_COMMAND:
            if (window != NULL && HIWORD(wparam) == BN_CLICKED) {
                switch (LOWORD(wparam)) {
                    case MPM_ID_STORAGE_BROWSE:
                        mpm_window_pick_folder(window);
                        return 0;
                    case MPM_ID_STORAGE_SCAN:
                        mpm_window_start_scan(window);
                        return 0;
                    case MPM_ID_STORAGE_CANCEL:
                        mpm_window_cancel_scan(window);
                        return 0;
                    default:
                        break;
                }
            }
            break;

        case WM_TIMER:
            if (wparam == MPM_MONITOR_TIMER_ID && window != NULL) {
                RECT monitor_rect;
                mpm_window_refresh_metrics(window);
                GetClientRect(hwnd, &monitor_rect);
                monitor_rect.bottom = MPM_MONITOR_AREA_HEIGHT;
                InvalidateRect(hwnd, &monitor_rect, TRUE);
            }
            return 0;

        case MPM_WM_SCAN_PROGRESS:
            if (window != NULL && window->scan_running && window->scan_cs_ready) {
                MpmStorageScanResult partial;
                wchar_t size_str[32];
                wchar_t status_text[256];

                EnterCriticalSection(&window->scan_cs);
                partial = window->scan_shared_result;
                LeaveCriticalSection(&window->scan_cs);

                mpm_storage_format_size(partial.total_bytes,
                                        size_str,
                                        sizeof(size_str) / sizeof(size_str[0]));
                swprintf(status_text,
                         sizeof(status_text) / sizeof(status_text[0]),
                         L"Scanning... %llu files, %llu folders (%ls, %llu skipped)",
                         (unsigned long long)partial.file_count,
                         (unsigned long long)partial.folder_count,
                         size_str,
                         (unsigned long long)partial.skipped_count);
                SetWindowTextW(window->status_label, status_text);
            }
            return 0;

        case MPM_WM_SCAN_DONE:
            if (window != NULL && window->scan_cs_ready) {
                MpmStorageScanResult final_result;
                MpmStatus final_status;
                wchar_t *results_text;
                const size_t results_cap = 16384;

                mpm_window_stop_scan_thread(window);

                EnterCriticalSection(&window->scan_cs);
                final_result = window->scan_shared_result;
                final_status = window->scan_final_status;
                LeaveCriticalSection(&window->scan_cs);

                mpm_window_set_scan_buttons(window, 0);

                if (final_status == MPM_ERR_CANCELLED) {
                    SetWindowTextW(window->status_label,
                                   L"Scan cancelled (showing partial results).");
                } else if (final_status == MPM_OK) {
                    SetWindowTextW(window->status_label, L"Scan complete.");
                } else {
                    SetWindowTextW(window->status_label,
                                   L"Scan finished with an error.");
                }

                results_text = (wchar_t *)malloc(results_cap * sizeof(wchar_t));
                if (results_text != NULL) {
                    mpm_window_format_scan_results(&final_result,
                                                   final_status,
                                                   results_text,
                                                   results_cap);
                    SetWindowTextW(window->results_edit, results_text);
                    free(results_text);
                }
            }
            return 0;

        case WM_PAINT:
            mpm_window_paint(hwnd, window);
            return 0;

        case WM_DESTROY:
            if (window != NULL) {
                if (window->timer_active) {
                    KillTimer(hwnd, MPM_MONITOR_TIMER_ID);
                    window->timer_active = 0;
                }
                mpm_window_stop_scan_thread(window);
                if (window->scan_cs_ready) {
                    DeleteCriticalSection(&window->scan_cs);
                    window->scan_cs_ready = 0;
                }
                window->handle = NULL;
            }
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, message, wparam, lparam);
}

MpmStatus mpm_window_create(MpmWindow *window,
                            HINSTANCE instance,
                            const wchar_t *title,
                            int width,
                            int height) {
    WNDCLASSEXW wc;
    HWND hwnd;

    if (window == NULL || instance == NULL || title == NULL ||
        width <= 0 || height <= 0) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(window, 0, sizeof(*window));
    window->instance = instance;
    window->class_name = MPM_WINDOW_CLASS_NAME;
    window->width = width;
    window->height = height;
    window->monitor_status = MPM_ERR_SYSTEM;
    window->battery_status = MPM_ERR_SYSTEM;

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = mpm_window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = window->class_name;

    if (RegisterClassExW(&wc) == 0) {
        return MPM_ERR_SYSTEM;
    }
    window->is_registered = 1;

    hwnd = CreateWindowExW(0,
                           window->class_name,
                           title,
                           WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT,
                           CW_USEDEFAULT,
                           width,
                           height,
                           NULL,
                           NULL,
                           instance,
                           window);
    if (hwnd == NULL) {
        mpm_window_destroy(window);
        return MPM_ERR_SYSTEM;
    }

    window->handle = hwnd;

    /* TODO: Add navigation/tabs for future maintenance modules. */
    return MPM_OK;
}

MpmStatus mpm_window_show(const MpmWindow *window, int show_command) {
    if (window == NULL || window->handle == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    ShowWindow(window->handle, show_command);
    if (!UpdateWindow(window->handle)) {
        return MPM_ERR_SYSTEM;
    }

    return MPM_OK;
}

void mpm_window_destroy(MpmWindow *window) {
    if (window == NULL) {
        return;
    }

    if (window->handle != NULL) {
        DestroyWindow(window->handle);
        window->handle = NULL;
    }

    if (window->is_registered && window->instance != NULL &&
        window->class_name != NULL) {
        UnregisterClassW(window->class_name, window->instance);
        window->is_registered = 0;
    }

    window->instance = NULL;
}
