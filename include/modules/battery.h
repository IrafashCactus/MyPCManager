#ifndef MPM_MODULES_BATTERY_H
#define MPM_MODULES_BATTERY_H

/**
 * @file battery.h
 * @brief Battery charge state and health reporting declarations.
 */

#include <stdint.h>

#include "common.h"

/**
 * @brief Basic battery status information for mobile Windows devices.
 */
typedef struct MpmBatteryInfo {
    int is_present;
    int is_charging;
    uint32_t charge_percent;
    uint32_t design_capacity_mwh;
    uint32_t full_charge_capacity_mwh;
} MpmBatteryInfo;

/**
 * @brief Reads current battery status and capacity metrics.
 *
 * @param info Output structure populated with battery information.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_battery_query(MpmBatteryInfo *info);

#endif /* MPM_MODULES_BATTERY_H */
