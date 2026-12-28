#ifndef MPM_APP_WINDOW_H
#define MPM_APP_WINDOW_H

/**
 * @file window.h
 * @brief Native Win32 main window lifecycle declarations.
 */

#include <windows.h>

#include "common.h"
#include "modules/battery.h"
#include "modules/cleaner.h"
#include "modules/monitor.h"
#include "modules/maintenance.h"
#include "modules/network.h"
#include "modules/power.h"
#include "modules/storage.h"

/**
 * @brief Active lower panel shown beneath the live System Monitor readout.
 */
typedef enum MpmViewId {
    MPM_VIEW_STORAGE = 0,
    MPM_VIEW_POWER,
    MPM_VIEW_CLEANER,
    MPM_VIEW_NETWORK,
    MPM_VIEW_STARTUP
} MpmViewId;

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

    /* View switcher */
    MpmViewId active_view;
    HWND tab_storage_button;
    HWND tab_power_button;
    HWND tab_cleaner_button;
    HWND tab_network_button;
    HWND tab_startup_button;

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

    /* Safe Cleaner child controls & worker state */
    HWND cleaner_heading;
    HWND cleaner_user_temp_check;
    HWND cleaner_win_temp_check;
    HWND cleaner_recycle_check;
    HWND cleaner_scan_button;
    HWND cleaner_clean_button;
    HWND cleaner_cancel_button;
    HWND cleaner_status_label;
    HWND cleaner_report_edit;

    CRITICAL_SECTION cleaner_cs;
    int cleaner_cs_ready;
    HANDLE cleaner_thread;
    volatile LONG cleaner_cancel_flag;
    int cleaner_running;
    int cleaner_mode_execute; /* 0 = scan, 1 = execute */
    uint32_t cleaner_requested_cats;
    MpmStatus cleaner_final_status;
    MpmCleanupPlan cleaner_plan;
    MpmCleanupPlan cleaner_pending_plan;
    MpmCleanupSummary cleaner_shared_summary;

    /* Network Tools child controls & worker state */
    HWND net_heading;
    HWND net_adapters_edit;
    HWND net_ip_label;
    HWND net_ip_edit;
    HWND net_host_label;
    HWND net_host_edit;
    HWND net_refresh_button;
    HWND net_ping_button;
    HWND net_dns_button;
    HWND net_flush_button;
    HWND net_status_label;
    HWND net_results_edit;
    int net_adapters_loaded;

    /* Read-only Windows Maintenance panel */
    HWND processes_heading;
    HWND processes_refresh_button;
    HWND processes_status_label;
    HWND processes_edit;
    MpmProcessInfo *process_entries;
    size_t process_entry_count;
    MpmStatus process_final_status;
    HANDLE process_thread;
    int process_refresh_running;

    HWND startup_heading;
    HWND startup_refresh_button;
    HWND startup_status_label;
    HWND startup_entries_edit;
    int startup_entries_loaded;

    HWND update_heading;
    HWND update_refresh_button;
    HWND update_status_edit;
    int update_status_loaded;

    CRITICAL_SECTION net_cs;
    int net_cs_ready;
    HANDLE net_thread;
    int net_running;
    int net_mode_dns; /* 0 = ICMP connectivity, 1 = DNS lookup */
    wchar_t net_target_copy[MPM_NET_DESC_MAX];
    MpmStatus net_final_status;
    MpmNetworkTestResult net_shared_result;
} MpmWindow;

/**
 * @brief Registers the window class and creates the main application window.
 */
MpmStatus mpm_window_create(MpmWindow *window,
                            HINSTANCE instance,
                            const wchar_t *title,
                            int width,
                            int height);

/**
 * @brief Displays and updates the main window.
 */
MpmStatus mpm_window_show(const MpmWindow *window, int show_command);

/**
 * @brief Destroys the window handle (if alive) and unregisters its class.
 */
void mpm_window_destroy(MpmWindow *window);

#endif /* MPM_APP_WINDOW_H */
