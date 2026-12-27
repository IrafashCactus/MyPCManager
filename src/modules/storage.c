/**
 * @file storage.c
 * @brief Logical volume and disk capacity inspection module (not yet implemented).
 */

#include "modules/storage.h"

MpmStatus mpm_storage_list_volumes(MpmVolumeInfo *volumes,
                                   size_t capacity,
                                   size_t *out_count) {
    if (volumes == NULL || out_count == NULL || capacity == 0) {
        return MPM_ERR_INVALID_ARG;
    }

    *out_count = 0;

    /*
     * TODO: Enumerate mounted drives using GetLogicalDriveStringsW /
     * GetVolumeInformationW and read space metrics via GetDiskFreeSpaceExW.
     */
    return MPM_ERR_NOT_IMPLEMENTED;
}
