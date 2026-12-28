/**
 * @file monitor.c
 * @brief System resource monitoring module using native Win32 APIs.
 */

#include "modules/monitor.h"

#include <string.h>
#include <windows.h>

/**
 * @brief Converts a Win32 FILETIME pair into a 64-bit integer count of
 *        100-nanosecond intervals without strict-aliasing pointer casts.
 */
static uint64_t filetime_to_u64(const FILETIME *ft) {
    return ((uint64_t)ft->dwHighDateTime << 32) | (uint64_t)ft->dwLowDateTime;
}

/**
 * @brief Clamps a percentage value into the [0.0, 100.0] range.
 */
static double clamp_percent(double value) {
    if (value < 0.0) {
        return 0.0;
    }
    if (value > 100.0) {
        return 100.0;
    }
    return value;
}

/**
 * @brief Samples CPU usage from the delta between two GetSystemTimes() calls.
 *
 * Note: Windows counts idle time inside kernel_time, so busy time is
 * (kernel_delta + user_delta) - idle_delta.
 */
static int sample_cpu(MpmCpuSampler *sampler,
                      int *out_valid,
                      double *out_percent) {
    FILETIME idle_ft;
    FILETIME kernel_ft;
    FILETIME user_ft;
    uint64_t idle_now;
    uint64_t kernel_now;
    uint64_t user_now;

    *out_valid = 0;

    if (!GetSystemTimes(&idle_ft, &kernel_ft, &user_ft)) {
        return 0;
    }

    idle_now = filetime_to_u64(&idle_ft);
    kernel_now = filetime_to_u64(&kernel_ft);
    user_now = filetime_to_u64(&user_ft);

    /* First reading establishes the baseline; no percentage yet. */
    if (!sampler->has_previous) {
        sampler->prev_idle = idle_now;
        sampler->prev_kernel = kernel_now;
        sampler->prev_user = user_now;
        sampler->has_previous = 1;
        return 1;
    }

    /* Guard against counter reset/anomaly between readings. */
    if (idle_now < sampler->prev_idle ||
        kernel_now < sampler->prev_kernel ||
        user_now < sampler->prev_user) {
        sampler->prev_idle = idle_now;
        sampler->prev_kernel = kernel_now;
        sampler->prev_user = user_now;
        return 1;
    }

    {
        uint64_t idle_delta = idle_now - sampler->prev_idle;
        uint64_t kernel_delta = kernel_now - sampler->prev_kernel;
        uint64_t user_delta = user_now - sampler->prev_user;
        uint64_t total_delta = kernel_delta + user_delta;

        /* Called too soon for any timer tick to elapse; keep prior baseline. */
        if (total_delta == 0) {
            return 1;
        }

        sampler->prev_idle = idle_now;
        sampler->prev_kernel = kernel_now;
        sampler->prev_user = user_now;

        if (idle_delta > total_delta) {
            *out_percent = 0.0;
        } else {
            uint64_t busy_delta = total_delta - idle_delta;
            *out_percent = clamp_percent(((double)busy_delta * 100.0) /
                                         (double)total_delta);
        }
    }

    *out_valid = 1;
    return 1;
}

/**
 * @brief Reads physical memory totals and usage via GlobalMemoryStatusEx().
 */
static int sample_memory(MpmSystemSnapshot *snapshot) {
    MEMORYSTATUSEX status;

    memset(&status, 0, sizeof(status));
    status.dwLength = sizeof(status);

    if (!GlobalMemoryStatusEx(&status)) {
        return 0;
    }

    snapshot->memory_total_bytes = status.ullTotalPhys;
    if (status.ullTotalPhys >= status.ullAvailPhys) {
        snapshot->memory_used_bytes = status.ullTotalPhys - status.ullAvailPhys;
    } else {
        snapshot->memory_used_bytes = 0;
    }

    if (status.ullTotalPhys > 0) {
        snapshot->memory_usage_percent =
            clamp_percent(((double)snapshot->memory_used_bytes * 100.0) /
                          (double)status.ullTotalPhys);
    } else {
        snapshot->memory_usage_percent = 0.0;
    }

    return 1;
}

/**
 * @brief Resolves the Windows system drive root (e.g., L"C:\\") at runtime.
 */
static int get_system_drive_root(wchar_t *out_root, size_t out_len) {
    wchar_t win_dir[MAX_PATH];
    UINT length;

    if (out_root == NULL || out_len < 4) {
        return 0;
    }

    length = GetWindowsDirectoryW(win_dir, MAX_PATH);
    if (length < 3 || length >= MAX_PATH) {
        return 0;
    }

    if (win_dir[1] != L':' || win_dir[2] != L'\\') {
        return 0;
    }

    out_root[0] = win_dir[0];
    out_root[1] = L':';
    out_root[2] = L'\\';
    out_root[3] = L'\0';
    return 1;
}

/**
 * @brief Queries total, used, and free space for the Windows system drive.
 */
static int sample_system_disk(MpmSystemSnapshot *snapshot) {
    ULARGE_INTEGER free_available;
    ULARGE_INTEGER total_bytes;
    ULARGE_INTEGER total_free_bytes;

    if (!get_system_drive_root(snapshot->system_drive,
                               sizeof(snapshot->system_drive) /
                                   sizeof(snapshot->system_drive[0]))) {
        return 0;
    }

    if (!GetDiskFreeSpaceExW(snapshot->system_drive,
                             &free_available,
                             &total_bytes,
                             &total_free_bytes)) {
        return 0;
    }

    snapshot->disk_total_bytes = total_bytes.QuadPart;
    snapshot->disk_free_bytes = total_free_bytes.QuadPart;
    if (total_bytes.QuadPart >= total_free_bytes.QuadPart) {
        snapshot->disk_used_bytes =
            total_bytes.QuadPart - total_free_bytes.QuadPart;
    } else {
        snapshot->disk_used_bytes = 0;
    }

    if (snapshot->disk_total_bytes > 0) {
        snapshot->disk_usage_percent =
            clamp_percent(((double)snapshot->disk_used_bytes * 100.0) /
                          (double)snapshot->disk_total_bytes);
    } else {
        snapshot->disk_usage_percent = 0.0;
    }

    return 1;
}

void mpm_monitor_init_cpu_sampler(MpmCpuSampler *sampler) {
    if (sampler == NULL) {
        return;
    }

    memset(sampler, 0, sizeof(*sampler));
}

MpmStatus mpm_monitor_sample(MpmCpuSampler *sampler,
                             MpmSystemSnapshot *snapshot) {
    int any_succeeded = 0;

    if (sampler == NULL || snapshot == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(snapshot, 0, sizeof(*snapshot));

    if (sample_cpu(sampler,
                   &snapshot->cpu_valid,
                   &snapshot->cpu_usage_percent)) {
        any_succeeded = 1;
    }

    snapshot->memory_valid = sample_memory(snapshot);
    if (snapshot->memory_valid) {
        any_succeeded = 1;
    }

    snapshot->disk_valid = sample_system_disk(snapshot);
    if (snapshot->disk_valid) {
        any_succeeded = 1;
    }

    return any_succeeded ? MPM_OK : MPM_ERR_SYSTEM;
}
