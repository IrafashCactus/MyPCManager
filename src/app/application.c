/**
 * @file application.c
 * @brief Application initialization, message loop, and shutdown logic.
 */

#include "app/application.h"

#include <string.h>

#include "platform/windows_utils.h"

#define MPM_DEFAULT_WINDOW_WIDTH  780
#define MPM_DEFAULT_WINDOW_HEIGHT 740

MpmStatus mpm_app_init(MpmApp *app, HINSTANCE instance, int show_command) {
    MpmStatus status;

    if (app == NULL || instance == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(app, 0, sizeof(*app));
    app->instance = instance;

    status = mpm_window_create(&app->main_window,
                               instance,
                               MPM_APP_NAME,
                               MPM_DEFAULT_WINDOW_WIDTH,
                               MPM_DEFAULT_WINDOW_HEIGHT);
    if (status != MPM_OK) {
        return status;
    }

    status = mpm_window_show(&app->main_window, show_command);
    if (status != MPM_OK) {
        mpm_window_destroy(&app->main_window);
        return status;
    }

    /* TODO: Initialize logger and non-privileged module state here. */
    return MPM_OK;
}

int mpm_app_run(MpmApp *app) {
    MSG msg;
    BOOL result;

    if (app == NULL || app->main_window.handle == NULL) {
        return 1;
    }

    while ((result = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (result == -1) {
        wchar_t err_buf[256];
        if (mpm_win32_format_error(GetLastError(), err_buf, 256) == MPM_OK) {
            MessageBoxW(app->main_window.handle,
                        err_buf,
                        MPM_APP_NAME,
                        MB_ICONERROR | MB_OK);
        }
        app->exit_code = 1;
        return 1;
    }

    app->exit_code = (int)msg.wParam;
    return app->exit_code;
}

void mpm_app_shutdown(MpmApp *app) {
    if (app == NULL) {
        return;
    }

    /* TODO: Shut down initialized modules and flush logger before exit. */
    mpm_window_destroy(&app->main_window);
    app->instance = NULL;
}
