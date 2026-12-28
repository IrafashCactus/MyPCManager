/**
 * @file window.c
 * @brief Native Win32 main window hosting System Monitor, Storage Scanner,
 *        Power Management, and Safe Cleaner.
 */

#include "app/window.h"

#include <objbase.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define MPM_MONITOR_TIMER_ID       1
#define MPM_MONITOR_INTERVAL_MS    1000
#define MPM_BYTES_PER_GIB          (1024.0 * 1024.0 * 1024.0)
#define MPM_WINDOW_PADDING_PX      20
#define MPM_MONITOR_AREA_HEIGHT    150
#define MPM_TAB_BAR_HEIGHT         30
#define MPM_MAX_DRIVES_DISPLAY     32

#define MPM_ID_TAB_STORAGE         901
#define MPM_ID_TAB_POWER           902
#define MPM_ID_TAB_CLEANER         903
#define MPM_ID_TAB_NETWORK         904
#define MPM_ID_TAB_STARTUP         905

#define MPM_ID_STORAGE_BROWSE      1001
#define MPM_ID_STORAGE_SCAN        1002
#define MPM_ID_STORAGE_CANCEL      1003

#define MPM_ID_POWER_SHUTDOWN      2001
#define MPM_ID_POWER_RESTART       2002
#define MPM_ID_POWER_DELAY_EDIT    2003
#define MPM_ID_POWER_UNIT_COMBO    2004
#define MPM_ID_POWER_SCHEDULE      2005
#define MPM_ID_POWER_CANCEL        2006
#define MPM_ID_POWER_SHUTDOWN_NOW  2007
#define MPM_ID_POWER_RESTART_NOW   2008

#define MPM_ID_CLEANER_USER_TEMP   3001
#define MPM_ID_CLEANER_WIN_TEMP    3002
#define MPM_ID_CLEANER_RECYCLE     3003
#define MPM_ID_CLEANER_SCAN        3004
#define MPM_ID_CLEANER_CLEAN       3005
#define MPM_ID_CLEANER_CANCEL      3006

#define MPM_ID_NET_REFRESH         4001
#define MPM_ID_NET_PING            4002
#define MPM_ID_NET_DNS             4003
#define MPM_ID_NET_FLUSH           4004

#define MPM_ID_STARTUP_REFRESH     5001
#define MPM_ID_PROCESS_REFRESH     5002
#define MPM_ID_UPDATE_REFRESH      5003

#define MPM_WM_SCAN_PROGRESS       (WM_APP + 1)
#define MPM_WM_SCAN_DONE           (WM_APP + 2)
#define MPM_WM_CLEANER_PROGRESS    (WM_APP + 3)
#define MPM_WM_CLEANER_DONE        (WM_APP + 4)
#define MPM_WM_NET_DONE            (WM_APP + 5)
#define MPM_WM_PROCESS_DONE        (WM_APP + 6)

static const wchar_t *const MPM_WINDOW_CLASS_NAME = L"MyPCManagerMainWindow";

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

static void mpm_window_apply_font(HWND control, HGDIOBJ font) {
    if (control != NULL && font != NULL) {
        SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    }
}

static void mpm_show_ctrl(HWND ctrl, int visible) {
    if (ctrl != NULL) {
        ShowWindow(ctrl, visible ? SW_SHOW : SW_HIDE);
    }
}

static void mpm_window_update_view_visibility(MpmWindow *window) {
    int show_storage = (window->active_view == MPM_VIEW_STORAGE);
    int show_power = (window->active_view == MPM_VIEW_POWER);
    int show_cleaner = (window->active_view == MPM_VIEW_CLEANER);
    int show_network = (window->active_view == MPM_VIEW_NETWORK);
    int show_startup = (window->active_view == MPM_VIEW_STARTUP);

    if (window->tab_storage_button != NULL) {
        EnableWindow(window->tab_storage_button, !show_storage);
    }
    if (window->tab_power_button != NULL) {
        EnableWindow(window->tab_power_button, !show_power);
    }
    if (window->tab_cleaner_button != NULL) {
        EnableWindow(window->tab_cleaner_button, !show_cleaner);
    }
    if (window->tab_network_button != NULL) {
        EnableWindow(window->tab_network_button, !show_network);
    }
    if (window->tab_startup_button != NULL) {
        EnableWindow(window->tab_startup_button, !show_startup);
    }

    /* Storage panel */
    mpm_show_ctrl(window->storage_heading, show_storage);
    mpm_show_ctrl(window->drives_edit, show_storage);
    mpm_show_ctrl(window->folder_edit, show_storage);
    mpm_show_ctrl(window->browse_button, show_storage);
    mpm_show_ctrl(window->scan_button, show_storage);
    mpm_show_ctrl(window->cancel_button, show_storage);
    mpm_show_ctrl(window->status_label, show_storage);
    mpm_show_ctrl(window->results_edit, show_storage);

    /* Power panel */
    mpm_show_ctrl(window->power_heading, show_power);
    mpm_show_ctrl(window->power_shutdown_radio, show_power);
    mpm_show_ctrl(window->power_restart_radio, show_power);
    mpm_show_ctrl(window->power_delay_label, show_power);
    mpm_show_ctrl(window->power_delay_edit, show_power);
    mpm_show_ctrl(window->power_unit_combo, show_power);
    mpm_show_ctrl(window->power_schedule_button, show_power);
    mpm_show_ctrl(window->power_cancel_button, show_power);
    mpm_show_ctrl(window->power_countdown_label, show_power);
    mpm_show_ctrl(window->power_immediate_label, show_power);
    mpm_show_ctrl(window->power_shutdown_now_button, show_power);
    mpm_show_ctrl(window->power_restart_now_button, show_power);
    mpm_show_ctrl(window->power_status_label, show_power);

    /* Cleaner panel */
    mpm_show_ctrl(window->cleaner_heading, show_cleaner);
    mpm_show_ctrl(window->cleaner_user_temp_check, show_cleaner);
    mpm_show_ctrl(window->cleaner_win_temp_check, show_cleaner);
    mpm_show_ctrl(window->cleaner_recycle_check, show_cleaner);
    mpm_show_ctrl(window->cleaner_scan_button, show_cleaner);
    mpm_show_ctrl(window->cleaner_clean_button, show_cleaner);
    mpm_show_ctrl(window->cleaner_cancel_button, show_cleaner);
    mpm_show_ctrl(window->cleaner_status_label, show_cleaner);
    mpm_show_ctrl(window->cleaner_report_edit, show_cleaner);

    /* Network panel */
    mpm_show_ctrl(window->net_heading, show_network);
    mpm_show_ctrl(window->net_adapters_edit, show_network);
    mpm_show_ctrl(window->net_ip_label, show_network);
    mpm_show_ctrl(window->net_ip_edit, show_network);
    mpm_show_ctrl(window->net_host_label, show_network);
    mpm_show_ctrl(window->net_host_edit, show_network);
    mpm_show_ctrl(window->net_refresh_button, show_network);
    mpm_show_ctrl(window->net_ping_button, show_network);
    mpm_show_ctrl(window->net_dns_button, show_network);
    mpm_show_ctrl(window->net_flush_button, show_network);
    mpm_show_ctrl(window->net_status_label, show_network);
    mpm_show_ctrl(window->net_results_edit, show_network);

    /* Startup applications panel */
    mpm_show_ctrl(window->processes_heading, show_startup);
    mpm_show_ctrl(window->processes_refresh_button, show_startup);
    mpm_show_ctrl(window->processes_status_label, show_startup);
    mpm_show_ctrl(window->processes_edit, show_startup);
    mpm_show_ctrl(window->startup_heading, show_startup);
    mpm_show_ctrl(window->startup_refresh_button, show_startup);
    mpm_show_ctrl(window->startup_status_label, show_startup);
    mpm_show_ctrl(window->startup_entries_edit, show_startup);
    mpm_show_ctrl(window->update_heading, show_startup);
    mpm_show_ctrl(window->update_refresh_button, show_startup);
    mpm_show_ctrl(window->update_status_edit, show_startup);
}

static int mpm_panel_top_y(void) {
    return MPM_MONITOR_AREA_HEIGHT + MPM_TAB_BAR_HEIGHT + 12;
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
    wchar_t battery_health_line[192];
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

    if (window->battery_status == MPM_OK && window->battery.is_present &&
        window->battery.capacity_valid &&
        window->battery.design_capacity_mwh > 0) {
        double health_percent =
            100.0 * (double)window->battery.full_charge_capacity_mwh /
            (double)window->battery.design_capacity_mwh;
        swprintf(battery_health_line,
                 sizeof(battery_health_line) / sizeof(battery_health_line[0]),
                 L"Battery health estimate: %.0f%% (full charge %.1f / design %.1f Wh)",
                 health_percent,
                 (double)window->battery.full_charge_capacity_mwh / 1000.0,
                 (double)window->battery.design_capacity_mwh / 1000.0);
    } else {
        swprintf(battery_health_line,
                 sizeof(battery_health_line) / sizeof(battery_health_line[0]),
                 L"Battery health estimate: Unavailable");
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
             L"%ls\r\n"
             L"%ls",
             cpu_line,
             ram_line,
             disk_line,
             battery_line,
             battery_health_line,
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
/* View switcher bar                                                          */
/* -------------------------------------------------------------------------- */

static void mpm_window_layout_tabs(MpmWindow *window) {
    int pad = MPM_WINDOW_PADDING_PX;
    int y = MPM_MONITOR_AREA_HEIGHT;
    int tab_w = 140;
    int gap = 8;

    if (window->tab_storage_button != NULL) {
        MoveWindow(window->tab_storage_button, pad, y, tab_w, MPM_TAB_BAR_HEIGHT - 2, TRUE);
    }
    if (window->tab_power_button != NULL) {
        MoveWindow(window->tab_power_button, pad + tab_w + gap, y, tab_w, MPM_TAB_BAR_HEIGHT - 2, TRUE);
    }
    if (window->tab_cleaner_button != NULL) {
        MoveWindow(window->tab_cleaner_button, pad + (tab_w + gap) * 2, y, tab_w, MPM_TAB_BAR_HEIGHT - 2, TRUE);
    }
    if (window->tab_network_button != NULL) {
        MoveWindow(window->tab_network_button, pad + (tab_w + gap) * 3, y, tab_w, MPM_TAB_BAR_HEIGHT - 2, TRUE);
    }
    if (window->tab_startup_button != NULL) {
        MoveWindow(window->tab_startup_button, pad + (tab_w + gap) * 4, y, tab_w, MPM_TAB_BAR_HEIGHT - 2, TRUE);
    }
}

static void mpm_window_create_tabs(HWND hwnd, MpmWindow *window) {
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);

    window->tab_storage_button = CreateWindowExW(
        0, L"BUTTON", L"Storage Scanner",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_TAB_STORAGE, window->instance, NULL);

    window->tab_power_button = CreateWindowExW(
        0, L"BUTTON", L"Power Management",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_TAB_POWER, window->instance, NULL);

    window->tab_cleaner_button = CreateWindowExW(
        0, L"BUTTON", L"Safe Cleaner",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_TAB_CLEANER, window->instance, NULL);

    window->tab_network_button = CreateWindowExW(
        0, L"BUTTON", L"Network Tools",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_TAB_NETWORK, window->instance, NULL);

    window->tab_startup_button = CreateWindowExW(
        0, L"BUTTON", L"Windows Maintenance",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_TAB_STARTUP, window->instance, NULL);

    mpm_window_apply_font(window->tab_storage_button, font);
    mpm_window_apply_font(window->tab_power_button, font);
    mpm_window_apply_font(window->tab_cleaner_button, font);
    mpm_window_apply_font(window->tab_network_button, font);
    mpm_window_apply_font(window->tab_startup_button, font);
    mpm_window_layout_tabs(window);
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

static void mpm_window_layout_storage_controls(MpmWindow *window,
                                               int client_width,
                                               int client_height) {
    int pad = MPM_WINDOW_PADDING_PX;
    int inner_w = client_width - (pad * 2);
    int y = mpm_panel_top_y();
    int btn_w = 82;
    int btn_gap = 8;
    int row_h = 26;
    int drives_h = 92;
    int results_h;
    int folder_edit_w;

    if (inner_w < 300) {
        inner_w = 300;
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
                   pad + folder_edit_w + btn_gap, y, btn_w, row_h, TRUE);
    }
    if (window->scan_button != NULL) {
        MoveWindow(window->scan_button,
                   pad + folder_edit_w + btn_w + (btn_gap * 2), y, btn_w, row_h, TRUE);
    }
    if (window->cancel_button != NULL) {
        MoveWindow(window->cancel_button,
                   pad + folder_edit_w + (btn_w * 2) + (btn_gap * 3), y, btn_w, row_h, TRUE);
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
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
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
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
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
/* Power Management helpers                                                   */
/* -------------------------------------------------------------------------- */

static void mpm_window_update_power_countdown(MpmWindow *window) {
    uint64_t remaining = 0;
    wchar_t time_buf[64];
    wchar_t text[256];
    const wchar_t *action_name;

    if (window == NULL || window->power_countdown_label == NULL) {
        return;
    }

    if (!mpm_power_get_remaining_seconds(&window->power_schedule, &remaining)) {
        SetWindowTextW(window->power_countdown_label,
                       L"Countdown: No power action scheduled.");
        return;
    }

    action_name = (window->power_schedule.action == MPM_POWER_ACTION_RESTART)
                      ? L"Restart"
                      : L"Shutdown";
    mpm_power_format_countdown(remaining,
                               time_buf,
                               sizeof(time_buf) / sizeof(time_buf[0]));

    if (remaining == 0) {
        swprintf(text,
                 sizeof(text) / sizeof(text[0]),
                 L"Countdown: %ls timeout reached (handed off to Windows).",
                 action_name);
    } else {
        swprintf(text,
                 sizeof(text) / sizeof(text[0]),
                 L"Scheduled: %ls in %ls  (closing this app will NOT cancel it)",
                 action_name,
                 time_buf);
    }

    SetWindowTextW(window->power_countdown_label, text);
}

static void mpm_window_handle_power_schedule(MpmWindow *window) {
    wchar_t delay_text[64];
    wchar_t formatted_delay[64];
    wchar_t confirm_msg[512];
    wchar_t err_msg[512];
    int unit_index;
    int is_restart;
    uint32_t delay_seconds = 0;
    uint32_t win32_err = 0;
    MpmStatus status;
    const wchar_t *action_name;

    if (window == NULL) {
        return;
    }

    is_restart = (SendMessageW(window->power_restart_radio,
                               BM_GETCHECK, 0, 0) == BST_CHECKED);
    action_name = is_restart ? L"Restart" : L"Shutdown";

    delay_text[0] = L'\0';
    GetWindowTextW(window->power_delay_edit,
                   delay_text,
                   (int)(sizeof(delay_text) / sizeof(delay_text[0])));

    unit_index = (int)SendMessageW(window->power_unit_combo, CB_GETCURSEL, 0, 0);
    if (unit_index < 0 || unit_index > MPM_DELAY_HOURS) {
        unit_index = MPM_DELAY_SECONDS;
    }

    status = mpm_power_parse_delay(delay_text,
                                   (MpmDelayUnit)unit_index,
                                   &delay_seconds);
    if (status != MPM_OK) {
        mpm_power_format_error(status, 0, err_msg,
                               sizeof(err_msg) / sizeof(err_msg[0]));
        SetWindowTextW(window->power_status_label, err_msg);
        return;
    }

    mpm_power_format_countdown(delay_seconds,
                               formatted_delay,
                               sizeof(formatted_delay) / sizeof(formatted_delay[0]));

    swprintf(confirm_msg,
             sizeof(confirm_msg) / sizeof(confirm_msg[0]),
             L"Schedule a Windows %ls in %ls (%u seconds)?\r\n\r\n"
             L"Open applications will NOT be force-closed.\r\n"
             L"Closing My PC Manager will NOT cancel the scheduled action.",
             action_name,
             formatted_delay,
             (unsigned int)delay_seconds);

    if (MessageBoxW(window->handle,
                    confirm_msg,
                    MPM_APP_NAME,
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        SetWindowTextW(window->power_status_label,
                       L"Scheduling cancelled by user.");
        return;
    }

    status = is_restart
                 ? mpm_power_schedule_restart_ex(delay_seconds, &win32_err)
                 : mpm_power_schedule_shutdown_ex(delay_seconds, &win32_err);

    if (status != MPM_OK) {
        mpm_power_format_error(status, win32_err, err_msg,
                               sizeof(err_msg) / sizeof(err_msg[0]));
        SetWindowTextW(window->power_status_label, err_msg);
        MessageBoxW(window->handle, err_msg, MPM_APP_NAME, MB_OK | MB_ICONERROR);
        return;
    }

    mpm_power_schedule_begin(&window->power_schedule,
                             is_restart ? MPM_POWER_ACTION_RESTART
                                        : MPM_POWER_ACTION_SHUTDOWN,
                             delay_seconds);
    mpm_window_update_power_countdown(window);
    swprintf(err_msg,
             sizeof(err_msg) / sizeof(err_msg[0]),
             L"%ls scheduled successfully via Windows.",
             action_name);
    SetWindowTextW(window->power_status_label, err_msg);
}

static void mpm_window_handle_power_cancel(MpmWindow *window) {
    uint32_t win32_err = 0;
    MpmStatus status;
    wchar_t err_msg[512];

    if (window == NULL) {
        return;
    }

    if (MessageBoxW(window->handle,
                    L"Cancel the currently scheduled Windows shutdown or restart?",
                    MPM_APP_NAME,
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }

    status = mpm_power_cancel_scheduled_ex(&win32_err);
    if (status != MPM_OK) {
        mpm_power_format_error(status, win32_err, err_msg,
                               sizeof(err_msg) / sizeof(err_msg[0]));
        SetWindowTextW(window->power_status_label, err_msg);
        if (win32_err == ERROR_NO_SHUTDOWN_IN_PROGRESS) {
            mpm_power_schedule_clear(&window->power_schedule);
            mpm_window_update_power_countdown(window);
        }
        return;
    }

    mpm_power_schedule_clear(&window->power_schedule);
    mpm_window_update_power_countdown(window);
    SetWindowTextW(window->power_status_label,
                   L"Scheduled shutdown/restart cancelled.");
}

static void mpm_window_handle_power_immediate(MpmWindow *window, int is_restart) {
    const wchar_t *action_name = is_restart ? L"restart" : L"shut down";
    wchar_t confirm_msg[384];
    wchar_t err_msg[512];
    uint32_t win32_err = 0;
    MpmStatus status;

    if (window == NULL) {
        return;
    }

    swprintf(confirm_msg,
             sizeof(confirm_msg) / sizeof(confirm_msg[0]),
             L"Are you sure you want to IMMEDIATELY %ls this computer?\r\n\r\n"
             L"Make sure all work is saved. Open applications will NOT be force-closed.",
             action_name);

    if (MessageBoxW(window->handle,
                    confirm_msg,
                    MPM_APP_NAME,
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        SetWindowTextW(window->power_status_label,
                       L"Immediate power action cancelled by user.");
        return;
    }

    status = is_restart
                 ? mpm_power_schedule_restart_ex(0, &win32_err)
                 : mpm_power_schedule_shutdown_ex(0, &win32_err);
    if (status != MPM_OK) {
        mpm_power_format_error(status, win32_err, err_msg,
                               sizeof(err_msg) / sizeof(err_msg[0]));
        SetWindowTextW(window->power_status_label, err_msg);
        MessageBoxW(window->handle, err_msg, MPM_APP_NAME, MB_OK | MB_ICONERROR);
        return;
    }

    SetWindowTextW(window->power_status_label,
                   is_restart ? L"Immediate restart requested from Windows."
                              : L"Immediate shutdown requested from Windows.");
}

static void mpm_window_layout_power_controls(MpmWindow *window, int client_width) {
    int pad = MPM_WINDOW_PADDING_PX;
    int inner_w = client_width - (pad * 2);
    int y = mpm_panel_top_y();
    int x = pad;

    if (inner_w < 300) {
        inner_w = 300;
    }

    if (window->power_heading != NULL) {
        MoveWindow(window->power_heading, x, y, inner_w, 20, TRUE);
    }
    y += 30;

    if (window->power_shutdown_radio != NULL) {
        MoveWindow(window->power_shutdown_radio, x, y + 2, 82, 22, TRUE);
    }
    x += 86;
    if (window->power_restart_radio != NULL) {
        MoveWindow(window->power_restart_radio, x, y + 2, 72, 22, TRUE);
    }
    x += 80;
    if (window->power_delay_label != NULL) {
        MoveWindow(window->power_delay_label, x, y + 4, 42, 18, TRUE);
    }
    x += 44;
    if (window->power_delay_edit != NULL) {
        MoveWindow(window->power_delay_edit, x, y, 64, 24, TRUE);
    }
    x += 70;
    if (window->power_unit_combo != NULL) {
        MoveWindow(window->power_unit_combo, x, y, 86, 120, TRUE);
    }
    x += 94;
    if (window->power_schedule_button != NULL) {
        MoveWindow(window->power_schedule_button, x, y, 92, 26, TRUE);
    }
    x += 100;
    if (window->power_cancel_button != NULL) {
        MoveWindow(window->power_cancel_button, x, y, 124, 26, TRUE);
    }
    y += 42;

    if (window->power_countdown_label != NULL) {
        MoveWindow(window->power_countdown_label, pad, y, inner_w, 24, TRUE);
    }
    y += 36;

    x = pad;
    if (window->power_immediate_label != NULL) {
        MoveWindow(window->power_immediate_label, x, y + 4, 210, 20, TRUE);
    }
    x += 216;
    if (window->power_shutdown_now_button != NULL) {
        MoveWindow(window->power_shutdown_now_button, x, y, 122, 26, TRUE);
    }
    x += 130;
    if (window->power_restart_now_button != NULL) {
        MoveWindow(window->power_restart_now_button, x, y, 114, 26, TRUE);
    }
    y += 40;

    if (window->power_status_label != NULL) {
        MoveWindow(window->power_status_label, pad, y, inner_w, 60, TRUE);
    }
}

static void mpm_window_create_power_controls(HWND hwnd, MpmWindow *window) {
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
    RECT client;

    window->power_heading = CreateWindowExW(
        0, L"STATIC",
        L"Power Management  —  Scheduled & Immediate Controls",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->power_shutdown_radio = CreateWindowExW(
        0, L"BUTTON", L"Shutdown",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_SHUTDOWN, window->instance, NULL);

    window->power_restart_radio = CreateWindowExW(
        0, L"BUTTON", L"Restart",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTORADIOBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_RESTART, window->instance, NULL);

    window->power_delay_label = CreateWindowExW(
        0, L"STATIC", L"Delay:",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->power_delay_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"60",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_DELAY_EDIT, window->instance, NULL);

    window->power_unit_combo = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_UNIT_COMBO, window->instance, NULL);

    window->power_schedule_button = CreateWindowExW(
        0, L"BUTTON", L"Schedule...",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_SCHEDULE, window->instance, NULL);

    window->power_cancel_button = CreateWindowExW(
        0, L"BUTTON", L"Cancel Scheduled",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_CANCEL, window->instance, NULL);

    window->power_countdown_label = CreateWindowExW(
        0, L"STATIC", L"Countdown: No power action scheduled.",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->power_immediate_label = CreateWindowExW(
        0, L"STATIC", L"Immediate (requires confirmation):",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->power_shutdown_now_button = CreateWindowExW(
        0, L"BUTTON", L"Shutdown Now...",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_SHUTDOWN_NOW, window->instance, NULL);

    window->power_restart_now_button = CreateWindowExW(
        0, L"BUTTON", L"Restart Now...",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_POWER_RESTART_NOW, window->instance, NULL);

    window->power_status_label = CreateWindowExW(
        0, L"STATIC", L"Ready. Actions request SE_SHUTDOWN_NAME only when invoked.",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    SendMessageW(window->power_unit_combo, CB_ADDSTRING, 0, (LPARAM)L"Seconds");
    SendMessageW(window->power_unit_combo, CB_ADDSTRING, 0, (LPARAM)L"Minutes");
    SendMessageW(window->power_unit_combo, CB_ADDSTRING, 0, (LPARAM)L"Hours");
    SendMessageW(window->power_unit_combo, CB_SETCURSEL, 0, 0);
    SendMessageW(window->power_shutdown_radio, BM_SETCHECK, BST_CHECKED, 0);

    mpm_window_apply_font(window->power_heading, font);
    mpm_window_apply_font(window->power_shutdown_radio, font);
    mpm_window_apply_font(window->power_restart_radio, font);
    mpm_window_apply_font(window->power_delay_label, font);
    mpm_window_apply_font(window->power_delay_edit, font);
    mpm_window_apply_font(window->power_unit_combo, font);
    mpm_window_apply_font(window->power_schedule_button, font);
    mpm_window_apply_font(window->power_cancel_button, font);
    mpm_window_apply_font(window->power_countdown_label, font);
    mpm_window_apply_font(window->power_immediate_label, font);
    mpm_window_apply_font(window->power_shutdown_now_button, font);
    mpm_window_apply_font(window->power_restart_now_button, font);
    mpm_window_apply_font(window->power_status_label, font);

    GetClientRect(hwnd, &client);
    mpm_window_layout_power_controls(window, client.right);
}

/* -------------------------------------------------------------------------- */
/* Safe Cleaner helpers                                                       */
/* -------------------------------------------------------------------------- */

static uint32_t mpm_window_get_cleaner_categories(const MpmWindow *window) {
    uint32_t cats = 0;

    if (SendMessageW(window->cleaner_user_temp_check, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        cats |= MPM_CLEAN_USER_TEMP;
    }
    if (SendMessageW(window->cleaner_win_temp_check, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        cats |= MPM_CLEAN_WIN_TEMP;
    }
    if (SendMessageW(window->cleaner_recycle_check, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        cats |= MPM_CLEAN_RECYCLE_BIN;
    }
    return cats;
}

static void mpm_window_set_cleaner_buttons(MpmWindow *window, int running) {
    int has_plan = (window->cleaner_plan.scanned_categories != 0 &&
                    (window->cleaner_plan.count > 0 ||
                     (window->cleaner_plan.recycle_bin_queried &&
                      window->cleaner_plan.preview_summary.recycle_bin_items > 0)));

    EnableWindow(window->cleaner_user_temp_check, !running);
    EnableWindow(window->cleaner_win_temp_check, !running);
    EnableWindow(window->cleaner_recycle_check, !running);
    EnableWindow(window->cleaner_scan_button, !running);
    EnableWindow(window->cleaner_clean_button, !running && has_plan);
    EnableWindow(window->cleaner_cancel_button, running);
}

static void mpm_window_invalidate_cleaner_plan(MpmWindow *window) {
    if (window->cleaner_running) {
        return;
    }

    mpm_cleaner_plan_free(&window->cleaner_plan);
    mpm_window_set_cleaner_buttons(window, 0);
    SetWindowTextW(window->cleaner_status_label,
                   L"Selection changed. Click Scan to preview before cleaning.");
    SetWindowTextW(window->cleaner_report_edit, L"");
}

static int mpm_cleaner_should_cancel(void *user_data) {
    MpmWindow *window = (MpmWindow *)user_data;
    return InterlockedCompareExchange(&window->cleaner_cancel_flag, 0, 0) != 0;
}

static void mpm_cleaner_progress_cb(const MpmCleanupSummary *partial,
                                    void *user_data) {
    MpmWindow *window = (MpmWindow *)user_data;

    if (window == NULL || partial == NULL || !window->cleaner_cs_ready) {
        return;
    }

    EnterCriticalSection(&window->cleaner_cs);
    window->cleaner_shared_summary = *partial;
    LeaveCriticalSection(&window->cleaner_cs);

    PostMessageW(window->handle, MPM_WM_CLEANER_PROGRESS, 0, 0);
}

static DWORD WINAPI mpm_cleaner_thread_proc(LPVOID param) {
    MpmWindow *window = (MpmWindow *)param;
    MpmStatus status;

    if (window->cleaner_mode_execute) {
        MpmCleanupSummary report;
        memset(&report, 0, sizeof(report));
        status = mpm_cleaner_execute_plan(&window->cleaner_plan,
                                          window->cleaner_requested_cats,
                                          1,
                                          mpm_cleaner_should_cancel,
                                          mpm_cleaner_progress_cb,
                                          window,
                                          &report);
        EnterCriticalSection(&window->cleaner_cs);
        window->cleaner_shared_summary = report;
        window->cleaner_final_status = status;
        LeaveCriticalSection(&window->cleaner_cs);
    } else {
        MpmCleanupPlan new_plan;
        memset(&new_plan, 0, sizeof(new_plan));
        status = mpm_cleaner_scan(window->cleaner_requested_cats,
                                  mpm_cleaner_should_cancel,
                                  mpm_cleaner_progress_cb,
                                  window,
                                  &new_plan);
        EnterCriticalSection(&window->cleaner_cs);
        mpm_cleaner_plan_free(&window->cleaner_pending_plan);
        window->cleaner_pending_plan = new_plan;
        window->cleaner_shared_summary = new_plan.preview_summary;
        window->cleaner_final_status = status;
        LeaveCriticalSection(&window->cleaner_cs);
    }

    PostMessageW(window->handle, MPM_WM_CLEANER_DONE, 0, 0);
    return 0;
}

static void mpm_window_start_cleaner_scan(MpmWindow *window) {
    uint32_t cats;

    if (window->cleaner_running || !window->cleaner_cs_ready) {
        return;
    }

    cats = mpm_window_get_cleaner_categories(window);
    if (cats == 0) {
        SetWindowTextW(window->cleaner_status_label,
                       L"Select at least one cleanup category first.");
        return;
    }

    mpm_cleaner_plan_free(&window->cleaner_plan);
    window->cleaner_mode_execute = 0;
    window->cleaner_requested_cats = cats;
    InterlockedExchange(&window->cleaner_cancel_flag, 0);

    EnterCriticalSection(&window->cleaner_cs);
    memset(&window->cleaner_shared_summary, 0, sizeof(window->cleaner_shared_summary));
    window->cleaner_final_status = MPM_OK;
    LeaveCriticalSection(&window->cleaner_cs);

    window->cleaner_running = 1;
    mpm_window_set_cleaner_buttons(window, 1);
    SetWindowTextW(window->cleaner_status_label, L"Scanning selected categories (read-only)...");
    SetWindowTextW(window->cleaner_report_edit, L"");

    window->cleaner_thread = CreateThread(NULL, 0, mpm_cleaner_thread_proc, window, 0, NULL);
    if (window->cleaner_thread == NULL) {
        window->cleaner_running = 0;
        mpm_window_set_cleaner_buttons(window, 0);
        SetWindowTextW(window->cleaner_status_label, L"Failed to start cleaner scan thread.");
    }
}

static void mpm_window_start_cleaner_execute(MpmWindow *window) {
    uint32_t approved;
    wchar_t est_str[32];
    wchar_t confirm_msg[768];
    const MpmCleanupSummary *s;

    if (window->cleaner_running || !window->cleaner_cs_ready) {
        return;
    }

    approved = mpm_window_get_cleaner_categories(window) &
               window->cleaner_plan.scanned_categories;
    if (approved == 0) {
        SetWindowTextW(window->cleaner_status_label,
                       L"No previewed categories selected. Click Scan first.");
        return;
    }

    s = &window->cleaner_plan.preview_summary;
    mpm_storage_format_size(s->total_bytes, est_str, sizeof(est_str) / sizeof(est_str[0]));

    swprintf(confirm_msg,
             sizeof(confirm_msg) / sizeof(confirm_msg[0]),
             L"Delete ONLY the previewed safe items?\r\n\r\n"
             L"Candidate files: %llu   |   Candidate folders: %llu\r\n"
             L"Estimated reclaimable space: %ls\r\n",
             (unsigned long long)s->file_count,
             (unsigned long long)s->folder_count,
             est_str);

    if ((approved & MPM_CLEAN_RECYCLE_BIN) != 0) {
        wchar_t rb_warn[256];
        swprintf(rb_warn,
                 sizeof(rb_warn) / sizeof(rb_warn[0]),
                 L"\r\nWARNING: Recycle Bin (%llu items) WILL BE EMPTIED.\r\n"
                 L"Emptied Recycle Bin items may NOT be recoverable!\r\n",
                 (unsigned long long)s->recycle_bin_items);
        append_wstr(confirm_msg, sizeof(confirm_msg) / sizeof(confirm_msg[0]), rb_warn);
    }

    append_wstr(confirm_msg,
                sizeof(confirm_msg) / sizeof(confirm_msg[0]),
                L"\r\nLocked, changed, or protected items will be skipped safely.");

    if (MessageBoxW(window->handle,
                    confirm_msg,
                    MPM_APP_NAME,
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        SetWindowTextW(window->cleaner_status_label, L"Cleanup cancelled by user.");
        return;
    }

    window->cleaner_mode_execute = 1;
    window->cleaner_requested_cats = approved;
    InterlockedExchange(&window->cleaner_cancel_flag, 0);

    EnterCriticalSection(&window->cleaner_cs);
    memset(&window->cleaner_shared_summary, 0, sizeof(window->cleaner_shared_summary));
    window->cleaner_final_status = MPM_OK;
    LeaveCriticalSection(&window->cleaner_cs);

    window->cleaner_running = 1;
    mpm_window_set_cleaner_buttons(window, 1);
    SetWindowTextW(window->cleaner_status_label, L"Cleaning approved items...");

    window->cleaner_thread = CreateThread(NULL, 0, mpm_cleaner_thread_proc, window, 0, NULL);
    if (window->cleaner_thread == NULL) {
        window->cleaner_running = 0;
        mpm_window_set_cleaner_buttons(window, 0);
        SetWindowTextW(window->cleaner_status_label, L"Failed to start cleanup worker thread.");
    }
}

static void mpm_window_cancel_cleaner(MpmWindow *window) {
    if (!window->cleaner_running) {
        return;
    }
    InterlockedExchange(&window->cleaner_cancel_flag, 1);
    EnableWindow(window->cleaner_cancel_button, FALSE);
    SetWindowTextW(window->cleaner_status_label, L"Cancelling...");
}

static void mpm_window_format_cleaner_preview(const MpmCleanupPlan *plan,
                                              wchar_t *buf,
                                              size_t buf_cap) {
    const MpmCleanupSummary *s = &plan->preview_summary;
    wchar_t total_str[32];
    wchar_t line[512];

    buf[0] = L'\0';
    mpm_storage_format_size(s->total_bytes, total_str, sizeof(total_str) / sizeof(total_str[0]));

    swprintf(line,
             sizeof(line) / sizeof(line[0]),
             L"Preview Summary (No files have been deleted yet)\r\n"
             L"----------------------------------------------------------------------\r\n"
             L"Estimated Reclaimable Space: %ls (%llu bytes)\r\n"
             L"Candidate Files: %llu   |   Candidate Folders: %llu   |   Skipped/Protected: %llu\r\n\r\n",
             total_str,
             (unsigned long long)s->total_bytes,
             (unsigned long long)s->file_count,
             (unsigned long long)s->folder_count,
             (unsigned long long)s->skipped_count);
    append_wstr(buf, buf_cap, line);

    if ((plan->scanned_categories & MPM_CLEAN_USER_TEMP) != 0) {
        wchar_t sz[32];
        mpm_storage_format_size(s->user_temp_bytes, sz, sizeof(sz) / sizeof(sz[0]));
        swprintf(line, sizeof(line) / sizeof(line[0]),
                 L"• Current User TEMP (%ls):  %llu files  (%ls)\r\n",
                 plan->user_temp_root[0] ? plan->user_temp_root : L"Unavailable",
                 (unsigned long long)s->user_temp_files,
                 sz);
        append_wstr(buf, buf_cap, line);
    }

    if ((plan->scanned_categories & MPM_CLEAN_WIN_TEMP) != 0) {
        wchar_t sz[32];
        mpm_storage_format_size(s->win_temp_bytes, sz, sizeof(sz) / sizeof(sz[0]));
        swprintf(line, sizeof(line) / sizeof(line[0]),
                 L"• Windows Temp (%ls):  %llu files  (%ls)\r\n",
                 plan->win_temp_root[0] ? plan->win_temp_root : L"Unavailable",
                 (unsigned long long)s->win_temp_files,
                 sz);
        append_wstr(buf, buf_cap, line);
    }

    if ((plan->scanned_categories & MPM_CLEAN_RECYCLE_BIN) != 0) {
        if (s->recycle_bin_available) {
            wchar_t sz[32];
            mpm_storage_format_size(s->recycle_bin_bytes, sz, sizeof(sz) / sizeof(sz[0]));
            swprintf(line, sizeof(line) / sizeof(line[0]),
                     L"• Recycle Bin:  %llu items  (%ls)  [WARNING: may not be recoverable!]\r\n",
                     (unsigned long long)s->recycle_bin_items,
                     sz);
        } else {
            swprintf(line, sizeof(line) / sizeof(line[0]),
                     L"• Recycle Bin:  Unavailable\r\n");
        }
        append_wstr(buf, buf_cap, line);
    }

    if (s->was_truncated) {
        append_wstr(buf, buf_cap,
                    L"\r\nNote: Candidate list capped at 100,000 items for memory safety.\r\n");
    }

    append_wstr(buf, buf_cap,
                L"\r\nClick 'Clean Selected...' to review and confirm deletion.");
}

static void mpm_window_format_cleaner_report(const MpmCleanupSummary *report,
                                             wchar_t *buf,
                                             size_t buf_cap) {
    wchar_t reclaimed_str[32];

    mpm_storage_format_size(report->reclaimed_bytes,
                            reclaimed_str,
                            sizeof(reclaimed_str) / sizeof(reclaimed_str[0]));

    swprintf(buf,
             buf_cap,
             L"Cleanup Report\r\n"
             L"----------------------------------------------------------------------\r\n"
             L"Actual Reclaimed Space: %ls (%llu bytes)\r\n"
             L"Deleted Files: %llu\r\n"
             L"Deleted Empty Folders: %llu\r\n"
             L"Failed Items: %llu\r\n"
             L"Skipped / Locked / Changed Items: %llu\r\n"
             L"Recycle Bin Emptied: %ls\r\n\r\n"
             L"Summary logged locally to %%LOCALAPPDATA%%\\MyPCManager\\activity.log\r\n"
             L"(No personal filenames or file contents were recorded.)",
             reclaimed_str,
             (unsigned long long)report->reclaimed_bytes,
             (unsigned long long)report->deleted_files,
             (unsigned long long)report->deleted_folders,
             (unsigned long long)report->failed_count,
             (unsigned long long)report->skipped_count,
             report->recycle_bin_emptied ? L"Yes" : L"No");
}

static void mpm_window_layout_cleaner_controls(MpmWindow *window,
                                               int client_width,
                                               int client_height) {
    int pad = MPM_WINDOW_PADDING_PX;
    int inner_w = client_width - (pad * 2);
    int y = mpm_panel_top_y();
    int btn_h = 26;
    int report_h;

    if (inner_w < 300) {
        inner_w = 300;
    }

    MoveWindow(window->cleaner_heading, pad, y, inner_w, 20, TRUE);
    y += 26;

    MoveWindow(window->cleaner_user_temp_check, pad, y, inner_w, 22, TRUE);
    y += 24;
    MoveWindow(window->cleaner_win_temp_check, pad, y, inner_w, 22, TRUE);
    y += 24;
    MoveWindow(window->cleaner_recycle_check, pad, y, inner_w, 22, TRUE);
    y += 30;

    MoveWindow(window->cleaner_scan_button, pad, y, 96, btn_h, TRUE);
    MoveWindow(window->cleaner_clean_button, pad + 104, y, 132, btn_h, TRUE);
    MoveWindow(window->cleaner_cancel_button, pad + 244, y, 88, btn_h, TRUE);
    y += btn_h + 10;

    MoveWindow(window->cleaner_status_label, pad, y, inner_w, 20, TRUE);
    y += 24;

    report_h = client_height - y - pad;
    if (report_h < 80) {
        report_h = 80;
    }
    MoveWindow(window->cleaner_report_edit, pad, y, inner_w, report_h, TRUE);
}

static void mpm_window_create_cleaner_controls(HWND hwnd, MpmWindow *window) {
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
    RECT client;

    window->cleaner_heading = CreateWindowExW(
        0, L"STATIC",
        L"Safe Cleaner  —  Scan First, Preview, Then Delete Approved Items Only",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->cleaner_user_temp_check = CreateWindowExW(
        0, L"BUTTON",
        L"Current user's temporary files (%TEMP%)",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_CLEANER_USER_TEMP, window->instance, NULL);

    window->cleaner_win_temp_check = CreateWindowExW(
        0, L"BUTTON",
        L"Windows temporary files (accessible items only; no permission bypass)",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_CLEANER_WIN_TEMP, window->instance, NULL);

    window->cleaner_recycle_check = CreateWindowExW(
        0, L"BUTTON",
        L"Recycle Bin (optional — emptied items may NOT be recoverable)",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_CLEANER_RECYCLE, window->instance, NULL);

    window->cleaner_scan_button = CreateWindowExW(
        0, L"BUTTON", L"Scan",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_CLEANER_SCAN, window->instance, NULL);

    window->cleaner_clean_button = CreateWindowExW(
        0, L"BUTTON", L"Clean Selected...",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | WS_DISABLED,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_CLEANER_CLEAN, window->instance, NULL);

    window->cleaner_cancel_button = CreateWindowExW(
        0, L"BUTTON", L"Cancel",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | WS_DISABLED,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_CLEANER_CANCEL, window->instance, NULL);

    window->cleaner_status_label = CreateWindowExW(
        0, L"STATIC", L"Ready — select categories and click Scan to preview.",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->cleaner_report_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    /* Default: safe temp folders ON, Recycle Bin OFF. */
    SendMessageW(window->cleaner_user_temp_check, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(window->cleaner_win_temp_check, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(window->cleaner_recycle_check, BM_SETCHECK, BST_UNCHECKED, 0);

    mpm_window_apply_font(window->cleaner_heading, font);
    mpm_window_apply_font(window->cleaner_user_temp_check, font);
    mpm_window_apply_font(window->cleaner_win_temp_check, font);
    mpm_window_apply_font(window->cleaner_recycle_check, font);
    mpm_window_apply_font(window->cleaner_scan_button, font);
    mpm_window_apply_font(window->cleaner_clean_button, font);
    mpm_window_apply_font(window->cleaner_cancel_button, font);
    mpm_window_apply_font(window->cleaner_status_label, font);
    mpm_window_apply_font(window->cleaner_report_edit, font);

    GetClientRect(hwnd, &client);
    mpm_window_layout_cleaner_controls(window, client.right, client.bottom);
}

static void mpm_window_stop_cleaner_thread(MpmWindow *window) {
    if (window->cleaner_thread != NULL) {
        InterlockedExchange(&window->cleaner_cancel_flag, 1);
        WaitForSingleObject(window->cleaner_thread, INFINITE);
        CloseHandle(window->cleaner_thread);
        window->cleaner_thread = NULL;
    }
    window->cleaner_running = 0;
}

/* -------------------------------------------------------------------------- */
/* Network Tools helpers                                                      */
/* -------------------------------------------------------------------------- */

static void mpm_window_populate_adapters(MpmWindow *window) {
    MpmNetworkAdapter adapters[32];
    size_t count = 0;
    size_t i;
    wchar_t *text;
    const size_t text_cap = 16384;
    MpmStatus status;

    if (window == NULL || window->net_adapters_edit == NULL) {
        return;
    }

    text = (wchar_t *)malloc(text_cap * sizeof(wchar_t));
    if (text == NULL) {
        SetWindowTextW(window->net_adapters_edit, L"Out of memory loading adapters.");
        return;
    }
    text[0] = L'\0';

    status = mpm_network_list_adapters(adapters, 32, &count);
    if (status != MPM_OK) {
        SetWindowTextW(window->net_adapters_edit, L"Failed to query Windows network adapters.");
        SetWindowTextW(window->net_status_label, L"Adapter enumeration failed.");
        free(text);
        return;
    }

    if (count == 0) {
        SetWindowTextW(window->net_adapters_edit, L"No network adapters found.");
        SetWindowTextW(window->net_status_label, L"No adapters detected.");
        free(text);
        return;
    }

    for (i = 0; i < count; ++i) {
        const MpmNetworkAdapter *a = &adapters[i];
        const wchar_t *state_tag;
        wchar_t entry[1024];

        if (!a->is_connected) {
            state_tag = a->is_virtual ? L"Disconnected (Virtual)" : L"Disconnected";
        } else if (a->is_virtual) {
            state_tag = L"Connected (Virtual)";
        } else if (a->has_gateway) {
            state_tag = L"Connected (Active)";
        } else {
            state_tag = L"Connected (Local only)";
        }

        swprintf(entry,
                 sizeof(entry) / sizeof(entry[0]),
                 L"%ls  [%ls | %ls]\r\n"
                 L"  Description: %ls\r\n"
                 L"  IPv4: %ls   |   Mask: %ls   |   Gateway: %ls\r\n"
                 L"  DNS: %ls   |   MAC: %ls\r\n\r\n",
                 a->friendly_name[0] ? a->friendly_name : L"(Unnamed)",
                 state_tag,
                 a->type_name,
                 a->description[0] ? a->description : L"Unavailable",
                 a->ipv4_address[0] ? a->ipv4_address : L"Unavailable",
                 a->subnet_mask[0] ? a->subnet_mask : L"Unavailable",
                 a->default_gateway[0] ? a->default_gateway : L"None",
                 a->dns_servers[0] ? a->dns_servers : L"None",
                 a->mac_address[0] ? a->mac_address : L"Unavailable");
        append_wstr(text, text_cap, entry);
    }

    SetWindowTextW(window->net_adapters_edit, text);
    {
        wchar_t msg[128];
        swprintf(msg, sizeof(msg) / sizeof(msg[0]), L"Loaded %zu adapter(s).", count);
        SetWindowTextW(window->net_status_label, msg);
    }
    window->net_adapters_loaded = 1;
    free(text);
}

static void mpm_window_set_net_buttons(MpmWindow *window, int running) {
    EnableWindow(window->net_refresh_button, !running);
    EnableWindow(window->net_ping_button, !running);
    EnableWindow(window->net_dns_button, !running);
    EnableWindow(window->net_flush_button, !running);
}

static DWORD WINAPI mpm_net_thread_proc(LPVOID param) {
    MpmWindow *window = (MpmWindow *)param;
    MpmNetworkTestResult local_result;
    MpmStatus status;

    memset(&local_result, 0, sizeof(local_result));

    if (window->net_mode_dns) {
        status = mpm_network_test_dns(window->net_target_copy, &local_result);
    } else {
        status = mpm_network_test_connectivity(window->net_target_copy,
                                               3000,
                                               &local_result);
    }

    if (window->net_cs_ready) {
        EnterCriticalSection(&window->net_cs);
        window->net_shared_result = local_result;
        window->net_final_status = status;
        LeaveCriticalSection(&window->net_cs);
    }

    PostMessageW(window->handle, MPM_WM_NET_DONE, 0, 0);
    return 0;
}

static void mpm_window_start_net_test(MpmWindow *window, int is_dns) {
    HWND input_ctrl;
    wchar_t target[MPM_NET_DESC_MAX];
    size_t len;

    if (window->net_running || !window->net_cs_ready) {
        return;
    }

    input_ctrl = is_dns ? window->net_host_edit : window->net_ip_edit;
    target[0] = L'\0';
    GetWindowTextW(input_ctrl, target, MPM_NET_DESC_MAX);
    if (target[0] == L'\0') {
        SetWindowTextW(window->net_status_label,
                       is_dns ? L"Enter a hostname to resolve (e.g., example.com)."
                              : L"Enter an IPv4 address to test (e.g., 1.1.1.1).");
        return;
    }

    len = wcslen(target);
    if (len >= MPM_NET_DESC_MAX) {
        len = MPM_NET_DESC_MAX - 1;
    }
    memcpy(window->net_target_copy, target, len * sizeof(wchar_t));
    window->net_target_copy[len] = L'\0';

    window->net_mode_dns = is_dns;
    window->net_running = 1;
    mpm_window_set_net_buttons(window, 1);
    SetWindowTextW(window->net_status_label,
                   is_dns ? L"Running DNS resolution test..."
                          : L"Running connectivity test (ICMP, up to 3 s)...");

    window->net_thread = CreateThread(NULL, 0, mpm_net_thread_proc, window, 0, NULL);
    if (window->net_thread == NULL) {
        window->net_running = 0;
        mpm_window_set_net_buttons(window, 0);
        SetWindowTextW(window->net_status_label, L"Failed to start network test thread.");
    }
}

static void mpm_window_handle_flush_dns(MpmWindow *window) {
    MpmStatus status;

    if (window->net_running) {
        return;
    }

    if (MessageBoxW(window->handle,
                    L"Flush the Windows DNS resolver cache?\r\n\r\n"
                    L"This clears cached hostname lookups only.\r\n"
                    L"It does NOT change your DNS server settings or disconnect your network.",
                    MPM_APP_NAME,
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        SetWindowTextW(window->net_status_label, L"DNS flush cancelled by user.");
        return;
    }

    status = mpm_network_flush_dns();
    if (status == MPM_OK) {
        SetWindowTextW(window->net_status_label,
                       L"DNS resolver cache flushed (DNS server settings unchanged).");
        SetWindowTextW(window->net_results_edit,
                       L"DNS Cache Flush\r\n"
                       L"----------------------------------------------------------------------\r\n"
                       L"Result: Success — Windows DNS resolver cache cleared.\r\n\r\n"
                       L"Note: Flushing the cache does NOT change your configured DNS servers,\r\n"
                       L"adapter settings, or Winsock state.");
    } else {
        SetWindowTextW(window->net_status_label,
                       L"Failed to flush Windows DNS resolver cache.");
        SetWindowTextW(window->net_results_edit,
                       L"DNS Cache Flush\r\n"
                       L"----------------------------------------------------------------------\r\n"
                       L"Result: Failed — Windows reported an error clearing the DNS cache.");
    }
}

static void mpm_window_stop_net_thread(MpmWindow *window) {
    if (window->net_thread != NULL) {
        WaitForSingleObject(window->net_thread, INFINITE);
        CloseHandle(window->net_thread);
        window->net_thread = NULL;
    }
    window->net_running = 0;
}

static void mpm_window_layout_net_controls(MpmWindow *window,
                                           int client_width,
                                           int client_height) {
    int pad = MPM_WINDOW_PADDING_PX;
    int inner_w = client_width - (pad * 2);
    int y = mpm_panel_top_y();
    int adapters_h = 166;
    int results_h;
    int x;

    if (inner_w < 300) {
        inner_w = 300;
    }

    MoveWindow(window->net_heading, pad, y, inner_w, 20, TRUE);
    y += 22;

    MoveWindow(window->net_adapters_edit, pad, y, inner_w, adapters_h, TRUE);
    y += adapters_h + 10;

    x = pad;
    MoveWindow(window->net_ip_label, x, y + 4, 24, 18, TRUE);
    x += 28;
    MoveWindow(window->net_ip_edit, x, y, 130, 24, TRUE);
    x += 144;
    MoveWindow(window->net_host_label, x, y + 4, 38, 18, TRUE);
    x += 42;
    MoveWindow(window->net_host_edit, x, y, 180, 24, TRUE);
    y += 32;

    x = pad;
    MoveWindow(window->net_refresh_button, x, y, 120, 26, TRUE);
    x += 128;
    MoveWindow(window->net_ping_button, x, y, 124, 26, TRUE);
    x += 132;
    MoveWindow(window->net_dns_button, x, y, 90, 26, TRUE);
    x += 98;
    MoveWindow(window->net_flush_button, x, y, 132, 26, TRUE);
    y += 34;

    MoveWindow(window->net_status_label, pad, y, inner_w, 20, TRUE);
    y += 22;

    results_h = client_height - y - pad;
    if (results_h < 76) {
        results_h = 76;
    }
    MoveWindow(window->net_results_edit, pad, y, inner_w, results_h, TRUE);
}

static void mpm_window_create_net_controls(HWND hwnd, MpmWindow *window) {
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
    RECT client;

    window->net_heading = CreateWindowExW(
        0, L"STATIC",
        L"Network Tools  —  Adapters, Read-Only Diagnostics & DNS Cache Flush",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_adapters_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_ip_label = CreateWindowExW(
        0, L"STATIC", L"IP:",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_ip_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"1.1.1.1",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_host_label = CreateWindowExW(
        0, L"STATIC", L"Host:",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_host_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"example.com",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_refresh_button = CreateWindowExW(
        0, L"BUTTON", L"Refresh Adapters",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_NET_REFRESH, window->instance, NULL);

    window->net_ping_button = CreateWindowExW(
        0, L"BUTTON", L"Test Connectivity",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_NET_PING, window->instance, NULL);

    window->net_dns_button = CreateWindowExW(
        0, L"BUTTON", L"Test DNS",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_NET_DNS, window->instance, NULL);

    window->net_flush_button = CreateWindowExW(
        0, L"BUTTON", L"Flush DNS Cache...",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_NET_FLUSH, window->instance, NULL);

    window->net_status_label = CreateWindowExW(
        0, L"STATIC", L"Ready. Flushing DNS does not change DNS server settings.",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    window->net_results_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    mpm_window_apply_font(window->net_heading, font);
    mpm_window_apply_font(window->net_adapters_edit, font);
    mpm_window_apply_font(window->net_ip_label, font);
    mpm_window_apply_font(window->net_ip_edit, font);
    mpm_window_apply_font(window->net_host_label, font);
    mpm_window_apply_font(window->net_host_edit, font);
    mpm_window_apply_font(window->net_refresh_button, font);
    mpm_window_apply_font(window->net_ping_button, font);
    mpm_window_apply_font(window->net_dns_button, font);
    mpm_window_apply_font(window->net_flush_button, font);
    mpm_window_apply_font(window->net_status_label, font);
    mpm_window_apply_font(window->net_results_edit, font);

    GetClientRect(hwnd, &client);
    mpm_window_layout_net_controls(window, client.right, client.bottom);
}

#define MPM_STARTUP_DISPLAY_CAP 128
#define MPM_PROCESS_DISPLAY_CAP 2048

static void mpm_window_populate_startup_apps(MpmWindow *window) {
    MpmStartupEntry *entries;
    wchar_t *text;
    size_t count = 0;
    size_t i;
    const size_t text_cap = MPM_STARTUP_DISPLAY_CAP * 800u;
    MpmStatus status;

    if (window == NULL || window->startup_entries_edit == NULL) {
        return;
    }

    entries = (MpmStartupEntry *)calloc(MPM_STARTUP_DISPLAY_CAP,
                                        sizeof(*entries));
    text = (wchar_t *)calloc(text_cap, sizeof(*text));
    if (entries == NULL || text == NULL) {
        free(entries);
        free(text);
        SetWindowTextW(window->startup_status_label,
                       L"Not enough memory to load startup entries.");
        return;
    }

    status = mpm_maintenance_list_startup_apps(entries,
                                               MPM_STARTUP_DISPLAY_CAP,
                                               &count);
    if (status != MPM_OK) {
        SetWindowTextW(window->startup_status_label,
                       L"Could not read startup entries.");
        SetWindowTextW(window->startup_entries_edit, L"");
        free(entries);
        free(text);
        return;
    }

    if (count == 0) {
        wcscpy(text, L"No entries were found in the accessible startup locations.");
    } else {
        for (i = 0; i < count; ++i) {
            wchar_t line[900];
            const wchar_t *enabled_text = entries[i].is_enabled == 1
                                              ? L"Enabled"
                                              : (entries[i].is_enabled == 0
                                                     ? L"Disabled"
                                                     : L"Enable state not queried");
            swprintf(line,
                     sizeof(line) / sizeof(line[0]),
                     L"%ls  |  %ls  |  %ls\r\n  %ls\r\n\r\n",
                     entries[i].name,
                     entries[i].source,
                     enabled_text,
                     entries[i].command);
            append_wstr(text, text_cap, line);
        }
    }

    SetWindowTextW(window->startup_entries_edit, text);
    if (count == MPM_STARTUP_DISPLAY_CAP) {
        SetWindowTextW(window->startup_status_label,
                       L"Showing the first 128 entries.");
    } else {
        wchar_t status_text[96];
        swprintf(status_text,
                 sizeof(status_text) / sizeof(status_text[0]),
                 L"Found %zu startup item(s).",
                 count);
        SetWindowTextW(window->startup_status_label, status_text);
    }

    window->startup_entries_loaded = 1;
    free(entries);
    free(text);
}

static DWORD WINAPI mpm_window_process_thread_proc(LPVOID param) {
    MpmWindow *window = (MpmWindow *)param;

    window->process_final_status = mpm_maintenance_list_processes(
        window->process_entries,
        MPM_PROCESS_DISPLAY_CAP,
        &window->process_entry_count);
    PostMessageW(window->handle, MPM_WM_PROCESS_DONE, 0, 0);
    return 0;
}

static void mpm_window_start_process_refresh(MpmWindow *window) {
    if (window->process_refresh_running) {
        return;
    }

    free(window->process_entries);
    window->process_entries = (MpmProcessInfo *)calloc(
        MPM_PROCESS_DISPLAY_CAP, sizeof(*window->process_entries));
    if (window->process_entries == NULL) {
        SetWindowTextW(window->processes_status_label,
                       L"Not enough memory to list processes.");
        return;
    }

    window->process_entry_count = 0;
    window->process_refresh_running = 1;
    EnableWindow(window->processes_refresh_button, FALSE);
    SetWindowTextW(window->processes_status_label, L"Refreshing process list...");
    SetWindowTextW(window->processes_edit, L"");

    window->process_thread = CreateThread(NULL,
                                          0,
                                          mpm_window_process_thread_proc,
                                          window,
                                          0,
                                          NULL);
    if (window->process_thread == NULL) {
        window->process_refresh_running = 0;
        free(window->process_entries);
        window->process_entries = NULL;
        EnableWindow(window->processes_refresh_button, TRUE);
        SetWindowTextW(window->processes_status_label,
                       L"Failed to start process refresh.");
    }
}

static void mpm_window_finish_process_refresh(MpmWindow *window) {
    wchar_t *text;
    wchar_t line[1200];
    const size_t text_cap = MPM_PROCESS_DISPLAY_CAP * 1200u;
    size_t i;

    if (window->process_thread != NULL) {
        WaitForSingleObject(window->process_thread, INFINITE);
        CloseHandle(window->process_thread);
        window->process_thread = NULL;
    }
    window->process_refresh_running = 0;
    EnableWindow(window->processes_refresh_button, TRUE);

    if (window->process_final_status != MPM_OK) {
        SetWindowTextW(window->processes_status_label,
                       L"Process enumeration failed.");
        SetWindowTextW(window->processes_edit, L"");
        return;
    }

    text = (wchar_t *)calloc(text_cap, sizeof(*text));
    if (text == NULL) {
        SetWindowTextW(window->processes_status_label,
                       L"Not enough memory to format process list.");
        return;
    }

    swprintf(text,
             text_cap,
             L"PID      Working Set (MiB)   Status           Process                 Executable Path\r\n"
             L"----------------------------------------------------------------------------------------------------\r\n");
    for (i = 0; i < window->process_entry_count; ++i) {
        const MpmProcessInfo *entry = &window->process_entries[i];
        wchar_t memory_text[32];
        const wchar_t *status_text = !entry->status_valid
                                         ? L"Unavailable"
                                         : (entry->is_running ? L"Running" : L"Exited");
        const wchar_t *path_text = entry->path_valid
                                       ? entry->executable_path
                                       : L"Unavailable";

        if (entry->memory_valid) {
            swprintf(memory_text,
                     sizeof(memory_text) / sizeof(memory_text[0]),
                     L"%.1f",
                     (double)entry->working_set_bytes / (1024.0 * 1024.0));
        } else {
            wcscpy(memory_text, L"Unavailable");
        }

        swprintf(line,
                 sizeof(line) / sizeof(line[0]),
                 L"%-8u %-19ls %-16ls %-24ls %ls\r\n",
                 (unsigned int)entry->process_id,
                 memory_text,
                 status_text,
                 entry->name,
                 path_text);
        append_wstr(text, text_cap, line);
    }

    SetWindowTextW(window->processes_edit, text);
    if (window->process_entry_count == MPM_PROCESS_DISPLAY_CAP) {
        SetWindowTextW(window->processes_status_label,
                       L"Showing the first 2048 processes; some details may be unavailable.");
    } else {
        wchar_t status_text[96];
        swprintf(status_text,
                 sizeof(status_text) / sizeof(status_text[0]),
                 L"Found %zu process(es).",
                 window->process_entry_count);
        SetWindowTextW(window->processes_status_label, status_text);
    }
    free(text);
}

static const wchar_t *mpm_service_state_name(const MpmServiceInfo *service) {
    if (service->exists < 0) {
        return L"Unavailable";
    }
    if (service->exists == 0) {
        return L"Not installed";
    }
    if (!service->status_valid) {
        return L"Status unavailable";
    }

    switch (service->state) {
        case SERVICE_STOPPED:          return L"Stopped";
        case SERVICE_START_PENDING:    return L"Start pending";
        case SERVICE_STOP_PENDING:     return L"Stop pending";
        case SERVICE_RUNNING:          return L"Running";
        case SERVICE_CONTINUE_PENDING: return L"Continue pending";
        case SERVICE_PAUSE_PENDING:    return L"Pause pending";
        case SERVICE_PAUSED:           return L"Paused";
        default:                       return L"Unknown state";
    }
}

static void mpm_window_refresh_update_status(MpmWindow *window) {
    MpmWindowsUpdateInfo info;
    MpmStatus status;
    wchar_t text[768];

    status = mpm_maintenance_get_windows_update_info(&info);
    if (status != MPM_OK) {
        SetWindowTextW(window->update_status_edit,
                       L"Windows Update service status is unavailable.\r\n"
                       L"Recent update history was not queried. This does not indicate that no updates exist.");
        window->update_status_loaded = 1;
        return;
    }

    swprintf(text,
             sizeof(text) / sizeof(text[0]),
             L"Windows Update (wuauserv): %ls\r\n"
             L"Update Orchestrator (UsoSvc): %ls\r\n"
             L"Background Transfer (BITS): %ls\r\n"
             L"Limited status only: recent update history and update compliance are not queried. This does not mean Windows is up to date.",
             mpm_service_state_name(&info.windows_update),
             mpm_service_state_name(&info.update_orchestrator),
             mpm_service_state_name(&info.background_transfer));
    SetWindowTextW(window->update_status_edit, text);
    window->update_status_loaded = 1;
}

static void mpm_window_layout_startup_controls(MpmWindow *window,
                                               int client_width,
                                               int client_height) {
    int pad = MPM_WINDOW_PADDING_PX;
    int inner_w = client_width - pad * 2;
    int y = mpm_panel_top_y();
    int update_h;

    if (inner_w < 300) {
        inner_w = 300;
    }

    MoveWindow(window->processes_heading, pad, y + 4, 150, 22, TRUE);
    MoveWindow(window->processes_refresh_button, pad + 158, y, 130, 26, TRUE);
    MoveWindow(window->processes_status_label, pad + 298, y + 4, inner_w - 298, 20, TRUE);
    y += 30;
    MoveWindow(window->processes_edit, pad, y, inner_w, 180, TRUE);
    y += 186;

    MoveWindow(window->startup_heading, pad, y + 4, 170, 22, TRUE);
    MoveWindow(window->startup_refresh_button, pad + 178, y, 120, 26, TRUE);
    MoveWindow(window->startup_status_label, pad + 308, y + 4, inner_w - 308, 20, TRUE);
    y += 30;
    MoveWindow(window->startup_entries_edit, pad, y, inner_w, 108, TRUE);
    y += 114;

    MoveWindow(window->update_heading, pad, y + 4, 190, 22, TRUE);
    MoveWindow(window->update_refresh_button, pad + 198, y, 140, 26, TRUE);
    y += 30;
    update_h = client_height - y - pad;
    if (update_h < 82) {
        update_h = 82;
    }
    MoveWindow(window->update_status_edit, pad, y, inner_w, update_h, TRUE);
}

static void mpm_window_create_startup_controls(HWND hwnd, MpmWindow *window) {
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
    RECT client;

    window->processes_heading = CreateWindowExW(
        0, L"STATIC", L"Running processes (snapshot)",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    window->processes_refresh_button = CreateWindowExW(
        0, L"BUTTON", L"Refresh Processes",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_PROCESS_REFRESH, window->instance, NULL);
    window->processes_status_label = CreateWindowExW(
        0, L"STATIC", L"Manual refresh; protected process details may be unavailable.",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    window->processes_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    SendMessageW(window->processes_edit,
                 EM_SETLIMITTEXT,
                 (WPARAM)(MPM_PROCESS_DISPLAY_CAP * 1200u),
                 0);

    window->startup_heading = CreateWindowExW(
        0, L"STATIC", L"Startup applications (read-only)",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    window->startup_refresh_button = CreateWindowExW(
        0, L"BUTTON", L"Refresh Startup",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_STARTUP_REFRESH, window->instance, NULL);
    window->startup_status_label = CreateWindowExW(
        0, L"STATIC", L"Entries are read from startup registry keys and folders.",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    window->startup_entries_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    SendMessageW(window->startup_entries_edit,
                 EM_SETLIMITTEXT,
                 (WPARAM)(MPM_STARTUP_DISPLAY_CAP * 800u),
                 0);

    window->update_heading = CreateWindowExW(
        0, L"STATIC", L"Windows Update service overview (limited)",
        WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);
    window->update_refresh_button = CreateWindowExW(
        0, L"BUTTON", L"Refresh Update Status",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 0, 0,
        hwnd, (HMENU)(INT_PTR)MPM_ID_UPDATE_REFRESH, window->instance, NULL);
    window->update_status_edit = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"Update services have not been queried yet.",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 0, 0,
        hwnd, NULL, window->instance, NULL);

    mpm_window_apply_font(window->processes_heading, font);
    mpm_window_apply_font(window->processes_refresh_button, font);
    mpm_window_apply_font(window->processes_status_label, font);
    mpm_window_apply_font(window->processes_edit,
                          GetStockObject(SYSTEM_FIXED_FONT));
    mpm_window_apply_font(window->startup_heading, font);
    mpm_window_apply_font(window->startup_refresh_button, font);
    mpm_window_apply_font(window->startup_status_label, font);
    mpm_window_apply_font(window->startup_entries_edit, font);
    mpm_window_apply_font(window->update_heading, font);
    mpm_window_apply_font(window->update_refresh_button, font);
    mpm_window_apply_font(window->update_status_edit, font);

    GetClientRect(hwnd, &client);
    mpm_window_layout_startup_controls(window, client.right, client.bottom);
}

static void mpm_window_stop_process_thread(MpmWindow *window) {
    if (window->process_thread != NULL) {
        WaitForSingleObject(window->process_thread, INFINITE);
        CloseHandle(window->process_thread);
        window->process_thread = NULL;
    }
    window->process_refresh_running = 0;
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
                InitializeCriticalSection(&window->cleaner_cs);
                window->cleaner_cs_ready = 1;
                InitializeCriticalSection(&window->net_cs);
                window->net_cs_ready = 1;

                mpm_monitor_init_cpu_sampler(&window->cpu_sampler);
                mpm_window_refresh_metrics(window);
                if (SetTimer(hwnd,
                             MPM_MONITOR_TIMER_ID,
                             MPM_MONITOR_INTERVAL_MS,
                             NULL) != 0) {
                    window->timer_active = 1;
                }

                window->active_view = MPM_VIEW_STORAGE;
                mpm_window_create_tabs(hwnd, window);
                mpm_window_create_storage_controls(hwnd, window);
                mpm_window_create_power_controls(hwnd, window);
                mpm_window_create_cleaner_controls(hwnd, window);
                mpm_window_create_net_controls(hwnd, window);
                mpm_window_create_startup_controls(hwnd, window);
                mpm_window_update_view_visibility(window);
            }
            return 0;

        case WM_SIZE:
            if (window != NULL) {
                int cw = (int)LOWORD(lparam);
                int ch = (int)HIWORD(lparam);
                mpm_window_layout_tabs(window);
                mpm_window_layout_storage_controls(window, cw, ch);
                mpm_window_layout_power_controls(window, cw);
                mpm_window_layout_cleaner_controls(window, cw, ch);
                mpm_window_layout_net_controls(window, cw, ch);
                mpm_window_layout_startup_controls(window, cw, ch);
            }
            return 0;

        case WM_COMMAND:
            if (window != NULL && HIWORD(wparam) == BN_CLICKED) {
                switch (LOWORD(wparam)) {
                    case MPM_ID_TAB_STORAGE:
                        window->active_view = MPM_VIEW_STORAGE;
                        mpm_window_update_view_visibility(window);
                        return 0;
                    case MPM_ID_TAB_POWER:
                        window->active_view = MPM_VIEW_POWER;
                        mpm_window_update_view_visibility(window);
                        return 0;
                    case MPM_ID_TAB_CLEANER:
                        window->active_view = MPM_VIEW_CLEANER;
                        mpm_window_update_view_visibility(window);
                        return 0;
                    case MPM_ID_TAB_NETWORK:
                        window->active_view = MPM_VIEW_NETWORK;
                        mpm_window_update_view_visibility(window);
                        if (!window->net_adapters_loaded) {
                            mpm_window_populate_adapters(window);
                        }
                        return 0;
                    case MPM_ID_TAB_STARTUP:
                        window->active_view = MPM_VIEW_STARTUP;
                        mpm_window_update_view_visibility(window);
                        if (window->process_entries == NULL &&
                            !window->process_refresh_running) {
                            mpm_window_start_process_refresh(window);
                        }
                        if (!window->startup_entries_loaded) {
                            mpm_window_populate_startup_apps(window);
                        }
                        if (!window->update_status_loaded) {
                            mpm_window_refresh_update_status(window);
                        }
                        return 0;
                    case MPM_ID_STORAGE_BROWSE:
                        mpm_window_pick_folder(window);
                        return 0;
                    case MPM_ID_STORAGE_SCAN:
                        mpm_window_start_scan(window);
                        return 0;
                    case MPM_ID_STORAGE_CANCEL:
                        mpm_window_cancel_scan(window);
                        return 0;
                    case MPM_ID_POWER_SCHEDULE:
                        mpm_window_handle_power_schedule(window);
                        return 0;
                    case MPM_ID_POWER_CANCEL:
                        mpm_window_handle_power_cancel(window);
                        return 0;
                    case MPM_ID_POWER_SHUTDOWN_NOW:
                        mpm_window_handle_power_immediate(window, 0);
                        return 0;
                    case MPM_ID_POWER_RESTART_NOW:
                        mpm_window_handle_power_immediate(window, 1);
                        return 0;
                    case MPM_ID_CLEANER_USER_TEMP:
                    case MPM_ID_CLEANER_WIN_TEMP:
                    case MPM_ID_CLEANER_RECYCLE:
                        mpm_window_invalidate_cleaner_plan(window);
                        return 0;
                    case MPM_ID_CLEANER_SCAN:
                        mpm_window_start_cleaner_scan(window);
                        return 0;
                    case MPM_ID_CLEANER_CLEAN:
                        mpm_window_start_cleaner_execute(window);
                        return 0;
                    case MPM_ID_CLEANER_CANCEL:
                        mpm_window_cancel_cleaner(window);
                        return 0;
                    case MPM_ID_NET_REFRESH:
                        mpm_window_populate_adapters(window);
                        return 0;
                    case MPM_ID_NET_PING:
                        mpm_window_start_net_test(window, 0);
                        return 0;
                    case MPM_ID_NET_DNS:
                        mpm_window_start_net_test(window, 1);
                        return 0;
                    case MPM_ID_NET_FLUSH:
                        mpm_window_handle_flush_dns(window);
                        return 0;
                    case MPM_ID_STARTUP_REFRESH:
                        window->startup_entries_loaded = 0;
                        mpm_window_populate_startup_apps(window);
                        return 0;
                    case MPM_ID_PROCESS_REFRESH:
                        mpm_window_start_process_refresh(window);
                        return 0;
                    case MPM_ID_UPDATE_REFRESH:
                        window->update_status_loaded = 0;
                        mpm_window_refresh_update_status(window);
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
                if (window->power_schedule.is_active) {
                    mpm_window_update_power_countdown(window);
                }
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

        case MPM_WM_CLEANER_PROGRESS:
            if (window != NULL && window->cleaner_running && window->cleaner_cs_ready) {
                MpmCleanupSummary partial;
                wchar_t size_str[32];
                wchar_t status_text[256];

                EnterCriticalSection(&window->cleaner_cs);
                partial = window->cleaner_shared_summary;
                LeaveCriticalSection(&window->cleaner_cs);

                if (window->cleaner_mode_execute) {
                    mpm_storage_format_size(partial.reclaimed_bytes,
                                            size_str,
                                            sizeof(size_str) / sizeof(size_str[0]));
                    swprintf(status_text,
                             sizeof(status_text) / sizeof(status_text[0]),
                             L"Cleaning... %llu deleted, %llu failed, %llu skipped (%ls reclaimed)",
                             (unsigned long long)partial.deleted_files,
                             (unsigned long long)partial.failed_count,
                             (unsigned long long)partial.skipped_count,
                             size_str);
                } else {
                    mpm_storage_format_size(partial.total_bytes,
                                            size_str,
                                            sizeof(size_str) / sizeof(size_str[0]));
                    swprintf(status_text,
                             sizeof(status_text) / sizeof(status_text[0]),
                             L"Scanning... %llu files, %llu folders (%ls est., %llu skipped)",
                             (unsigned long long)partial.file_count,
                             (unsigned long long)partial.folder_count,
                             size_str,
                             (unsigned long long)partial.skipped_count);
                }
                SetWindowTextW(window->cleaner_status_label, status_text);
            }
            return 0;

        case MPM_WM_CLEANER_DONE:
            if (window != NULL && window->cleaner_cs_ready) {
                MpmCleanupSummary summary;
                MpmStatus final_status;
                wchar_t report_buf[4096];

                mpm_window_stop_cleaner_thread(window);

                EnterCriticalSection(&window->cleaner_cs);
                summary = window->cleaner_shared_summary;
                final_status = window->cleaner_final_status;
                if (!window->cleaner_mode_execute) {
                    mpm_cleaner_plan_free(&window->cleaner_plan);
                    window->cleaner_plan = window->cleaner_pending_plan;
                    memset(&window->cleaner_pending_plan,
                           0,
                           sizeof(window->cleaner_pending_plan));
                }
                LeaveCriticalSection(&window->cleaner_cs);

                if (window->cleaner_mode_execute) {
                    mpm_cleaner_plan_free(&window->cleaner_plan);
                    mpm_window_format_cleaner_report(&summary,
                                                     report_buf,
                                                     sizeof(report_buf) / sizeof(report_buf[0]));
                    SetWindowTextW(window->cleaner_report_edit, report_buf);
                    SetWindowTextW(window->cleaner_status_label,
                                   (final_status == MPM_ERR_CANCELLED)
                                       ? L"Cleanup cancelled (partial report below)."
                                       : L"Cleanup finished.");
                } else if (final_status == MPM_ERR_CANCELLED) {
                    mpm_cleaner_plan_free(&window->cleaner_plan);
                    SetWindowTextW(window->cleaner_status_label,
                                   L"Preview scan cancelled.");
                    SetWindowTextW(window->cleaner_report_edit,
                                   L"Scan cancelled before completion. No files were deleted.");
                } else if (final_status != MPM_OK) {
                    mpm_cleaner_plan_free(&window->cleaner_plan);
                    SetWindowTextW(window->cleaner_status_label,
                                   L"Preview scan failed.");
                } else {
                    mpm_window_format_cleaner_preview(&window->cleaner_plan,
                                                      report_buf,
                                                      sizeof(report_buf) / sizeof(report_buf[0]));
                    SetWindowTextW(window->cleaner_report_edit, report_buf);
                    SetWindowTextW(window->cleaner_status_label,
                                   L"Preview complete. No files were deleted.");
                }

                mpm_window_set_cleaner_buttons(window, 0);
            }
            return 0;

        case MPM_WM_NET_DONE:
            if (window != NULL && window->net_cs_ready) {
                MpmNetworkTestResult res;
                wchar_t text[1200];

                mpm_window_stop_net_thread(window);

                EnterCriticalSection(&window->net_cs);
                res = window->net_shared_result;
                LeaveCriticalSection(&window->net_cs);

                mpm_window_set_net_buttons(window, 0);
                SetWindowTextW(window->net_status_label, res.summary);

                swprintf(text,
                         sizeof(text) / sizeof(text[0]),
                         L"%ls\r\n"
                         L"----------------------------------------------------------------------\r\n"
                         L"Target: %ls\r\n"
                         L"Result: %ls\r\n"
                         L"Approx. Time: %u ms\r\n\r\n"
                         L"%ls",
                         window->net_mode_dns ? L"DNS Resolution Test"
                                              : L"Connectivity Test (ICMP)",
                         res.target,
                         res.summary,
                         (unsigned int)res.elapsed_ms,
                         res.details);
                SetWindowTextW(window->net_results_edit, text);
            }
            return 0;

        case MPM_WM_PROCESS_DONE:
            if (window != NULL) {
                mpm_window_finish_process_refresh(window);
            }
            return 0;

        case WM_CTLCOLORSTATIC:
            if (window != NULL) {
                HWND ctrl = (HWND)lparam;
                if (ctrl == window->storage_heading ||
                    ctrl == window->status_label ||
                    ctrl == window->power_heading ||
                    ctrl == window->power_delay_label ||
                    ctrl == window->power_countdown_label ||
                    ctrl == window->power_immediate_label ||
                    ctrl == window->power_status_label ||
                    ctrl == window->power_shutdown_radio ||
                    ctrl == window->power_restart_radio ||
                    ctrl == window->cleaner_heading ||
                    ctrl == window->cleaner_user_temp_check ||
                    ctrl == window->cleaner_win_temp_check ||
                    ctrl == window->cleaner_recycle_check ||
                    ctrl == window->cleaner_status_label ||
                    ctrl == window->net_heading ||
                    ctrl == window->net_ip_label ||
                    ctrl == window->net_host_label ||
                    ctrl == window->net_status_label) {
                    HDC hdc_static = (HDC)wparam;
                    SetBkMode(hdc_static, TRANSPARENT);
                    SetTextColor(hdc_static, GetSysColor(COLOR_WINDOWTEXT));
                    return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
                }
            }
            break;

        case WM_CLOSE:
            if (window != NULL && window->power_schedule.is_active) {
                const wchar_t *action_name =
                    (window->power_schedule.action == MPM_POWER_ACTION_RESTART)
                        ? L"restart"
                        : L"shutdown";
                wchar_t msg[320];
                swprintf(msg,
                         sizeof(msg) / sizeof(msg[0]),
                         L"A Windows %ls is currently scheduled.\r\n\r\n"
                         L"Closing My PC Manager will NOT cancel it — Windows will "
                         L"still execute the scheduled %ls.\r\n\r\n"
                         L"Close My PC Manager anyway?",
                         action_name,
                         action_name);
                if (MessageBoxW(hwnd,
                                msg,
                                MPM_APP_NAME,
                                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
                    return 0;
                }
            }
            DestroyWindow(hwnd);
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
                mpm_window_stop_cleaner_thread(window);
                mpm_window_stop_net_thread(window);
                mpm_window_stop_process_thread(window);
                free(window->process_entries);
                window->process_entries = NULL;
                mpm_cleaner_plan_free(&window->cleaner_plan);
                mpm_cleaner_plan_free(&window->cleaner_pending_plan);
                if (window->scan_cs_ready) {
                    DeleteCriticalSection(&window->scan_cs);
                    window->scan_cs_ready = 0;
                }
                if (window->cleaner_cs_ready) {
                    DeleteCriticalSection(&window->cleaner_cs);
                    window->cleaner_cs_ready = 0;
                }
                if (window->net_cs_ready) {
                    DeleteCriticalSection(&window->net_cs);
                    window->net_cs_ready = 0;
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
