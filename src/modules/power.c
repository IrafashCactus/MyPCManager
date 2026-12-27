/**
 * @file power.c
 * @brief Power management module (not yet implemented).
 */

#include "modules/power.h"

MpmStatus mpm_power_schedule_shutdown(uint32_t delay_seconds) {
    (void)delay_seconds;

    /*
     * TODO: Request SE_SHUTDOWN_NAME privilege only for this operation,
     * validate delay bounds, obtain explicit user confirmation in the UI,
     * and call InitiateSystemShutdownExW or ExitWindowsEx.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}

MpmStatus mpm_power_schedule_restart(uint32_t delay_seconds) {
    (void)delay_seconds;

    /*
     * TODO: Implement scheduled restart with countdown tracking and
     * explicit cancellation support using native Win32 APIs.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}

MpmStatus mpm_power_cancel_scheduled(void) {
    /*
     * TODO: Implement AbortSystemShutdownW to cancel an active countdown.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}
