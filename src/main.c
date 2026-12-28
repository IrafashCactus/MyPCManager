/**
 * @file main.c
 * @brief Windows entry point for My PC Manager.
 */

#include <windows.h>

#include "gui/imgui_host.h"
#include "common.h"

/**
 * @brief Native Unicode Windows GUI entry point.
 */
int WINAPI wWinMain(HINSTANCE instance,
                    HINSTANCE prev_instance,
                    PWSTR cmd_line,
                    int show_command) {
    (void)prev_instance;
    (void)cmd_line;
    return mpm_imgui_host_run(instance, show_command);
}
