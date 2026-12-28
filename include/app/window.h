#ifndef MPM_APP_WINDOW_H
#define MPM_APP_WINDOW_H

/**
 * @file window.h
 * @brief Native Win32 main window lifecycle declarations.
 */

#include <windows.h>

#include "common.h"
#include "modules/battery.h"
#include "modules/monitor.h"
#include "modules/power.h"
#include "modules/storage.h"

/**
 * @brief Holds state for the application's main Win32 window.
 */
typedef struct MpmWindow {
    HINSTANCE instance;
    HWND handle;
    const wchar_t *class_name;
    int width;
    int height;
    int is_registered;
    int timer_active;

    /* System Monitor state */
    MpmCpuSampler cpu_sampler;
    MpmSystemSnapshot snapshot;
    MpmBatteryInfo battery;
    MpmStatus monitor_status;
    MpmStatus battery_status;

    /* Storage Scanner child controls */
    HWND storage_heading;
    HWND drives_edit;
    HWND folder_edit;
    HWND browse_button;
    HWND scan_button;
    HWND cancel_button;
    HWND status_label;
    HWND results_edit;

    /* Storage Scanner worker state */
    wchar_t selected_folder[MPM_STORAGE_PATH_MAX];
    wchar_t scan_folder_copy[MPM_STORAGE_PATH_MAX];
    CRITICAL_SECTION scan_cs;
    int scan_cs_ready;
    HANDLE scan_thread;
    volatile LONG scan_cancel_flag;
    int scan_running;
    MpmStatus scan_final_status;
    MpmStorageScanResult scan_shared_result;

    /* Power Management child controls & state */
    HWND power_heading;
    HWND power_shutdown_radio;
    HWND power_restart_radio;
    HWND power_delay_label;
    HWND power_delay_edit;
    HWND power_unit_combo;
    HWND power_schedule_button;
    HWND power_cancel_button;
    HWND power_countdown_label;
    HWND power_immediate_label;
    HWND power_shutdown_now_button;
    HWND power_restart_now_button;
    HWND power_status_label;
    MpmPowerSchedule power_schedule;
} MpmWindow;

/**
 * @brief Registers the window class and creates the main application window.
 *
 * @param window Pointer to an uninitialized or zeroed MpmWindow structure.
 * @param instance Application module instance handle from wWinMain.
 * @param title Wide-string caption for the window title bar.
 * @param width Initial window width in pixels.
 * @param height Initial window height in pixels.
 * @return MPM_OK on success, or an error status on failure.
 */
MpmStatus mpm_window_create(MpmWindow *window,
                            HINSTANCE instance,
                            const wchar_t *title,
                            int width,
                            int height);

/**
 * @brief Displays and updates the main window.
 *
 * @param window Initialized MpmWindow pointer.
 * @param show_command Show flag passed to wWinMain (e.g., SW_SHOWDEFAULT).
 * @return MPM_OK on success, or MPM_ERR_INVALID_ARG if the window is invalid.
 */
MpmStatus mpm_window_show(const MpmWindow *window, int show_command);

/**
 * @brief Destroys the window handle (if alive) and unregisters its class.
 *
 * Safe to call multiple times or on a partially initialized structure.
 *
 * @param window Pointer to the MpmWindow to clean up.
 */
void mpm_window_destroy(MpmWindow *window);

#endif /* MPM_APP_WINDOW_H */
