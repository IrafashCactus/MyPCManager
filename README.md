# My PC Manager

A lightweight Windows desktop utility with a **C11 system layer** and a **C++17 Dear ImGui interface**.

> **Status:** The Dear ImGui dashboard is implemented. Overview monitoring, battery status, and logical volume capacity are connected. Other module pages remain explicitly unavailable in this dashboard until their controls are integrated.

## Objectives

- Provide essential Windows maintenance and monitoring tools in a single standalone executable.
- Depend strictly on native Windows APIs — no heavy UI frameworks and no Python, Node.js, Java, or PowerShell at runtime.
- Run without administrator privileges by default, requesting elevation only when an operation genuinely requires it.
- Keep modules small, independent, readable, and straightforward to test.
- Never perform destructive file cleanup without a read-only preview and explicit user confirmation.

## Technology Stack

- **Languages:** C (C11 modules) and C++ (C++17 GUI host)
- **Target OS:** Windows 10 / 11 (x64)
- **UI:** Dear ImGui with official Win32 and Direct3D 11 backends
- **Compiler:** MinGW-w64 GCC and G++ (`x86_64-w64-mingw32-gcc`, `x86_64-w64-mingw32-g++`)
- **Build System:** GNU Make (`Makefile`)
- **Development Environment:** Ubuntu on WSL
- **Version Control:** Git

## Project Structure

```text
MyPCManager/
├── src/
│   ├── main.c                       # wWinMain delegates to the C-compatible GUI host
│   ├── gui/imgui_host.cpp           # Win32/D3D11 lifecycle and dashboard
│   ├── app/
│   │   ├── application.c            # App lifecycle and message loop
│   │   └── window.c                 # Main window, tabs, controls, and UI event handling
│   ├── modules/
│   │   ├── power.c                  # Shutdown, restart, countdown, cancel
│   │   ├── cleaner.c                # Safe temp-file preview and cleanup
│   │   ├── storage.c                # Volume capacity and read-only folder scans
│   │   ├── monitor.c                # CPU, RAM, and disk usage sampling
│   │   ├── battery.c                # Battery presence, AC state, and charge status
│   │   ├── network.c                # Network diagnostics and DNS helpers
│   │   ├── maintenance.c            # Read-only startup app inspection
│   │   └── logger.c                 # Activity logging and history
│   └── platform/
│       └── windows/
│           └── windows_utils.c      # Shared Win32 helper utilities
├── third_party/imgui/               # Pinned upstream core and official backends
├── include/
│   ├── common.h                     # Shared constants and MpmStatus enum
│   ├── app/                         # Application and window headers
│   ├── modules/                     # Independent module headers
│   └── platform/                    # Windows platform helper headers
├── docs/
│   ├── ARCHITECTURE.md              # Design and module boundaries
│   ├── DEVELOPMENT.md               # WSL, MinGW-w64, build, debug, Git guide
│   └── SECURITY.md                  # Safety, privilege, and privacy policy
├── scripts/                         # Reserved for helper scripts
├── build/                           # Build output (PCManager.exe, ignored by Git)
├── .gitignore
├── Makefile
├── README.md
└── LICENSE
```

## Development Setup

On Ubuntu (WSL), install the MinGW-w64 cross-compiler and GNU Make:

```bash
sudo apt update
sudo apt install -y gcc-mingw-w64-x86-64 make
```

Verify the toolchain:

```bash
x86_64-w64-mingw32-gcc --version
make --version
```

See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) for full setup, debugging, and Git workflow instructions.

## Compilation Instructions

```bash
make          # Build optimized release binary: build/PCManager.exe
make debug    # Build with debug symbols (-g3 -O0 -DMPM_DEBUG)
make release  # Build optimized, stripped release binary (-O2 -DNDEBUG)
make interop-check # Build C modules and C++ linkage smoke test
make clean    # Remove generated build artifacts
make help     # Show available targets
```

To run the built executable from WSL on Windows:

```bash
./build/PCManager.exe
```

The executable vendors Dear ImGui v1.93.1, so no ImGui installation step is
needed. GCC/G++ MinGW-w64 and GNU Make are required. C++ runtime libraries are
linked statically; Direct3D, DXGI, D3DCompiler and other Windows system DLLs are
provided by Windows.

The supplied Shine Cactus app icon, logo, and wordmark JPEGs are embedded into
the executable. Windows Imaging Component decodes the images for the window icon
and dashboard branding, so the app does not need loose image files at runtime.

## Dashboard status

- **Overview and System Monitor:** Real CPU, physical memory and Windows system-drive metrics from the existing C monitor module; fixed 60-sample CPU/memory history with labeled live charts.
- **Battery:** Charge, AC/charging state and capacity health when Windows/device firmware reports it. Queried every 15 seconds.
- **Storage Scanner:** Real logical volume labels and capacity/free space from the C storage module.
- **Other pages:** Navigation is present, with clear status text for features that are not yet integrated into this GUI. The existing C modules remain in the project.

Network throughput is shown as unavailable because no throughput sampling API is exposed by the current modules. Battery capacity health is unavailable on devices that do not expose design and full-charge capacity through Windows.

## License

Licensed under the [MIT License](LICENSE).
