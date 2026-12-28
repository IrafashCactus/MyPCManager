#ifndef MPM_MODULES_LOGGER_H
#define MPM_MODULES_LOGGER_H

/**
 * @file logger.h
 * @brief Maintenance history and structured activity logging declarations.
 */

#include <wchar.h>

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Severity levels for logged application and maintenance events.
 */
typedef enum MpmLogLevel {
    MPM_LOG_INFO = 0,
    MPM_LOG_WARNING,
    MPM_LOG_ERROR
} MpmLogLevel;

/**
 * @brief Initializes the activity logger using a runtime-resolved log path.
 *
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_logger_init(void);

/**
 * @brief Records a maintenance or diagnostic message.
 *
 * @param level Severity level of the entry.
 * @param module Short module name originating the message.
 * @param message Wide-string message without sensitive user data.
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_logger_write(MpmLogLevel level,
                           const char *module,
                           const wchar_t *message);

/**
 * @brief Flushes pending entries and closes logger resources.
 */
void mpm_logger_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* MPM_MODULES_LOGGER_H */
