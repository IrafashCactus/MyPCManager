/**
 * @file cleaner.c
 * @brief Safe temporary-file inspection and cleanup module (not yet implemented).
 */

#include "modules/cleaner.h"

#include <stddef.h>

MpmStatus mpm_cleaner_preview(MpmCleanupSummary *summary) {
    if (summary == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    summary->file_count = 0;
    summary->total_bytes = 0;

    /*
     * TODO: Resolve temp directories dynamically (GetTempPathW /
     * SHGetKnownFolderPath), skip reparse points and locked files,
     * and enumerate candidates read-only without deleting anything.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}

MpmStatus mpm_cleaner_execute(int user_confirmed, MpmCleanupSummary *summary) {
    if (!user_confirmed) {
        return MPM_ERR_CANCELLED;
    }

    if (summary != NULL) {
        summary->file_count = 0;
        summary->total_bytes = 0;
    }

    /*
     * TODO: Delete only the exact allow-listed candidate files produced by
     * mpm_cleaner_preview() after explicit user confirmation, logging totals
     * and handling access errors gracefully.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}
