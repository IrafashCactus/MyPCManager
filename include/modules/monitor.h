#ifndef MPM_MODULES_MONITOR_H
#define MPM_MODULES_MONITOR_H

/**
 * @file monitor.h
 * @brief Lightweight system usage sampling (CPU, RAM, disk).
 */

#include <stdint.h>

#include "common.h"

/**
 * @brief Point-in-time snapshot of core system resource usage.
 */
typedef struct MpmSystemSnapshot {
    double cpu_usage_percent;
    uint64_t memory_total_bytes;
    uint64_t memory_used_bytes;
    double disk_usage_percent;
} MpmSystemSnapshot;

/**
 * @brief Collects a single snapshot of CPU, RAM, and disk usage.
 *
 * @param snapshot Output structure receiving sampled metrics.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_monitor_sample(MpmSystemSnapshot *snapshot);

#endif /* MPM_MODULES_MONITOR_H */
