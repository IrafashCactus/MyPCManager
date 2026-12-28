/**
 * @file battery.c
 * @brief Battery status reporting module using native Win32 APIs.
 */

#include "modules/battery.h"

#include <string.h>
#include <windows.h>

/* Win32 SYSTEM_POWER_STATUS constants (documented in winbase.h). */
#define MPM_AC_OFFLINE          0
#define MPM_AC_ONLINE           1
#define MPM_BATTERY_CHARGING    8
#define MPM_BATTERY_NONE        128
#define MPM_BATTERY_UNKNOWN     255

MpmStatus mpm_battery_query(MpmBatteryInfo *info) {
    SYSTEM_POWER_STATUS power_status;

    if (info == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(info, 0, sizeof(*info));
    info->is_plugged_in = -1;

    if (!GetSystemPowerStatus(&power_status)) {
        return MPM_ERR_SYSTEM;
    }

    if (power_status.ACLineStatus == MPM_AC_ONLINE) {
        info->is_plugged_in = 1;
    } else if (power_status.ACLineStatus == MPM_AC_OFFLINE) {
        info->is_plugged_in = 0;
    }

    /* No system battery detected. */
    if (power_status.BatteryFlag != MPM_BATTERY_UNKNOWN &&
        (power_status.BatteryFlag & MPM_BATTERY_NONE) != 0) {
        info->is_present = 0;
        return MPM_OK;
    }

    /* Battery state is completely unknown / unavailable. */
    if (power_status.BatteryFlag == MPM_BATTERY_UNKNOWN &&
        power_status.BatteryLifePercent == MPM_BATTERY_UNKNOWN) {
        info->is_present = 0;
        return MPM_OK;
    }

    info->is_present = 1;

    if (power_status.BatteryFlag != MPM_BATTERY_UNKNOWN &&
        (power_status.BatteryFlag & MPM_BATTERY_CHARGING) != 0) {
        info->is_charging = 1;
    }

    if (power_status.BatteryLifePercent <= 100) {
        info->percent_valid = 1;
        info->charge_percent = power_status.BatteryLifePercent;
    }

    /*
     * TODO: Populate design_capacity_mwh and full_charge_capacity_mwh via
     * SetupDi / IOCTL_BATTERY_QUERY_INFORMATION in a future health report.
     */
    return MPM_OK;
}
