#ifndef MPM_MODULES_MAINTENANCE_H
#define MPM_MODULES_MAINTENANCE_H

/**
 * @file maintenance.h
 * @brief Windows maintenance utilities and startup application inspection.
 */

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Describes a single startup entry discovered on the system.
 */
typedef struct MpmStartupEntry {
    wchar_t name[128];
    wchar_t command[512];
    wchar_t source[64];
    int is_enabled; /* 1 = enabled, 0 = disabled, -1 = enable state not queried. */
} MpmStartupEntry;

/** Snapshot of one process; unavailable fields are represented by valid flags. */
typedef struct MpmProcessInfo {
    wchar_t name[128];
    wchar_t executable_path[520];
    uint32_t process_id;
    uint64_t working_set_bytes;
    int path_valid;
    int memory_valid;
    int status_valid;
    int is_running;
} MpmProcessInfo;

/** Read-only status for one Windows service. */
typedef struct MpmServiceInfo {
    int exists;       /* 1 = found, 0 = not installed, -1 = could not determine. */
    int status_valid;
    uint32_t state;   /* SERVICE_* state value when status_valid is non-zero. */
} MpmServiceInfo;

/** Limited Windows Update overview based on service state, not update compliance. */
typedef struct MpmWindowsUpdateInfo {
    MpmServiceInfo windows_update;
    MpmServiceInfo update_orchestrator;
    MpmServiceInfo background_transfer;
} MpmWindowsUpdateInfo;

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

/**
 * @brief Enumerates a point-in-time process list without reading process memory.
 *
 * Memory is the working set reported by GetProcessMemoryInfo. Path, memory,
 * and status may be unavailable when a process exits or access is denied.
 */
MpmStatus mpm_maintenance_list_processes(MpmProcessInfo *entries,
                                         size_t capacity,
                                         size_t *out_count);

/** Reads service availability/status for Windows Update, Update Orchestrator,
 * and Background Intelligent Transfer Service. This does not determine whether
 * updates are available, installed, or pending. */
MpmStatus mpm_maintenance_get_windows_update_info(MpmWindowsUpdateInfo *info);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_MAINTENANCE_H */
