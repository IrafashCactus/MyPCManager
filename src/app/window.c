/**
 * @file window.c
 * @brief Native Win32 main window displaying live system monitoring metrics.
 */

#include "app/window.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define MPM_MONITOR_TIMER_ID    1
#define MPM_MONITOR_INTERVAL_MS 1000
#define MPM_BYTES_PER_GIB       (1024.0 * 1024.0 * 1024.0)
#define MPM_WINDOW_PADDING_PX   24

static const wchar_t *const MPM_WINDOW_CLASS_NAME = L"MyPCManagerMainWindow";

/**
 * @brief Refreshes CPU/RAM/Disk and battery snapshots into window state.
 */
static void mpm_window_refresh_metrics(MpmWindow *window) {
    if (window == NULL) {
        return;
    }

    window->monitor_status = mpm_monitor_sample(&window->cpu_sampler,
                                                &window->snapshot);
    window->battery_status = mpm_battery_query(&window->battery);
}

/**
 * @brief Formats the current monitoring state into a readable wide string.
 */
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

    /* CPU line */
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

    /* RAM line */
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

    /* Disk line (Windows system drive) */
    if (window->snapshot.disk_valid) {
        double total_gib = (double)window->snapshot.disk_total_bytes /
                           MPM_BYTES_PER_GIB;
        double used_gib = (double)window->snapshot.disk_used_bytes /
                          MPM_BYTES_PER_GIB;
        double free_gib = (double)window->snapshot.disk_free_bytes /
                          MPM_BYTES_PER_GIB;
        swprintf(disk_line,
                 sizeof(disk_line) / sizeof(disk_line[0]),
                 L"System Disk (%ls):\r\n"
                 L"  Used: %.2f GiB / %.2f GiB (%.1f%%)  |  Free: %.2f GiB",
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

    /* Battery line */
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
             L"My PC Manager — System Monitor\r\n"
             L"--------------------------------------------------\r\n\r\n"
             L"%ls\r\n\r\n"
             L"%ls\r\n\r\n"
             L"%ls\r\n\r\n"
             L"%ls\r\n\r\n"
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
        rect.top += MPM_WINDOW_PADDING_PX;
        rect.right -= MPM_WINDOW_PADDING_PX;
        rect.bottom -= MPM_WINDOW_PADDING_PX;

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
                mpm_monitor_init_cpu_sampler(&window->cpu_sampler);
                mpm_window_refresh_metrics(window);
                if (SetTimer(hwnd,
                             MPM_MONITOR_TIMER_ID,
                             MPM_MONITOR_INTERVAL_MS,
                             NULL) != 0) {
                    window->timer_active = 1;
                }
            }
            return 0;

        case WM_TIMER:
            if (wparam == MPM_MONITOR_TIMER_ID && window != NULL) {
                mpm_window_refresh_metrics(window);
                InvalidateRect(hwnd, NULL, TRUE);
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
                window->handle = NULL;
            }
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
    }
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
