#ifndef MPM_MODULES_BATTERY_H
#define MPM_MODULES_BATTERY_H

/**
 * @file battery.h
 * @brief Battery charge state and health reporting declarations.
 */

#include <stdint.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Basic battery status information reported by Windows.
 */
typedef struct MpmBatteryInfo {
    int is_present;
    int is_charging;
    int is_plugged_in;             /* 1 = AC online, 0 = battery, -1 = unknown */
    int percent_valid;             /* 1 if charge_percent is known (0..100) */
    uint32_t charge_percent;
    int capacity_valid;             /* 1 when Windows reports both capacities */
    uint32_t design_capacity_mwh;
    uint32_t full_charge_capacity_mwh;
} MpmBatteryInfo;

/**
 * @brief Reads charge status and, when available, battery capacity health.
 *
 * Uses GetSystemPowerStatus() and the Windows battery class interface. The
 * capacity fields are optional because some firmware does not expose them.
 * When no battery is present (for example on a desktop PC) or Windows reports
 * unknown status, returns MPM_OK with is_present set to 0.
 *
 * @param info Output structure populated with battery information.
 * @return MPM_OK on success, MPM_ERR_INVALID_ARG if info is NULL, or
 *         MPM_ERR_SYSTEM if GetSystemPowerStatus() fails.
 */
MpmStatus mpm_battery_query(MpmBatteryInfo *info);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_BATTERY_H */
