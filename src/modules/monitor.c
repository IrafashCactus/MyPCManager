/**
 * @file monitor.c
 * @brief System resource monitoring module (not yet implemented).
 */

#include "modules/monitor.h"

#include <stddef.h>

MpmStatus mpm_monitor_sample(MpmSystemSnapshot *snapshot) {
    if (snapshot == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    snapshot->cpu_usage_percent = 0.0;
    snapshot->memory_total_bytes = 0;
    snapshot->memory_used_bytes = 0;
    snapshot->disk_usage_percent = 0.0;

    /*
     * TODO: Sample CPU time deltas via GetSystemTimes, physical memory via
     * GlobalMemoryStatusEx, and disk metrics via native Win32/PDH APIs.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}
