#ifndef MPM_MODULES_NETWORK_H
#define MPM_MODULES_NETWORK_H

/**
 * @file network.h
 * @brief Network diagnostics and safe DNS inspection/management declarations.
 */

#include "common.h"

/**
 * @brief Flushes the local Windows DNS resolver cache.
 *
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_network_flush_dns(void);

/**
 * @brief Runs basic connectivity and adapter diagnostics.
 *
 * @return MPM_OK on success, or MPM_ERR_NOT_IMPLEMENTED until implemented.
 */
MpmStatus mpm_network_run_diagnostics(void);

#endif /* MPM_MODULES_NETWORK_H */
