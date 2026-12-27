# Architecture

This document describes the initial architecture of **My PC Manager** and the conventions that keep its codebase maintainable as features are added.

## Architectural Goals

1. **Native first:** Built directly on Win32 APIs in C11 for low memory footprint, instant startup, and zero external runtime dependencies.
2. **Modular isolation:** Each maintenance domain lives in its own header/source pair and communicates through explicit data structures and `MpmStatus` return codes.
3. **No background services:** All work runs on demand inside the user-launched desktop process.
4. **No hidden global state:** Application and window state are stored in structs (`MpmApp`, `MpmWindow`) and passed explicitly via pointers.
5. **Explicit error handling:** Every fallible function returns an `MpmStatus` code rather than silently ignoring errors or pretending to succeed.

## Layered Structure

```text
+-------------------------------------------------------+
|                   src/main.c                          |
|         (wWinMain entry point, top-level error)       |
+--------------------------+----------------------------+
                           |
                           v
+-------------------------------------------------------+
|                    src/app/                           |
|   application.c (lifecycle, message loop)             |
|   window.c      (Win32 window class & procedure)      |
+--------------------------+----------------------------+
                           |  (planned calls via headers)
                           v
+-------------------------------------------------------+
|                   src/modules/                        |
|  power | cleaner | storage | monitor | battery        |
|  network | maintenance | logger                       |
+--------------------------+----------------------------+
                           |
                           v
+-------------------------------------------------------+
|              src/platform/windows/                    |
|   windows_utils.c (shared Win32 helpers & errors)     |
+--------------------------+----------------------------+
                           |
                           v
+-------------------------------------------------------+
|         Native Windows 10/11 APIs (x64)               |
|         user32.dll, kernel32.dll, etc.                |
+-------------------------------------------------------+
```

## Module Responsibilities

| Module | Header | Responsibility |
| --- | --- | --- |
| `application` | `include/app/application.h` | Initializes core state, owns the main window, runs the Win32 message loop, and handles clean shutdown. |
| `window` | `include/app/window.h` | Registers the window class, creates/destroys the Win32 window, and dispatches UI messages using `GWLP_USERDATA` instead of globals. |
| `power` | `include/modules/power.h` | Schedules shutdown/restart with countdown and supports cancellation. |
| `cleaner` | `include/modules/cleaner.h` | Performs read-only preview scans of safe temp directories and executes deletion only after explicit confirmation. |
| `storage` | `include/modules/storage.h` | Enumerates logical drives and queries total/free space. |
| `monitor` | `include/modules/monitor.h` | Samples CPU, RAM, and disk usage without heavy background polling. |
| `battery` | `include/modules/battery.h` | Reads battery presence, charging state, charge percentage, and capacity metrics. |
| `network` | `include/modules/network.h` | Runs non-destructive diagnostics and safe DNS operations (e.g., cache flush). |
| `maintenance` | `include/modules/maintenance.h` | Enumerates startup applications and performs read-only Windows maintenance checks. |
| `logger` | `include/modules/logger.h` | Records structured maintenance events to a runtime-resolved, size-bounded log file. |
| `windows_utils` | `include/platform/windows_utils.h` | Centralizes reusable Win32 helpers such as `FormatMessageW` error formatting. |

## Communication Between Modules

- **Common contract (`include/common.h`):** Defines `MpmStatus` and `mpm_status_to_string()`. Modules must not include headers from `src/app/` or `include/app/`.
- **Data ownership:** Callers allocate output structs or buffers and pass them by pointer alongside buffer capacities. Modules do not leak hidden heap allocations back to the UI layer.
- **UI decoupling:** Feature modules never create message boxes or assume UI state. The `app/` layer translates `MpmStatus` results into user-facing dialogs or views.
- **Honest stubs during scaffolding:** Unimplemented module functions explicitly return `MPM_ERR_NOT_IMPLEMENTED` rather than faking success.

## Windows API Integration

- **Unicode throughout:** Compiled with `-DUNICODE -D_UNICODE`, using wide-character (`W`) Win32 APIs and `wWinMain` (`-municode`).
- **Lean headers:** Compiled with `-DWIN32_LEAN_AND_MEAN` and `-D_WIN32_WINNT=0x0A00` (Windows 10/11 target).
- **Minimal link footprint:** Currently links only `user32` and `kernel32`, with `-static-libgcc` so the resulting executable does not depend on external MinGW runtime DLLs. Additional Windows system libraries (such as `iphlpapi` or `shell32`) should only be added when a module actually uses them.
- **Dynamic paths only:** Future file and log operations must resolve paths at runtime (`GetTempPathW`, `SHGetKnownFolderPath`) rather than hardcoding drive letters or usernames.

## Coding Conventions

- Prefix public functions with `mpm_`, types with `Mpm`, and macros/enum constants with `MPM_`.
- Use header guards matching the path: `MPM_<SUBDIR>_<FILE>_H`.
- Keep headers self-contained by including every standard header their declarations use.
- Clean up all Win32 handles, registrations, and memory on both normal and error exit paths.
