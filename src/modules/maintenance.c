/**
 * @file maintenance.c
 * @brief Windows maintenance and startup inspection module (not yet implemented).
 */

#include "modules/maintenance.h"

MpmStatus mpm_maintenance_list_startup_apps(MpmStartupEntry *entries,
                                            size_t capacity,
                                            size_t *out_count) {
    if (entries == NULL || out_count == NULL || capacity == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    *out_count = 0;

    /*
     * TODO: Read HKCU/HKLM Run keys with read-only access (KEY_READ) and
     * enumerate user/common Startup folders resolved via SHGetKnownFolderPath.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}
