#ifndef MPM_MODULES_STORAGE_H
#define MPM_MODULES_STORAGE_H

/**
 * @file storage.h
 * @brief Drive and disk capacity inspection declarations.
 */

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "common.h"

/**
 * @brief Capacity snapshot for a single logical volume.
 */
typedef struct MpmVolumeInfo {
    wchar_t root_path[8];
    uint64_t total_bytes;
    uint64_t free_bytes;
} MpmVolumeInfo;

/**
 * @brief Queries basic space information for available logical volumes.
 *
 * @param volumes Caller-allocated array receiving volume entries.
 * @param capacity Maximum number of entries that fit in volumes.
 * @param out_count Output receiving the number of entries written.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_storage_list_volumes(MpmVolumeInfo *volumes,
                                   size_t capacity,
                                   size_t *out_count);

#endif /* MPM_MODULES_STORAGE_H */
