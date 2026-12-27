/**
 * @file window.c
 * @brief Minimal native Win32 window implementation for build verification.
 */

#include "app/window.h"

#include <string.h>

static const wchar_t *const MPM_WINDOW_CLASS_NAME = L"MyPCManagerMainWindow";

static LRESULT CALLBACK mpm_window_proc(HWND hwnd,
                                        UINT message,
                                        WPARAM wparam,
                                        LPARAM lparam) {
    MpmWindow *window;

    if (message == WM_NCCREATE) {
        CREATESTRUCTW *create_struct = (CREATESTRUCTW *)lparam;
        window = (MpmWindow *)create_struct->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)window);
        if (window != NULL) {
            window->handle = hwnd;
        }
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }

    window = (MpmWindow *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (message) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc != NULL) {
                const wchar_t *notice =
                    L"My PC Manager — Initial foundation build.";
                RECT rect;
                GetClientRect(hwnd, &rect);
                DrawTextW(hdc,
                          notice,
                          -1,
                          &rect,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            if (window != NULL) {
                window->handle = NULL;
            }
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
    }
}

MpmStatus mpm_window_create(MpmWindow *window,
                            HINSTANCE instance,
                            const wchar_t *title,
                            int width,
                            int height) {
    WNDCLASSEXW wc;
    HWND hwnd;

    if (window == NULL || instance == NULL || title == NULL ||
        width <= 0 || height <= 0) {
        return MPM_ERR_INVALID_ARG;
    }

    memset(window, 0, sizeof(*window));
    window->instance = instance;
    window->class_name = MPM_WINDOW_CLASS_NAME;
    window->width = width;
    window->height = height;

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = mpm_window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = window->class_name;

    if (RegisterClassExW(&wc) == 0) {
        return MPM_ERR_SYSTEM;
    }
    window->is_registered = 1;

    hwnd = CreateWindowExW(0,
                           window->class_name,
                           title,
                           WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT,
                           CW_USEDEFAULT,
                           width,
                           height,
                           NULL,
                           NULL,
                           instance,
                           window);
    if (hwnd == NULL) {
        mpm_window_destroy(window);
        return MPM_ERR_SYSTEM;
    }

    window->handle = hwnd;

    /* TODO: Build application layout, menus, and module views later. */
    return MPM_OK;
}

MpmStatus mpm_window_show(const MpmWindow *window, int show_command) {
    if (window == NULL || window->handle == NULL) {
        return MPM_ERR_INVALID_ARG;
    }

    ShowWindow(window->handle, show_command);
    if (!UpdateWindow(window->handle)) {
        return MPM_ERR_SYSTEM;
    }

    return MPM_OK;
}

void mpm_window_destroy(MpmWindow *window) {
    if (window == NULL) {
        return;
    }

    if (window->handle != NULL) {
        DestroyWindow(window->handle);
        window->handle = NULL;
    }

    if (window->is_registered && window->instance != NULL &&
        window->class_name != NULL) {
        UnregisterClassW(window->class_name, window->instance);
        window->is_registered = 0;
    }

    window->instance = NULL;
}
