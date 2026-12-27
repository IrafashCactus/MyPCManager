/**
 * @file main.c
 * @brief Windows entry point for My PC Manager.
 */

#include <windows.h>

#include "app/application.h"
#include "common.h"

/**
 * @brief Native Unicode Windows GUI entry point.
 */
int WINAPI wWinMain(HINSTANCE instance,
                    HINSTANCE prev_instance,
                    PWSTR cmd_line,
                    int show_command) {
    MpmApp app = {0};
    MpmStatus status;
    int exit_code;

    (void)prev_instance;
    (void)cmd_line;

    status = mpm_app_init(&app, instance, show_command);
    if (status != MPM_OK) {
        MessageBoxW(NULL,
                    L"Failed to initialize My PC Manager.",
                    MPM_APP_NAME,
                    MB_ICONERROR | MB_OK);
        mpm_app_shutdown(&app);
        return 1;
    }

    exit_code = mpm_app_run(&app);
    mpm_app_shutdown(&app);

    return exit_code;
}
