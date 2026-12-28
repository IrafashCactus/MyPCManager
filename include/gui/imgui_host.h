#ifndef MPM_GUI_IMGUI_HOST_H
#define MPM_GUI_IMGUI_HOST_H

/**
 * @file imgui_host.h
 * @brief C-compatible entry point for the future Dear ImGui host.
 *
 * This declaration does not activate or implement the GUI host.
 */

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

int mpm_imgui_host_run(HINSTANCE instance, int show_command);

#ifdef __cplusplus
}
#endif

#endif /* MPM_GUI_IMGUI_HOST_H */
