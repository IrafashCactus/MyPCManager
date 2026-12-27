#ifndef MPM_APP_APPLICATION_H
#define MPM_APP_APPLICATION_H

/**
 * @file application.h
 * @brief Top-level application lifecycle and message loop orchestration.
 */

#include <windows.h>

#include "app/window.h"
#include "common.h"

/**
 * @brief Owns top-level runtime state for a single application instance.
 */
typedef struct MpmApp {
    HINSTANCE instance;
    MpmWindow main_window;
    int exit_code;
} MpmApp;

/**
 * @brief Initializes core application state and creates the main window.
 *
 * @param app Pointer to an MpmApp structure to initialize.
 * @param instance Application module instance handle from wWinMain.
 * @param show_command Initial window show command from wWinMain.
 * @return MPM_OK on success, or an error status on failure.
 */
MpmStatus mpm_app_init(MpmApp *app, HINSTANCE instance, int show_command);

/**
 * @brief Runs the native Win32 message loop until the application exits.
 *
 * @param app Initialized MpmApp structure.
 * @return Process exit code (0 on clean shutdown).
 */
int mpm_app_run(MpmApp *app);

/**
 * @brief Releases all resources owned by the application.
 *
 * Safe to call after a partial initialization failure.
 *
 * @param app Pointer to the MpmApp structure to shut down.
 */
void mpm_app_shutdown(MpmApp *app);

#endif /* MPM_APP_APPLICATION_H */
