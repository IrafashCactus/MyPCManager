/**
 * @file cleaner.c
 * @brief Conservative, read-only-first Windows temporary file cleaner.
 */

#include "modules/cleaner.h"

#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "modules/logger.h"

#define MPM_CLEAN_PROGRESS_MS   150u
#define MPM_CLEAN_STACK_INIT    64u
#define MPM_CLEAN_PLAN_INIT     128u

static int cleaner_initialize_com(void) {
    return SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED));
}

static void cleaner_uninitialize_com(int initialized) {
    if (initialized) {
        CoUninitialize();
    }
}

typedef struct MpmCleanDirStack {
    wchar_t **items;
    size_t count;
    size_t capacity;
} MpmCleanDirStack;

static void clean_copy_wstr(wchar_t *dst, size_t dst_cap, const wchar_t *src) {
    size_t len;

    if (dst == NULL || dst_cap == 0) {
        return;
    }

    if (src == NULL) {
        dst[0] = L'\0';
        return;
    }

    len = wcslen(src);
    if (len >= dst_cap) {
        len = dst_cap - 1;
    }

    memcpy(dst, src, len * sizeof(wchar_t));
    dst[len] = L'\0';
}

static wchar_t *clean_join_path(const wchar_t *dir, const wchar_t *name) {
    size_t dir_len = wcslen(dir);
    size_t name_len = wcslen(name);
    int needs_sep = (dir_len > 0 && dir[dir_len - 1] != L'\\' &&
                     dir[dir_len - 1] != L'/');
    size_t total = dir_len + (size_t)needs_sep + name_len;
    wchar_t *out = (wchar_t *)malloc((total + 1) * sizeof(wchar_t));

    if (out == NULL) {
        return NULL;
    }

    memcpy(out, dir, dir_len * sizeof(wchar_t));
    if (needs_sep) {
        out[dir_len] = L'\\';
    }
    memcpy(out + dir_len + (size_t)needs_sep,
           name,
           name_len * sizeof(wchar_t));
    out[total] = L'\0';
    return out;
}

static void clean_stack_free(MpmCleanDirStack *stack) {
    size_t i;

    for (i = 0; i < stack->count; ++i) {
        free(stack->items[i]);
    }
    free(stack->items);
    stack->items = NULL;
    stack->count = 0;
    stack->capacity = 0;
}

static int clean_stack_push(MpmCleanDirStack *stack, const wchar_t *path) {
    size_t len;
    wchar_t *copy;

    if (stack->count == stack->capacity) {
        size_t new_cap = (stack->capacity == 0)
                             ? MPM_CLEAN_STACK_INIT
                             : stack->capacity * 2;
        wchar_t **resized = (wchar_t **)realloc(
            stack->items, new_cap * sizeof(wchar_t *));
        if (resized == NULL) {
            return 0;
        }
        stack->items = resized;
        stack->capacity = new_cap;
    }

    len = wcslen(path);
    copy = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
    if (copy == NULL) {
        return 0;
    }

    memcpy(copy, path, (len + 1) * sizeof(wchar_t));
    stack->items[stack->count++] = copy;
    return 1;
}

static wchar_t *clean_stack_pop(MpmCleanDirStack *stack) {
    if (stack->count == 0) {
        return NULL;
    }
    return stack->items[--stack->count];
}

/**
 * @brief Ensures a directory root is canonical, non-empty, not a drive root,
 *        exists, and is not a reparse point.
 */
static int validate_safe_root(const wchar_t *raw_path,
                              wchar_t *out_canonical,
                              size_t out_cap) {
    wchar_t full[512];
    DWORD len;
    DWORD attrs;

    if (raw_path == NULL || raw_path[0] == L'\0') {
        return 0;
    }

    len = GetFullPathNameW(raw_path,
                           (DWORD)(sizeof(full) / sizeof(full[0])),
                           full,
                           NULL);
    if (len == 0 || len >= sizeof(full) / sizeof(full[0])) {
        return 0;
    }

    /* Strip trailing backslash unless it is a drive root (which we reject). */
    while (len > 3 && (full[len - 1] == L'\\' || full[len - 1] == L'/')) {
        full[--len] = L'\0';
    }

    /* Refuse drive roots like "C:\" or suspiciously short paths. */
    if (len <= 3 || full[1] != L':' || full[2] != L'\\') {
        return 0;
    }

    attrs = GetFileAttributesW(full);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return 0;
    }
    if ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return 0;
    }
    if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return 0;
    }

    clean_copy_wstr(out_canonical, out_cap, full);
    return 1;
}

/**
 * @brief Verifies that child_path is strictly nested under root_path and
 *        contains no ".." traversal components.
 */
static int is_strictly_inside_root(const wchar_t *root_path,
                                   const wchar_t *child_path) {
    size_t root_len;
    const wchar_t *p;

    if (root_path == NULL || child_path == NULL || root_path[0] == L'\0') {
        return 0;
    }

    root_len = wcslen(root_path);
    if (wcslen(child_path) <= root_len + 1) {
        return 0;
    }

    if (_wcsnicmp(child_path, root_path, root_len) != 0) {
        return 0;
    }

    if (child_path[root_len] != L'\\') {
        return 0;
    }

    /* Reject any parent-directory traversal component. */
    for (p = child_path + root_len; *p != L'\0'; ++p) {
        if ((p[0] == L'\\' || p[0] == L'/') &&
            p[1] == L'.' && p[2] == L'.' &&
            (p[3] == L'\\' || p[3] == L'/' || p[3] == L'\0')) {
            return 0;
        }
    }

    return 1;
}

static int plan_add_candidate(MpmCleanupPlan *plan,
                              uint32_t category,
                              int is_dir,
                              const wchar_t *path,
                              uint64_t size_bytes,
                              const FILETIME *write_time) {
    size_t len;
    wchar_t *path_copy;
    MpmCleanupCandidate *entry;

    if (plan->count >= MPM_CLEAN_MAX_CANDIDATES) {
        plan->preview_summary.was_truncated = 1;
        return 0;
    }

    if (plan->count == plan->capacity) {
        size_t new_cap = (plan->capacity == 0)
                             ? MPM_CLEAN_PLAN_INIT
                             : plan->capacity * 2;
        MpmCleanupCandidate *resized = (MpmCleanupCandidate *)realloc(
            plan->items, new_cap * sizeof(MpmCleanupCandidate));
        if (resized == NULL) {
            return -1;
        }
        plan->items = resized;
        plan->capacity = new_cap;
    }

    len = wcslen(path);
    path_copy = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
    if (path_copy == NULL) {
        return -1;
    }
    memcpy(path_copy, path, (len + 1) * sizeof(wchar_t));

    entry = &plan->items[plan->count++];
    entry->category = category;
    entry->is_dir = is_dir;
    entry->path = path_copy;
    entry->size_bytes = size_bytes;
    entry->write_time_low = (write_time != NULL) ? write_time->dwLowDateTime : 0;
    entry->write_time_high = (write_time != NULL) ? write_time->dwHighDateTime : 0;
    return 1;
}

static MpmStatus scan_temp_directory(MpmCleanupPlan *plan,
                                     uint32_t category,
                                     const wchar_t *root_dir,
                                     MpmCleanerCancelFn should_cancel,
                                     MpmCleanerProgressFn on_progress,
                                     void *user_data,
                                     ULONGLONG *last_progress_ms) {
    MpmCleanDirStack stack = {0};
    MpmStatus status = MPM_OK;

    if (!clean_stack_push(&stack, root_dir)) {
        return MPM_ERR_OUT_OF_MEMORY;
    }

    while (stack.count > 0) {
        wchar_t *current_dir;
        wchar_t *pattern;
        WIN32_FIND_DATAW find_data;
        HANDLE find_handle;

        if (should_cancel != NULL && should_cancel(user_data)) {
            plan->preview_summary.was_cancelled = 1;
            status = MPM_ERR_CANCELLED;
            break;
        }

        current_dir = clean_stack_pop(&stack);
        if (current_dir == NULL) {
            break;
        }

        pattern = clean_join_path(current_dir, L"*");
        if (pattern == NULL) {
            free(current_dir);
            status = MPM_ERR_OUT_OF_MEMORY;
            break;
        }

        find_handle = FindFirstFileW(pattern, &find_data);
        free(pattern);

        if (find_handle == INVALID_HANDLE_VALUE) {
            /* Protected, locked, or missing directory — skip safely. */
            plan->preview_summary.skipped_count++;
            free(current_dir);
            continue;
        }

        do {
            const wchar_t *name = find_data.cFileName;
            DWORD attrs = find_data.dwFileAttributes;
            wchar_t *child_path;

            if (should_cancel != NULL && should_cancel(user_data)) {
                plan->preview_summary.was_cancelled = 1;
                status = MPM_ERR_CANCELLED;
                break;
            }

            if (wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0) {
                continue;
            }

            /* Never follow or delete reparse points or system-flagged items. */
            if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
                (attrs & FILE_ATTRIBUTE_SYSTEM) != 0) {
                plan->preview_summary.skipped_count++;
                continue;
            }

            child_path = clean_join_path(current_dir, name);
            if (child_path == NULL) {
                status = MPM_ERR_OUT_OF_MEMORY;
                break;
            }

            if (!is_strictly_inside_root(root_dir, child_path)) {
                plan->preview_summary.skipped_count++;
                free(child_path);
                continue;
            }

            if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                int added = plan_add_candidate(plan,
                                               category,
                                               1,
                                               child_path,
                                               0,
                                               &find_data.ftLastWriteTime);
                if (added < 0) {
                    free(child_path);
                    status = MPM_ERR_OUT_OF_MEMORY;
                    break;
                }
                if (added > 0) {
                    plan->preview_summary.folder_count++;
                    if (!clean_stack_push(&stack, child_path)) {
                        free(child_path);
                        status = MPM_ERR_OUT_OF_MEMORY;
                        break;
                    }
                }
            } else {
                uint64_t size_bytes =
                    ((uint64_t)find_data.nFileSizeHigh << 32) |
                    (uint64_t)find_data.nFileSizeLow;
                int added = plan_add_candidate(plan,
                                               category,
                                               0,
                                               child_path,
                                               size_bytes,
                                               &find_data.ftLastWriteTime);
                if (added < 0) {
                    free(child_path);
                    status = MPM_ERR_OUT_OF_MEMORY;
                    break;
                }
                if (added > 0) {
                    plan->preview_summary.file_count++;
                    if (UINT64_MAX - plan->preview_summary.total_bytes >= size_bytes) {
                        plan->preview_summary.total_bytes += size_bytes;
                    } else {
                        plan->preview_summary.total_bytes = UINT64_MAX;
                    }

                    if (category == MPM_CLEAN_USER_TEMP) {
                        plan->preview_summary.user_temp_files++;
                        plan->preview_summary.user_temp_bytes += size_bytes;
                    } else if (category == MPM_CLEAN_WIN_TEMP) {
                        plan->preview_summary.win_temp_files++;
                        plan->preview_summary.win_temp_bytes += size_bytes;
                    }
                }
            }

            free(child_path);

            if (on_progress != NULL) {
                ULONGLONG now_ms = GetTickCount64();
                if (now_ms - *last_progress_ms >= MPM_CLEAN_PROGRESS_MS) {
                    on_progress(&plan->preview_summary, user_data);
                    *last_progress_ms = now_ms;
                }
            }
        } while (FindNextFileW(find_handle, &find_data));

        if (status == MPM_OK && GetLastError() != ERROR_NO_MORE_FILES) {
            plan->preview_summary.skipped_count++;
        }

        FindClose(find_handle);
        free(current_dir);

        if (status != MPM_OK) {
            break;
        }
    }

    clean_stack_free(&stack);
    return status;
}

static void query_recycle_bin(MpmCleanupPlan *plan) {
    SHQUERYRBINFO info;
    uint64_t recycle_size;
    uint64_t recycle_items;
    int com_initialized = cleaner_initialize_com();

    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);

    if (SHQueryRecycleBinW(NULL, &info) == S_OK) {
        plan->recycle_bin_queried = 1;
        plan->preview_summary.recycle_bin_available = 1;
        recycle_items = info.i64NumItems > 0 ? (uint64_t)info.i64NumItems : 0u;
        recycle_size = info.i64Size > 0 ? (uint64_t)info.i64Size : 0u;
        plan->preview_summary.recycle_bin_items = recycle_items;
        plan->preview_summary.recycle_bin_bytes = recycle_size;
        if (UINT64_MAX - plan->preview_summary.total_bytes >=
            recycle_size) {
            plan->preview_summary.total_bytes += recycle_size;
        } else {
            plan->preview_summary.total_bytes = UINT64_MAX;
        }
    } else {
        plan->recycle_bin_queried = 0;
        plan->preview_summary.recycle_bin_available = 0;
    }
    cleaner_uninitialize_com(com_initialized);
}

void mpm_cleaner_plan_free(MpmCleanupPlan *plan) {
    size_t i;

    if (plan == NULL) {
        return;
    }

    for (i = 0; i < plan->count; ++i) {
        free(plan->items[i].path);
    }
    free(plan->items);
    memset(plan, 0, sizeof(*plan));
}

MpmStatus mpm_cleaner_scan(uint32_t categories,
                           MpmCleanerCancelFn should_cancel,
                           MpmCleanerProgressFn on_progress,
                           void *user_data,
                           MpmCleanupPlan *plan) {
    MpmStatus status = MPM_OK;
    ULONGLONG last_progress_ms;
    wchar_t log_msg[256];

    if (plan == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(plan, 0, sizeof(*plan));
    plan->scanned_categories = categories;
    last_progress_ms = GetTickCount64();

    if (categories == 0) {
        return MPM_OK;
    }

    /* Category A: Current user's TEMP directory. */
    if ((categories & MPM_CLEAN_USER_TEMP) != 0) {
        wchar_t raw_temp[MAX_PATH + 1];
        DWORD len = GetTempPathW(MAX_PATH + 1, raw_temp);
        if (len > 0 && len < MAX_PATH + 1 &&
            validate_safe_root(raw_temp,
                               plan->user_temp_root,
                               sizeof(plan->user_temp_root) /
                                   sizeof(plan->user_temp_root[0]))) {
            status = scan_temp_directory(plan,
                                         MPM_CLEAN_USER_TEMP,
                                         plan->user_temp_root,
                                         should_cancel,
                                         on_progress,
                                         user_data,
                                         &last_progress_ms);
        } else {
            plan->preview_summary.skipped_count++;
        }
    }

    /* Category B: Windows TEMP directory (only accessible items, no bypass). */
    if (status == MPM_OK && (categories & MPM_CLEAN_WIN_TEMP) != 0) {
        wchar_t win_dir[MAX_PATH];
        DWORD len = GetWindowsDirectoryW(win_dir, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            wchar_t raw_win_temp[MAX_PATH + 16];
            if (swprintf(raw_win_temp,
                         sizeof(raw_win_temp) / sizeof(raw_win_temp[0]),
                         L"%ls\\Temp",
                         win_dir) >= 0 &&
                validate_safe_root(raw_win_temp,
                                   plan->win_temp_root,
                                   sizeof(plan->win_temp_root) /
                                       sizeof(plan->win_temp_root[0]))) {
                /* Avoid double-scanning if USER TEMP points to Windows\Temp. */
                if (plan->user_temp_root[0] == L'\0' ||
                    _wcsicmp(plan->user_temp_root, plan->win_temp_root) != 0) {
                    status = scan_temp_directory(plan,
                                                 MPM_CLEAN_WIN_TEMP,
                                                 plan->win_temp_root,
                                                 should_cancel,
                                                 on_progress,
                                                 user_data,
                                                 &last_progress_ms);
                }
            } else {
                plan->preview_summary.skipped_count++;
            }
        } else {
            plan->preview_summary.skipped_count++;
        }
    }

    /* Category C: Recycle Bin (optional separate category). */
    if (status == MPM_OK && (categories & MPM_CLEAN_RECYCLE_BIN) != 0) {
        query_recycle_bin(plan);
    }

    if (on_progress != NULL) {
        on_progress(&plan->preview_summary, user_data);
    }

    /* Log aggregate summary only (no personal filenames or contents). */
    swprintf(log_msg,
             sizeof(log_msg) / sizeof(log_msg[0]),
             L"Preview scan (%ls): files=%llu folders=%llu recycle_items=%llu est_bytes=%llu skipped=%llu",
             (status == MPM_ERR_CANCELLED) ? L"cancelled" : L"completed",
             (unsigned long long)plan->preview_summary.file_count,
             (unsigned long long)plan->preview_summary.folder_count,
             (unsigned long long)plan->preview_summary.recycle_bin_items,
             (unsigned long long)plan->preview_summary.total_bytes,
             (unsigned long long)plan->preview_summary.skipped_count);
    mpm_logger_write(MPM_LOG_INFO, "cleaner", log_msg);

    return status;
}

static void add_reclaimed_bytes(uint64_t *total, uint64_t amount) {
    if (UINT64_MAX - *total >= amount) {
        *total += amount;
    } else {
        *total = UINT64_MAX;
    }
}

/**
 * @brief Validates a candidate right before deletion and attempts removal.
 *
 * Returns: 1 = deleted, 0 = skipped (changed/gone/unsafe), -1 = delete failed.
 */
static int delete_single_candidate(const MpmCleanupPlan *plan,
                                   const MpmCleanupCandidate *entry,
                                   uint64_t *out_reclaimed_bytes) {
    const wchar_t *root = NULL;
    WIN32_FILE_ATTRIBUTE_DATA data;
    uint64_t current_size;

    *out_reclaimed_bytes = 0;

    if (entry->category == MPM_CLEAN_USER_TEMP) {
        root = plan->user_temp_root;
    } else if (entry->category == MPM_CLEAN_WIN_TEMP) {
        root = plan->win_temp_root;
    } else {
        return 0;
    }

    if (!is_strictly_inside_root(root, entry->path)) {
        return 0;
    }

    if (!GetFileAttributesExW(entry->path, GetFileExInfoStandard, &data)) {
        /* Missing or inaccessible between scan and delete. */
        return 0;
    }

    /* Re-verify safety attributes immediately before deletion. */
    if ((data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ||
        (data.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM) != 0) {
        return 0;
    }

    if (entry->is_dir) {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            return 0;
        }
        /* RemoveDirectoryW only removes empty directories — safe by design. */
        if (RemoveDirectoryW(entry->path)) {
            return 1;
        }
        return (GetLastError() == ERROR_DIR_NOT_EMPTY) ? 0 : -1;
    }

    /* Regular file checks: still a file, same size, same last-write time. */
    if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return 0;
    }

    current_size = ((uint64_t)data.nFileSizeHigh << 32) |
                   (uint64_t)data.nFileSizeLow;
    if (current_size != entry->size_bytes ||
        data.ftLastWriteTime.dwLowDateTime != entry->write_time_low ||
        data.ftLastWriteTime.dwHighDateTime != entry->write_time_high) {
        /* File changed between preview and deletion — skip conservatively. */
        return 0;
    }

    if (DeleteFileW(entry->path)) {
        *out_reclaimed_bytes = current_size;
        return 1;
    }

    return -1;
}

MpmStatus mpm_cleaner_execute_plan(const MpmCleanupPlan *plan,
                                   uint32_t approved_categories,
                                   int user_confirmed,
                                   MpmCleanerCancelFn should_cancel,
                                   MpmCleanerProgressFn on_progress,
                                   void *user_data,
                                   MpmCleanupSummary *report) {
    MpmStatus status = MPM_OK;
    ULONGLONG last_progress_ms;
    size_t i;
    wchar_t log_msg[256];

    if (!user_confirmed) {
        return MPM_ERR_CANCELLED;
    }

    if (plan == NULL || report == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(report, 0, sizeof(*report));
    report->skipped_count = plan->preview_summary.skipped_count;
    last_progress_ms = GetTickCount64();

    /* Pass 1: Delete approved regular files first. */
    for (i = 0; i < plan->count; ++i) {
        const MpmCleanupCandidate *entry = &plan->items[i];
        uint64_t reclaimed = 0;
        int rc;

        if (should_cancel != NULL && should_cancel(user_data)) {
            report->was_cancelled = 1;
            status = MPM_ERR_CANCELLED;
            break;
        }

        if (entry->is_dir || (entry->category & approved_categories) == 0) {
            continue;
        }

        rc = delete_single_candidate(plan, entry, &reclaimed);
        if (rc > 0) {
            report->deleted_files++;
            add_reclaimed_bytes(&report->reclaimed_bytes, reclaimed);
        } else if (rc == 0) {
            report->skipped_count++;
        } else {
            report->failed_count++;
        }

        if (on_progress != NULL) {
            ULONGLONG now_ms = GetTickCount64();
            if (now_ms - last_progress_ms >= MPM_CLEAN_PROGRESS_MS) {
                on_progress(report, user_data);
                last_progress_ms = now_ms;
            }
        }
    }

    /* Pass 2: Remove empty approved directories deepest-first (reverse scan order). */
    if (status == MPM_OK) {
        for (i = plan->count; i > 0; --i) {
            const MpmCleanupCandidate *entry = &plan->items[i - 1];
            uint64_t unused = 0;
            int rc;

            if (should_cancel != NULL && should_cancel(user_data)) {
                report->was_cancelled = 1;
                status = MPM_ERR_CANCELLED;
                break;
            }

            if (!entry->is_dir || (entry->category & approved_categories) == 0) {
                continue;
            }

            rc = delete_single_candidate(plan, entry, &unused);
            if (rc > 0) {
                report->deleted_folders++;
            } else if (rc == 0) {
                report->skipped_count++;
            } else {
                /* Directory not empty (locked/skipped file inside) or denied. */
                report->failed_count++;
            }
        }
    }

    /* Optional separate step: Empty Recycle Bin only if explicitly approved. */
    if (status == MPM_OK &&
        (approved_categories & MPM_CLEAN_RECYCLE_BIN) != 0 &&
        plan->recycle_bin_queried) {
        SHQUERYRBINFO before;
        SHQUERYRBINFO after;
        HRESULT hr_before;
        HRESULT hr_empty;
        HRESULT hr_after;
        int com_initialized = cleaner_initialize_com();

        memset(&before, 0, sizeof(before));
        before.cbSize = sizeof(before);
        hr_before = SHQueryRecycleBinW(NULL, &before);

        hr_empty = SHEmptyRecycleBinW(NULL,
                                     NULL,
                                     SHERB_NOCONFIRMATION |
                                         SHERB_NOPROGRESSUI |
                                         SHERB_NOSOUND);

        if (SUCCEEDED(hr_empty)) {
            report->recycle_bin_emptied = 1;
            memset(&after, 0, sizeof(after));
            after.cbSize = sizeof(after);
            hr_after = SHQueryRecycleBinW(NULL, &after);
            if (hr_before == S_OK && hr_after == S_OK &&
                before.i64Size >= after.i64Size) {
                if (before.i64Size >= 0) {
                    uint64_t before_size = (uint64_t)before.i64Size;
                    uint64_t after_size =
                        after.i64Size > 0 ? (uint64_t)after.i64Size : 0u;
                    if (before_size >= after_size) {
                        add_reclaimed_bytes(
                            &report->reclaimed_bytes,
                            before_size - after_size);
                    }
                }
            }
        } else {
            /* Recycle Bin may already be empty (E_UNEXPECTED) or denied. */
            if (hr_before == S_OK && before.i64NumItems == 0) {
                report->recycle_bin_emptied = 0;
            } else {
                report->failed_count++;
            }
        }
        cleaner_uninitialize_com(com_initialized);
    }

    if (on_progress != NULL) {
        on_progress(report, user_data);
    }

    /* Log aggregate results only (no personal filenames or file contents). */
    swprintf(log_msg,
             sizeof(log_msg) / sizeof(log_msg[0]),
             L"Cleanup (%ls): deleted_files=%llu deleted_folders=%llu failed=%llu skipped=%llu recycle_emptied=%d reclaimed_bytes=%llu",
             (status == MPM_ERR_CANCELLED) ? L"cancelled" : L"completed",
             (unsigned long long)report->deleted_files,
             (unsigned long long)report->deleted_folders,
             (unsigned long long)report->failed_count,
             (unsigned long long)report->skipped_count,
             report->recycle_bin_emptied,
             (unsigned long long)report->reclaimed_bytes);
    mpm_logger_write(MPM_LOG_INFO, "cleaner", log_msg);

    return status;
}

MpmStatus mpm_cleaner_preview(MpmCleanupSummary *summary) {
    MpmCleanupPlan plan;
    MpmStatus status;

    if (summary == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    status = mpm_cleaner_scan(MPM_CLEAN_USER_TEMP, NULL, NULL, NULL, &plan);
    *summary = plan.preview_summary;
    mpm_cleaner_plan_free(&plan);
    return status;
}

MpmStatus mpm_cleaner_execute(int user_confirmed, MpmCleanupSummary *summary) {
    if (!user_confirmed) {
        return MPM_ERR_CANCELLED;
    }

    if (summary != NULL) {
        memset(summary, 0, sizeof(*summary));
    }

    /* Refuse to delete without an explicit preview plan. */
    return MPM_ERR_INVALID_ARG;
}
