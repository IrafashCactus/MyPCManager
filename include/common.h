#ifndef MPM_COMMON_H
#define MPM_COMMON_H

/**
 * @file common.h
 * @brief Shared application constants, version macros, and status codes.
 */

#define MPM_APP_NAME        L"My PC Manager"
#define MPM_APP_VERSION_STR L"1.0.0-beta.1"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Explicit return codes used across all application and module APIs.
 */
typedef enum MpmStatus {
    MPM_OK = 0,
    MPM_ERR_INVALID_ARG,
    MPM_ERR_NOT_IMPLEMENTED,
    MPM_ERR_SYSTEM,
    MPM_ERR_ACCESS_DENIED,
    MPM_ERR_OUT_OF_MEMORY,
    MPM_ERR_IO,
    MPM_ERR_CANCELLED
} MpmStatus;

/**
 * @brief Returns a human-readable description for an MpmStatus code.
 *
 * @param status Status value to describe.
 * @return Null-terminated static ASCII string describing the status.
 */
static inline const char *mpm_status_to_string(MpmStatus status) {
    switch (status) {
        case MPM_OK:                  return "Success";
        case MPM_ERR_INVALID_ARG:     return "Invalid argument";
        case MPM_ERR_NOT_IMPLEMENTED: return "Not implemented";
        case MPM_ERR_SYSTEM:          return "Windows system API error";
        case MPM_ERR_ACCESS_DENIED:   return "Administrator privileges required";
        case MPM_ERR_OUT_OF_MEMORY:   return "Out of memory";
        case MPM_ERR_IO:              return "Input/output error";
        case MPM_ERR_CANCELLED:       return "Operation cancelled";
        default:                      return "Unknown error";
    }
}

#ifdef __cplusplus
}
#endif

#endif /* MPM_COMMON_H */
