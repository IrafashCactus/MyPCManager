/**
 * @file cxx_link_smoke.cpp
 * @brief Compile/link smoke check for C++ access to the C module APIs.
 *
 * The function pointers intentionally remain volatile globals so the linker
 * must resolve representative C symbols from every public module header.
 * Runtime setup performs only harmless read-only volume, storage and cleaner
 * preview operations; it never invokes cleaner execution or deletion.
 */

#include "modules/battery.h"
#include "modules/cleaner.h"
#include "modules/logger.h"
#include "modules/maintenance.h"
#include "modules/monitor.h"
#include "modules/network.h"
#include "modules/power.h"
#include "modules/storage.h"
#include "platform/windows_utils.h"
#include "gui/imgui_host.h"

MpmStatus (*volatile battery_query_symbol)(MpmBatteryInfo *) =
    &mpm_battery_query;
MpmStatus (*volatile cleaner_preview_symbol)(MpmCleanupSummary *) =
    &mpm_cleaner_preview;
MpmStatus (*volatile logger_init_symbol)(void) = &mpm_logger_init;
MpmStatus (*volatile startup_list_symbol)(MpmStartupEntry *, size_t, size_t *) =
    &mpm_maintenance_list_startup_apps;
MpmStatus (*volatile process_list_symbol)(MpmProcessInfo *, size_t, size_t *) =
    &mpm_maintenance_list_processes;
MpmStatus (*volatile update_info_symbol)(MpmWindowsUpdateInfo *) =
    &mpm_maintenance_get_windows_update_info;
MpmStatus (*volatile monitor_sample_symbol)(MpmCpuSampler *, MpmSystemSnapshot *) =
    &mpm_monitor_sample;
MpmStatus (*volatile network_dns_symbol)(const wchar_t *, MpmNetworkTestResult *) =
    &mpm_network_test_dns;
MpmStatus (*volatile power_parse_symbol)(const wchar_t *, MpmDelayUnit, uint32_t *) =
    &mpm_power_parse_delay;
MpmStatus (*volatile storage_volumes_symbol)(MpmVolumeInfo *, size_t, size_t *) =
    &mpm_storage_list_volumes;
MpmStatus (*volatile windows_error_symbol)(DWORD, wchar_t *, size_t) =
    &mpm_win32_format_error;

int main() {
    MpmCpuSampler sampler{};
    wchar_t size_text[32]{};
    MpmVolumeInfo volumes[32]{};
    size_t volume_count = 0;
    MpmStorageScanResult storage_result{};
    MpmCleanupPlan cleaner_plan{};
    wchar_t temp_path[1024]{};
    DWORD temp_length = GetTempPathW(
        static_cast<DWORD>(sizeof(temp_path) / sizeof(temp_path[0])), temp_path);

    mpm_monitor_init_cpu_sampler(&sampler);
    mpm_storage_format_size(0, size_text, sizeof(size_text) / sizeof(size_text[0]));
    mpm_storage_list_volumes(volumes, 32, &volume_count);
    if (temp_length > 0 && temp_length < sizeof(temp_path) / sizeof(temp_path[0])) {
        mpm_storage_scan_folder(temp_path, nullptr, nullptr, nullptr, &storage_result);
    }
    mpm_cleaner_scan(MPM_CLEAN_USER_TEMP, nullptr, nullptr, nullptr, &cleaner_plan);
    mpm_cleaner_plan_free(&cleaner_plan);

    return battery_query_symbol == nullptr || cleaner_preview_symbol == nullptr ||
                   logger_init_symbol == nullptr || startup_list_symbol == nullptr ||
                   process_list_symbol == nullptr || update_info_symbol == nullptr ||
                   monitor_sample_symbol == nullptr || network_dns_symbol == nullptr ||
                   power_parse_symbol == nullptr || storage_volumes_symbol == nullptr ||
                   windows_error_symbol == nullptr
               ? 1
               : 0;
}
