#ifndef MPM_MODULES_POWER_H
#define MPM_MODULES_POWER_H

/**
 * @file power.h
 * @brief Safe Windows power management (schedule, countdown, cancel, immediate).
 */

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Maximum timeout accepted by Windows InitiateSystemShutdownExW (10 years). */
#define MPM_POWER_MAX_DELAY_SECONDS 315360000u

/**
 * @brief Supported system power actions.
 */
typedef enum MpmPowerAction {
    MPM_POWER_ACTION_NONE = 0,
    MPM_POWER_ACTION_SHUTDOWN,
    MPM_POWER_ACTION_RESTART
} MpmPowerAction;

/**
 * @brief Units accepted when parsing a user-supplied delay string.
 */
typedef enum MpmDelayUnit {
    MPM_DELAY_SECONDS = 0,
    MPM_DELAY_MINUTES,
    MPM_DELAY_HOURS
} MpmDelayUnit;

/**
 * @brief Tracks an active power action countdown using monotonic system time.
 */
typedef struct MpmPowerSchedule {
    int is_active;
    MpmPowerAction action;
    uint32_t initial_delay_seconds;
    uint64_t target_tick_ms;
} MpmPowerSchedule;

/**
 * @brief Schedules a local system shutdown after the specified delay.
 *
 * Uses InitiateSystemShutdownExW() with bForceAppsClosed = FALSE and enables
 * SE_SHUTDOWN_NAME only for the duration of the call.
 *
 * @param delay_seconds Delay in seconds (0 for immediate, up to
 *                      MPM_POWER_MAX_DELAY_SECONDS).
 * @return MPM_OK on success, MPM_ERR_ACCESS_DENIED if shutdown privilege is
 *         missing/denied, MPM_ERR_INVALID_ARG if delay exceeds Windows limits,
 *         or MPM_ERR_SYSTEM on other Win32 failures.
 */
MpmStatus mpm_power_schedule_shutdown(uint32_t delay_seconds);

/**
 * @brief Same as mpm_power_schedule_shutdown(), also returning GetLastError().
 */
MpmStatus mpm_power_schedule_shutdown_ex(uint32_t delay_seconds,
                                         uint32_t *out_win32_error);

/**
 * @brief Schedules a local system restart after the specified delay.
 *
 * Uses InitiateSystemShutdownExW() with bRebootAfterShutdown = TRUE and
 * bForceAppsClosed = FALSE.
 *
 * @param delay_seconds Delay in seconds (0 for immediate, up to
 *                      MPM_POWER_MAX_DELAY_SECONDS).
 * @return MPM_OK on success, MPM_ERR_ACCESS_DENIED if shutdown privilege is
 *         missing/denied, MPM_ERR_INVALID_ARG if delay exceeds Windows limits,
 *         or MPM_ERR_SYSTEM on other Win32 failures.
 */
MpmStatus mpm_power_schedule_restart(uint32_t delay_seconds);

/**
 * @brief Same as mpm_power_schedule_restart(), also returning GetLastError().
 */
MpmStatus mpm_power_schedule_restart_ex(uint32_t delay_seconds,
                                        uint32_t *out_win32_error);

/**
 * @brief Cancels a previously scheduled shutdown or restart on this PC.
 *
 * Uses AbortSystemShutdownW(NULL) and enables SE_SHUTDOWN_NAME only for the
 * duration of the call.
 *
 * @return MPM_OK on success, MPM_ERR_ACCESS_DENIED if permission is missing,
 *         or MPM_ERR_SYSTEM on other Win32 failures.
 */
MpmStatus mpm_power_cancel_scheduled(void);

/**
 * @brief Same as mpm_power_cancel_scheduled(), also returning GetLastError().
 */
MpmStatus mpm_power_cancel_scheduled_ex(uint32_t *out_win32_error);

/**
 * @brief Parses and validates a positive integer delay in the chosen unit.
 *
 * Rejects empty input, non-digits, zero, and values that overflow uint32_t or
 * exceed MPM_POWER_MAX_DELAY_SECONDS.
 *
 * @param text User-entered wide string.
 * @param unit Seconds, minutes, or hours.
 * @param out_seconds Output receiving validated delay in seconds.
 * @return MPM_OK on valid input, or MPM_ERR_INVALID_ARG otherwise.
 */
MpmStatus mpm_power_parse_delay(const wchar_t *text,
                                MpmDelayUnit unit,
                                uint32_t *out_seconds);

/**
 * @brief Records the start of a countdown using GetTickCount64().
 *
 * @param schedule Schedule structure to update.
 * @param action MPM_POWER_ACTION_SHUTDOWN or MPM_POWER_ACTION_RESTART.
 * @param delay_seconds Delay duration in seconds.
 */
void mpm_power_schedule_begin(MpmPowerSchedule *schedule,
                              MpmPowerAction action,
                              uint32_t delay_seconds);

/**
 * @brief Clears an active countdown tracking structure.
 */
void mpm_power_schedule_clear(MpmPowerSchedule *schedule);

/**
 * @brief Computes remaining countdown seconds from monotonic system time.
 *
 * @param schedule Schedule structure to query.
 * @param out_seconds Output receiving remaining seconds (0 if expired/inactive).
 * @return 1 if the schedule is active, 0 if inactive.
 */
int mpm_power_get_remaining_seconds(const MpmPowerSchedule *schedule,
                                    uint64_t *out_seconds);

/**
 * @brief Formats a duration in seconds as HH:MM:SS or "Xd HH:MM:SS".
 */
void mpm_power_format_countdown(uint64_t remaining_seconds,
                                wchar_t *buffer,
                                size_t buffer_len);

/**
 * @brief Formats a readable user-facing error message for a power API failure.
 */
void mpm_power_format_error(MpmStatus status,
                            uint32_t win32_error,
                            wchar_t *buffer,
                            size_t buffer_len);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_POWER_H */
