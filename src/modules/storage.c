/**
 * @file storage.c
 * @brief Read-only Windows drive inspection and recursive folder scanner.
 */

#include "modules/storage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define MPM_PROGRESS_INTERVAL_MS 150u
#define MPM_INITIAL_STACK_CAP    64u

/**
 * @brief Dynamic LIFO stack of heap-allocated directory paths.
 *
 * Using an explicit heap stack avoids deep C recursion and prevents stack
 * overflow on heavily nested directory trees.
 */
typedef struct MpmDirStack {
    wchar_t **items;
    size_t count;
    size_t capacity;
} MpmDirStack;

static void dir_stack_free(MpmDirStack *stack) {
    size_t i;

    if (stack == NULL) {
        return;
    }

    for (i = 0; i < stack->count; ++i) {
        free(stack->items[i]);
    }
    free(stack->items);
    stack->items = NULL;
    stack->count = 0;
    stack->capacity = 0;
}

static int dir_stack_push(MpmDirStack *stack, const wchar_t *path) {
    size_t len;
    wchar_t *copy;

    if (stack->count == stack->capacity) {
        size_t new_cap = (stack->capacity == 0)
                             ? MPM_INITIAL_STACK_CAP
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

static wchar_t *dir_stack_pop(MpmDirStack *stack) {
    if (stack->count == 0) {
        return NULL;
    }
    return stack->items[--stack->count];
}

/**
 * @brief Copies src into dst ensuring null-termination.
 */
static void copy_wstr(wchar_t *dst, size_t dst_cap, const wchar_t *src) {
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

/**
 * @brief Joins a directory path and a child entry name on the heap.
 */
static wchar_t *join_path(const wchar_t *dir, const wchar_t *name) {
    size_t dir_len = wcslen(dir);
    size_t name_len = wcslen(name);
    int needs_sep = (dir_len > 0 && dir[dir_len - 1] != L'\\' &&
                     dir[dir_len - 1] != L'/');
    size_t total_len = dir_len + (size_t)needs_sep + name_len;
    wchar_t *out = (wchar_t *)malloc((total_len + 1) * sizeof(wchar_t));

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
    out[total_len] = L'\0';
    return out;
}

/**
 * @brief Builds a FindFirstFileW search pattern "<dir>\\*" on the heap.
 */
static wchar_t *build_search_pattern(const wchar_t *dir) {
    return join_path(dir, L"*");
}

/**
 * @brief Keeps only the 10 largest files sorted in descending order.
 */
static void record_largest_file(MpmStorageScanResult *result,
                                const wchar_t *dir,
                                const wchar_t *name,
                                uint64_t size_bytes) {
    size_t insert_pos;
    size_t i;
    wchar_t *full_path;

    if (result->largest_count == MPM_STORAGE_TOP_FILES_MAX &&
        size_bytes <= result->largest_files[MPM_STORAGE_TOP_FILES_MAX - 1].size_bytes) {
        return;
    }

    insert_pos = result->largest_count;
    if (insert_pos == MPM_STORAGE_TOP_FILES_MAX) {
        insert_pos = MPM_STORAGE_TOP_FILES_MAX - 1;
    }

    while (insert_pos > 0 &&
           size_bytes > result->largest_files[insert_pos - 1].size_bytes) {
        insert_pos--;
    }

    for (i = (result->largest_count < MPM_STORAGE_TOP_FILES_MAX)
                 ? result->largest_count
                 : MPM_STORAGE_TOP_FILES_MAX - 1;
         i > insert_pos;
         --i) {
        result->largest_files[i] = result->largest_files[i - 1];
    }

    if (result->largest_count < MPM_STORAGE_TOP_FILES_MAX) {
        result->largest_count++;
    }

    result->largest_files[insert_pos].size_bytes = size_bytes;
    copy_wstr(result->largest_files[insert_pos].name,
              MPM_STORAGE_NAME_MAX,
              name);

    full_path = join_path(dir, name);
    if (full_path != NULL) {
        copy_wstr(result->largest_files[insert_pos].path,
                  MPM_STORAGE_PATH_MAX,
                  full_path);
        free(full_path);
    } else {
        copy_wstr(result->largest_files[insert_pos].path,
                  MPM_STORAGE_PATH_MAX,
                  name);
    }
}

MpmStatus mpm_storage_list_volumes(MpmVolumeInfo *volumes,
                                   size_t capacity,
                                   size_t *out_count) {
    wchar_t drives_buf[512];
    wchar_t *cursor;
    DWORD needed;
    DWORD old_error_mode = 0;
    BOOL error_mode_set;
    size_t count = 0;

    if (volumes == NULL || out_count == NULL || capacity == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    *out_count = 0;

    needed = GetLogicalDriveStringsW(
        (DWORD)(sizeof(drives_buf) / sizeof(drives_buf[0])),
        drives_buf);
    if (needed == 0 || needed >= sizeof(drives_buf) / sizeof(drives_buf[0])) {
        return MPM_ERR_SYSTEM;
    }

    /* Prevent Windows "Insert a disk" popups on empty optical/removable drives. */
    error_mode_set = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &old_error_mode);

    cursor = drives_buf;
    while (*cursor != L'\0' && count < capacity) {
        MpmVolumeInfo *entry = &volumes[count];
        ULARGE_INTEGER free_available;
        ULARGE_INTEGER total_bytes;
        ULARGE_INTEGER total_free_bytes;

        memset(entry, 0, sizeof(*entry));
        copy_wstr(entry->root_path,
                  sizeof(entry->root_path) / sizeof(entry->root_path[0]),
                  cursor);

        /* Volume label is optional; leave empty if drive cannot be queried. */
        if (!GetVolumeInformationW(cursor,
                                   entry->volume_name,
                                   MPM_VOLUME_LABEL_LEN,
                                   NULL,
                                   NULL,
                                   NULL,
                                   NULL,
                                   0)) {
            entry->volume_name[0] = L'\0';
        }

        if (GetDiskFreeSpaceExW(cursor,
                                &free_available,
                                &total_bytes,
                                &total_free_bytes)) {
            entry->capacity_available = 1;
            entry->total_bytes = total_bytes.QuadPart;
            entry->free_bytes = total_free_bytes.QuadPart;
            if (total_bytes.QuadPart >= total_free_bytes.QuadPart) {
                entry->used_bytes =
                    total_bytes.QuadPart - total_free_bytes.QuadPart;
            } else {
                entry->used_bytes = 0;
            }
        } else {
            entry->capacity_available = 0;
        }

        count++;
        cursor += wcslen(cursor) + 1;
    }

    if (error_mode_set) {
        SetThreadErrorMode(old_error_mode, NULL);
    }

    *out_count = count;
    return MPM_OK;
}

MpmStatus mpm_storage_scan_folder(const wchar_t *folder_path,
                                  MpmStorageCancelFn should_cancel,
                                  MpmStorageProgressFn on_progress,
                                  void *user_data,
                                  MpmStorageScanResult *result) {
    DWORD root_attrs;
    MpmDirStack stack = {0};
    ULONGLONG last_report_ms;
    MpmStatus status = MPM_OK;

    if (folder_path == NULL || folder_path[0] == L'\0' || result == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(result, 0, sizeof(*result));

    root_attrs = GetFileAttributesW(folder_path);
    if (root_attrs == INVALID_FILE_ATTRIBUTES) {
        return MPM_ERR_IO;
    }

    if ((root_attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    /* Do not follow a junction or symlink even when chosen as the root. */
    if ((root_attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        result->skipped_count = 1;
        return MPM_OK;
    }

    if (!dir_stack_push(&stack, folder_path)) {
        return MPM_ERR_OUT_OF_MEMORY;
    }

    last_report_ms = GetTickCount64();

    while (stack.count > 0) {
        wchar_t *current_dir;
        wchar_t *pattern;
        WIN32_FIND_DATAW find_data;
        HANDLE find_handle;

        if (should_cancel != NULL && should_cancel(user_data)) {
            result->was_cancelled = 1;
            status = MPM_ERR_CANCELLED;
            break;
        }

        current_dir = dir_stack_pop(&stack);
        if (current_dir == NULL) {
            break;
        }

        pattern = build_search_pattern(current_dir);
        if (pattern == NULL) {
            free(current_dir);
            status = MPM_ERR_OUT_OF_MEMORY;
            break;
        }

        find_handle = FindFirstFileW(pattern, &find_data);
        free(pattern);

        if (find_handle == INVALID_HANDLE_VALUE) {
            /* Access denied, missing folder, or locked directory. */
            result->skipped_count++;
            free(current_dir);
            continue;
        }

        do {
            const wchar_t *name = find_data.cFileName;

            if (should_cancel != NULL && should_cancel(user_data)) {
                result->was_cancelled = 1;
                status = MPM_ERR_CANCELLED;
                break;
            }

            /* Skip current and parent directory pseudo-entries. */
            if (wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0) {
                continue;
            }

            /* Never follow junctions, symlinks, or other reparse points. */
            if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                result->skipped_count++;
                continue;
            }

            if ((find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                wchar_t *child_dir = join_path(current_dir, name);
                if (child_dir == NULL) {
                    status = MPM_ERR_OUT_OF_MEMORY;
                    break;
                }
                result->folder_count++;
                if (!dir_stack_push(&stack, child_dir)) {
                    free(child_dir);
                    status = MPM_ERR_OUT_OF_MEMORY;
                    break;
                }
                free(child_dir);
            } else {
                uint64_t file_size =
                    ((uint64_t)find_data.nFileSizeHigh << 32) |
                    (uint64_t)find_data.nFileSizeLow;

                result->file_count++;
                if (UINT64_MAX - result->total_bytes >= file_size) {
                    result->total_bytes += file_size;
                } else {
                    result->total_bytes = UINT64_MAX;
                }

                record_largest_file(result, current_dir, name, file_size);
            }

            if (on_progress != NULL) {
                ULONGLONG now_ms = GetTickCount64();
                if (now_ms - last_report_ms >= MPM_PROGRESS_INTERVAL_MS) {
                    on_progress(result, user_data);
                    last_report_ms = now_ms;
                }
            }
        } while (FindNextFileW(find_handle, &find_data));

        if (status == MPM_OK && GetLastError() != ERROR_NO_MORE_FILES) {
            result->skipped_count++;
        }

        FindClose(find_handle);
        free(current_dir);

        if (status != MPM_OK) {
            break;
        }
    }

    dir_stack_free(&stack);

    if (on_progress != NULL) {
        on_progress(result, user_data);
    }

    return status;
}

void mpm_storage_format_size(uint64_t bytes,
                             wchar_t *buffer,
                             size_t buffer_len) {
    static const double KIB = 1024.0;
    static const double MIB = 1024.0 * 1024.0;
    static const double GIB = 1024.0 * 1024.0 * 1024.0;
    static const double TIB = 1024.0 * 1024.0 * 1024.0 * 1024.0;
    double value = (double)bytes;

    if (buffer == NULL || buffer_len == 0) {
        return;
    }

    if (bytes < 1024u) {
        swprintf(buffer, buffer_len, L"%llu B", (unsigned long long)bytes);
    } else if (value < MIB) {
        swprintf(buffer, buffer_len, L"%.2f KB", value / KIB);
    } else if (value < GIB) {
        swprintf(buffer, buffer_len, L"%.2f MB", value / MIB);
    } else if (value < TIB) {
        swprintf(buffer, buffer_len, L"%.2f GB", value / GIB);
    } else {
        swprintf(buffer, buffer_len, L"%.2f TB", value / TIB);
    }
}
