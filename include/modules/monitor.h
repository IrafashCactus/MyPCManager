#ifndef MPM_MODULES_MONITOR_H
#define MPM_MODULES_MONITOR_H

/**
 * @file monitor.h
 * @brief Lightweight system usage sampling (CPU, RAM, disk).
 */

#include <stdint.h>
#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Stores the previous CPU timing sample for delta calculation.
 *
 * Keeping this state in a caller-owned struct avoids global variables
 * and makes the monitor module safe to reuse and test.
 */
typedef struct MpmCpuSampler {
    uint64_t prev_idle;
    uint64_t prev_kernel;
    uint64_t prev_user;
    int has_previous;
} MpmCpuSampler;

/**
 * @brief Point-in-time snapshot of core system resource usage.
 *
 * Check each *_valid flag before displaying its corresponding values.
 * On the first call to mpm_monitor_sample(), cpu_valid is 0 because
 * CPU usage requires two readings separated by a time interval.
 */
typedef struct MpmSystemSnapshot {
    int cpu_valid;
    double cpu_usage_percent;

    int memory_valid;
    uint64_t memory_total_bytes;
    uint64_t memory_used_bytes;
    double memory_usage_percent;

    int disk_valid;
    wchar_t system_drive[8];
    uint64_t disk_total_bytes;
    uint64_t disk_used_bytes;
    uint64_t disk_free_bytes;
    double disk_usage_percent;
} MpmSystemSnapshot;

/**
 * @brief Initializes a CPU sampler before its first reading.
 *
 * @param sampler Pointer to an MpmCpuSampler structure to reset.
 */
void mpm_monitor_init_cpu_sampler(MpmCpuSampler *sampler);

/**
 * @brief Collects a single snapshot of CPU, RAM, and system-drive disk usage.
 *
 * Uses GetSystemTimes(), GlobalMemoryStatusEx(), and GetDiskFreeSpaceExW().
 * Individual metric failures are reported via the *_valid flags so remaining
 * metrics can still be displayed.
 *
 * @param sampler Caller-owned CPU sampler holding the previous timing sample.
 * @param snapshot Output structure receiving sampled metrics.
 * @return MPM_OK if at least one metric succeeded, MPM_ERR_INVALID_ARG on NULL
 *         pointers, or MPM_ERR_SYSTEM if all metric queries failed.
 */
MpmStatus mpm_monitor_sample(MpmCpuSampler *sampler,
                             MpmSystemSnapshot *snapshot);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_MONITOR_H */
