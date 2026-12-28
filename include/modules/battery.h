#ifndef MPM_MODULES_BATTERY_H
#define MPM_MODULES_BATTERY_H

/**
 * @file battery.h
 * @brief Battery charge state and health reporting declarations.
 */

#include <stdint.h>

#include "common.h"

/**
 * @brief Basic battery status information reported by Windows.
 */
typedef struct MpmBatteryInfo {
    int is_present;
    int is_charging;
    int is_plugged_in;             /* 1 = AC online, 0 = battery, -1 = unknown */
    int percent_valid;             /* 1 if charge_percent is known (0..100) */
    uint32_t charge_percent;
    uint32_t design_capacity_mwh;       /* Reserved for future IOCTL query */
    uint32_t full_charge_capacity_mwh;  /* Reserved for future IOCTL query */
} MpmBatteryInfo;

/**
 * @brief Reads current battery charge percentage and charging status.
 *
 * Uses GetSystemPowerStatus(). When no battery is present (for example on a
 * desktop PC) or Windows reports unknown status, returns MPM_OK with
 * is_present set to 0 so the caller can display an unavailable message.
 *
 * @param info Output structure populated with battery information.
 * @return MPM_OK on success, MPM_ERR_INVALID_ARG if info is NULL, or
 *         MPM_ERR_SYSTEM if GetSystemPowerStatus() fails.
 */
MpmStatus mpm_battery_query(MpmBatteryInfo *info);

#endif /* MPM_MODULES_BATTERY_H */
