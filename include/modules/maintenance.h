#ifndef MPM_MODULES_MAINTENANCE_H
#define MPM_MODULES_MAINTENANCE_H

/**
 * @file maintenance.h
 * @brief Windows maintenance utilities and startup application inspection.
 */

#include <stddef.h>
#include <wchar.h>

#include "common.h"

/**
 * @brief Describes a single startup entry discovered on the system.
 */
typedef struct MpmStartupEntry {
    wchar_t name[128];
    wchar_t command[512];
    int is_enabled; /* 1 = discovered in a startup source; no approval state read. */
} MpmStartupEntry;

/**
 * @brief Enumerates startup applications without modifying system state.
 *
 * @param entries Caller-allocated array receiving startup entries.
 * @param capacity Maximum number of entries that fit in entries.
 * @param out_count Output receiving the number of entries written.
 * @return MPM_OK with entries found in accessible sources, or
 *         MPM_ERR_INVALID_ARG on bad parameters. Missing/inaccessible sources
 *         are skipped.
 */
MpmStatus mpm_maintenance_list_startup_apps(MpmStartupEntry *entries,
                                            size_t capacity,
                                            size_t *out_count);

#endif /* MPM_MODULES_MAINTENANCE_H */
