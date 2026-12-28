#ifndef MPM_MODULES_STORAGE_H
#define MPM_MODULES_STORAGE_H

/**
 * @file storage.h
 * @brief Read-only drive capacity inspection and recursive folder analysis.
 */

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MPM_VOLUME_LABEL_LEN      128
#define MPM_STORAGE_TOP_FILES_MAX 10
#define MPM_STORAGE_NAME_MAX      260
#define MPM_STORAGE_PATH_MAX      1024

/**
 * @brief Capacity snapshot for a single logical volume.
 */
typedef struct MpmVolumeInfo {
    wchar_t root_path[8];
    wchar_t volume_name[MPM_VOLUME_LABEL_LEN];
    int capacity_available;
    uint64_t total_bytes;
    uint64_t used_bytes;
    uint64_t free_bytes;
} MpmVolumeInfo;

/**
 * @brief Metadata for one entry in the top-N largest files list.
 */
typedef struct MpmLargeFile {
    wchar_t name[MPM_STORAGE_NAME_MAX];
    wchar_t path[MPM_STORAGE_PATH_MAX];
    uint64_t size_bytes;
} MpmLargeFile;

/**
 * @brief Aggregate result of a read-only folder scan.
 */
typedef struct MpmStorageScanResult {
    uint64_t total_bytes;
    uint64_t file_count;
    uint64_t folder_count;
    uint64_t skipped_count;
    size_t largest_count;
    MpmLargeFile largest_files[MPM_STORAGE_TOP_FILES_MAX];
    int was_cancelled;
} MpmStorageScanResult;

/**
 * @brief Optional callback returning non-zero when a scan should stop early.
 */
typedef int (*MpmStorageCancelFn)(void *user_data);

/**
 * @brief Optional callback receiving periodic progress snapshots.
 */
typedef void (*MpmStorageProgressFn)(const MpmStorageScanResult *partial,
                                     void *user_data);

/**
 * @brief Queries available Windows drives and their capacity metrics.
 *
 * Uses GetLogicalDriveStringsW(), GetVolumeInformationW(), and
 * GetDiskFreeSpaceExW(). Unavailable drives are still returned with
 * capacity_available set to 0 so callers can display them gracefully.
 *
 * @param volumes Caller-allocated array receiving volume entries.
 * @param capacity Maximum number of entries that fit in volumes.
 * @param out_count Output receiving the number of entries written.
 * @return MPM_OK on success, MPM_ERR_INVALID_ARG for bad arguments, or
 *         MPM_ERR_SYSTEM if drive enumeration fails.
 */
MpmStatus mpm_storage_list_volumes(MpmVolumeInfo *volumes,
                                   size_t capacity,
                                   size_t *out_count);

/**
 * @brief Recursively scans a folder in strictly read-only mode.
 *
 * Uses an iterative directory stack (no deep C recursion), skips reparse
 * points (junctions and symbolic links), handles access errors without
 * aborting, and retains only the 10 largest files.
 *
 * @param folder_path Null-terminated directory path to scan.
 * @param should_cancel Optional callback checked during traversal.
 * @param on_progress Optional callback invoked periodically with partial totals.
 * @param user_data Caller context forwarded to callbacks.
 * @param result Output receiving totals, skipped count, and largest files.
 * @return MPM_OK on completion, MPM_ERR_CANCELLED if stopped via callback,
 *         MPM_ERR_INVALID_ARG on invalid path/arguments, MPM_ERR_IO if the root
 *         directory cannot be accessed, or MPM_ERR_OUT_OF_MEMORY on allocation
 *         failure.
 */
MpmStatus mpm_storage_scan_folder(const wchar_t *folder_path,
                                  MpmStorageCancelFn should_cancel,
                                  MpmStorageProgressFn on_progress,
                                  void *user_data,
                                  MpmStorageScanResult *result);

/**
 * @brief Formats a byte count into readable B/KB/MB/GB/TB units (1024-based).
 *
 * @param bytes Size in bytes.
 * @param buffer Destination wide-string buffer.
 * @param buffer_len Capacity of buffer in wchar_t elements.
 */
void mpm_storage_format_size(uint64_t bytes,
                             wchar_t *buffer,
                             size_t buffer_len);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_STORAGE_H */
