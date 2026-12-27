#ifndef MPM_MODULES_CLEANER_H
#define MPM_MODULES_CLEANER_H

/**
 * @file cleaner.h
 * @brief Safe temporary-file inspection (preview) and confirmed cleanup.
 */

#include <stddef.h>
#include <stdint.h>

#include "common.h"

/**
 * @brief Summary of files discovered during a cleanup preview scan.
 */
typedef struct MpmCleanupSummary {
    size_t file_count;
    uint64_t total_bytes;
} MpmCleanupSummary;

/**
 * @brief Scans safe temporary locations without deleting any files.
 *
 * @param summary Output structure populated with candidate counts and size.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_cleaner_preview(MpmCleanupSummary *summary);

/**
 * @brief Deletes files previously approved via preview and user confirmation.
 *
 * @param user_confirmed Must be non-zero; rejects deletion otherwise.
 * @param summary Optional output receiving actual deleted file totals.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_cleaner_execute(int user_confirmed, MpmCleanupSummary *summary);

#endif /* MPM_MODULES_CLEANER_H */
