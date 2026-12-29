# My PC Manager

A lightweight Windows desktop utility with a **C11 system layer** and a **C++17 Dear ImGui interface**.

> **Status:** All nine dashboard pages are implemented and connected to native C modules. Runtime behavior still requires Windows 10/11 verification; cross-compilation does not prove real desktop or system-operation behavior.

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
make installer # Build the portable Release EXE and Inno Setup installer (Windows only)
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

- **Overview:** Live CPU, physical memory, system-drive usage and battery summary.
- **System Monitor:** 60-sample CPU/memory history and system-drive details.
- **Storage Scanner:** Logical volume refresh plus worker-backed read-only folder scanning and cancellation.
- **Power Management:** Confirmed shutdown/restart scheduling and cancellation through native Windows APIs.
- **Safe Cleaner:** Worker-backed preview and explicit-confirmation cleanup for allow-listed temp locations and the Recycle Bin.
- **Network Tools:** Adapter inspection, IPv4 connectivity testing, DNS resolution, and confirmed DNS-cache flush.
- **Battery:** Dedicated charge, AC, charging, and capacity-health view.
- **Windows Maintenance:** Read-only process, startup-app, and Windows Update service queries.
- **Settings:** Monitoring interval and bounded local activity-log initialization.

Network throughput is intentionally unavailable because no throughput API is exposed by the current module. Battery capacity health is unavailable on devices that do not report design/full-charge capacity through Windows.

See [Windows release validation](docs/RELEASE_VALIDATION.md) and the
[Windows test checklist](docs/WINDOWS_TEST_CHECKLIST.md) for real-system testing.
Use the [Windows test report template](docs/WINDOWS_TEST_REPORT_TEMPLATE.md)
when recording validation results.
Review the [final release audit](docs/FINAL_RELEASE_AUDIT.md) for repository
audit findings and remaining Windows-only validation.

## Windows beta installer

The version `1.0.0-beta.1` installer is optional and is built from the existing
Release executable with Inno Setup 6. The portable executable remains available
at [build/PCManager.exe](build/PCManager.exe). Installer instructions are in
[packaging/windows/README.md](packaging/windows/README.md).

## License

Licensed under the [MIT License](LICENSE).
