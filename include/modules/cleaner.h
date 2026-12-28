#ifndef MPM_MODULES_CLEANER_H
#define MPM_MODULES_CLEANER_H

/**
 * @file cleaner.h
 * @brief Safe temporary-file inspection (preview) and confirmed cleanup.
 */

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Allow-listed cleanup category flags. Never includes personal user folders. */
#define MPM_CLEAN_USER_TEMP   (1u << 0)
#define MPM_CLEAN_WIN_TEMP    (1u << 1)
#define MPM_CLEAN_RECYCLE_BIN (1u << 2)

#define MPM_CLEAN_MAX_CANDIDATES 100000u

/**
 * @brief One candidate file or empty directory recorded during preview scan.
 *
 * Metadata (last-write timestamp and size) is saved so cleanup can detect
 * files modified or replaced between preview and deletion.
 */
typedef struct MpmCleanupCandidate {
    uint32_t category;
    int is_dir;
    wchar_t *path;
    uint64_t size_bytes;
    uint32_t write_time_low;
    uint32_t write_time_high;
} MpmCleanupCandidate;

/**
 * @brief Summary of preview estimates or actual cleanup outcomes.
 */
typedef struct MpmCleanupSummary {
    /* Preview estimates (or deleted file/folder counts after execute) */
    uint64_t file_count;
    uint64_t folder_count;
    uint64_t total_bytes;

    /* Per-category preview breakdown */
    uint64_t user_temp_files;
    uint64_t user_temp_bytes;
    uint64_t win_temp_files;
    uint64_t win_temp_bytes;
    int recycle_bin_available;
    uint64_t recycle_bin_items;
    uint64_t recycle_bin_bytes;

    /* Skip/failure/reclaimed counters */
    uint64_t skipped_count;
    uint64_t failed_count;
    uint64_t deleted_files;
    uint64_t deleted_folders;
    uint64_t reclaimed_bytes;
    int recycle_bin_emptied;
    int was_truncated;
    int was_cancelled;
} MpmCleanupSummary;

/**
 * @brief Holds the previewed candidate list approved for a subsequent cleanup.
 */
typedef struct MpmCleanupPlan {
    uint32_t scanned_categories;
    wchar_t user_temp_root[512];
    wchar_t win_temp_root[512];
    MpmCleanupCandidate *items;
    size_t count;
    size_t capacity;
    int recycle_bin_queried;
    MpmCleanupSummary preview_summary;
} MpmCleanupPlan;

typedef int (*MpmCleanerCancelFn)(void *user_data);
typedef void (*MpmCleanerProgressFn)(const MpmCleanupSummary *partial,
                                     void *user_data);

/**
 * @brief Releases all memory owned by an MpmCleanupPlan structure.
 */
void mpm_cleaner_plan_free(MpmCleanupPlan *plan);

/**
 * @brief Scans selected safe categories in read-only mode without deleting.
 *
 * @param categories Bitmask of MPM_CLEAN_* flags.
 * @param should_cancel Optional cancellation callback.
 * @param on_progress Optional progress callback.
 * @param user_data Caller context forwarded to callbacks.
 * @param plan Output plan storing preview candidates and summary estimates.
 * @return MPM_OK on completion, MPM_ERR_CANCELLED if stopped early, or an
 *         error status on invalid arguments / allocation failure.
 */
MpmStatus mpm_cleaner_scan(uint32_t categories,
                           MpmCleanerCancelFn should_cancel,
                           MpmCleanerProgressFn on_progress,
                           void *user_data,
                           MpmCleanupPlan *plan);

/**
 * @brief Deletes only verified preview candidates in user-approved categories.
 *
 * Re-validates paths, reparse-point flags, system flags, file size, and
 * last-write timestamps before deleting each entry. Never elevates or bypasses
 * Windows security permissions.
 *
 * @param plan Valid plan produced by mpm_cleaner_scan().
 * @param approved_categories Bitmask of categories explicitly approved by user.
 * @param user_confirmed Must be non-zero; returns MPM_ERR_CANCELLED otherwise.
 * @param should_cancel Optional cancellation callback.
 * @param on_progress Optional progress callback.
 * @param user_data Caller context forwarded to callbacks.
 * @param report Output summary containing actual deleted/failed/skipped counts
 *               and verified reclaimed bytes.
 * @return MPM_OK on completion, MPM_ERR_CANCELLED if not confirmed or cancelled,
 *         or MPM_ERR_INVALID_ARG on bad parameters.
 */
MpmStatus mpm_cleaner_execute_plan(const MpmCleanupPlan *plan,
                                   uint32_t approved_categories,
                                   int user_confirmed,
                                   MpmCleanerCancelFn should_cancel,
                                   MpmCleanerProgressFn on_progress,
                                   void *user_data,
                                   MpmCleanupSummary *report);

/**
 * @brief Convenience preview for the current user's TEMP directory only.
 */
MpmStatus mpm_cleaner_preview(MpmCleanupSummary *summary);

/**
 * @brief Legacy entry point; requires mpm_cleaner_execute_plan() with a scan.
 */
MpmStatus mpm_cleaner_execute(int user_confirmed, MpmCleanupSummary *summary);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_CLEANER_H */
