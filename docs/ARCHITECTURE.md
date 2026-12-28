# Architecture

My PC Manager uses a mixed C/C++ desktop architecture. Existing system
functionality remains in independent C11 modules. A C++17 host owns the window,
renderer, event loop, and Dear ImGui dashboard.

```text
src/main.c (Unicode wWinMain, C11)
        | include/gui/imgui_host.h (C ABI)
        v
src/gui/imgui_host.cpp (C++17, single UI thread)
        |                          |
        |                          +-- Dear ImGui core + official Win32/DX11 backends
        v
existing C11 modules --------------------> Windows APIs
```

## Application lifecycle

`wWinMain` in `src/main.c` calls `mpm_imgui_host_run()` through the C-compatible
declaration in `include/gui/imgui_host.h`. The host registers and creates one
Win32 window, initializes a Direct3D 11 device and swap chain, initializes the
Dear ImGui context and official backends, and owns one `PeekMessageW` loop.
There is no concurrent legacy `GetMessage` loop. `WM_SIZE` releases and
recreates the swap-chain render target. Shutdown tears down ImGui, D3D objects,
the window, and the registered class.

The old `src/app/application.c` and `src/app/window.c` implementation remains in
the repository for reference and preservation, but it is intentionally excluded
from the new executable target. It is archived legacy code: it is not used by
`wWinMain`, `mpm_imgui_host_run`, or any Makefile target. Preserve it only until
another stable branch or external integration is explicitly needed; do not add
it back to the executable target. Safe removal would require first confirming
there are no out-of-repository consumers, then deleting both files and their
headers under `include/app/` that no executable source uses.

## Module boundary and ownership

Module headers in `include/modules/` expose C declarations and C-compatible
structures. They use `extern "C"` guards when included by C++. The dashboard
calls the existing APIs directly; no duplicate system sampling logic is kept in
C++. Output structures and sampler state are owned by the caller. The monitor
sampler is an `AppState` member owned by the UI host. The GUI does not call
cleaner allocation APIs or assume ownership of module-managed memory.

| Dashboard data | Existing API | Update behavior |
| --- | --- | --- |
| CPU, memory, system-drive capacity | `mpm_monitor_init_cpu_sampler`, `mpm_monitor_sample` | Approximately once a second; first CPU sample is a baseline |
| Battery charge, AC and capacity health | `mpm_battery_query` | Every 15 seconds |
| Logical volume labels/capacity | `mpm_storage_list_volumes` | Initial load and user-requested refresh |

Each metric checks its validity/status before showing a value. The UI does not
invent network throughput; no throughput API is exposed by the existing modules.
All nine navigation pages are implemented in the ImGui host. Storage and cleaner
work is executed in one cancelable worker; network and maintenance operations
use separate worker threads. Each worker copies results into a mutex-protected
snapshot before it joins or the UI consumes it.

## Threading and responsiveness

Dear ImGui and Direct3D calls stay on the main UI thread. Folder scans, cleaner
scans/deletion, network operations and maintenance queries run in worker
threads and publish copied snapshots to the UI under mutexes. Shutdown cancels
file workers and joins every worker before destroying the UI, COM, D3D and
logger resources. Network and maintenance modules do not currently accept a
cancellation callback, so shutdown waits for bounded/native calls to finish.
Minimized windows wait for messages instead of rendering in a busy loop.

## Build and dependencies

GNU Make compiles C files with MinGW GCC in C11 mode and C++ files with MinGW
G++ in C++17 mode. C and C++ objects use separate build paths, generated header
dependencies, and the final executable is linked with G++. The build statically
links libgcc and libstdc++; Win32, Direct3D 11, DXGI and D3DCompiler remain
Windows system DLL dependencies.

Dear ImGui v1.93.1 is pinned in `third_party/imgui/UPSTREAM.md`. The project
builds the core and the official Win32 and DX11 backends directly. No ImPlot,
package manager, or GUI runtime installation is required.

## Brand resources

The supplied app icon, logo, and wordmark JPEGs live in `assets/` and are
embedded through `resources/app.rc`. Windows Imaging Component decodes the
wordmark/logo into Direct3D textures for the sidebar and builds the app icon
used by the native window class. The generated ICO remains as a fallback.
Windows Imaging Component is linked through the `windowscodecs` system library.
