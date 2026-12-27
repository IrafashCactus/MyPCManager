#ifndef MPM_MODULES_POWER_H
#define MPM_MODULES_POWER_H

/**
 * @file power.h
 * @brief Power management operations (shutdown, restart, countdown, cancel).
 */

#include <stdint.h>

#include "common.h"

/**
 * @brief Schedules a system shutdown after the specified delay.
 *
 * @param delay_seconds Countdown duration in seconds before shutdown.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_power_schedule_shutdown(uint32_t delay_seconds);

/**
 * @brief Schedules a system restart after the specified delay.
 *
 * @param delay_seconds Countdown duration in seconds before restart.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_power_schedule_restart(uint32_t delay_seconds);

/**
 * @brief Cancels a previously scheduled shutdown or restart.
 *
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_power_cancel_scheduled(void);

#endif /* MPM_MODULES_POWER_H */
