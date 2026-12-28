# My PC Manager

A lightweight, native Windows desktop utility written in **C11** using the **Win32 API**.

> **Status:** Early working application with system monitoring, storage scans, temporary-file cleanup, power management, network tools, and read-only Windows maintenance inspection.

## Objectives

- Provide essential Windows maintenance and monitoring tools in a single standalone executable.
- Depend strictly on native Windows APIs — no heavy UI frameworks and no Python, Node.js, Java, or PowerShell at runtime.
- Run without administrator privileges by default, requesting elevation only when an operation genuinely requires it.
- Keep modules small, independent, readable, and straightforward to test.
- Never perform destructive file cleanup without a read-only preview and explicit user confirmation.

## Technology Stack

- **Language:** C (C11 standard)
- **Target OS:** Windows 10 / 11 (x64)
- **UI:** Native Win32 API (Unicode)
- **Compiler:** MinGW-w64 GCC (`x86_64-w64-mingw32-gcc`)
- **Build System:** GNU Make (`Makefile`)
- **Development Environment:** Ubuntu on WSL
- **Version Control:** Git

## Project Structure

```text
MyPCManager/
├── src/
│   ├── main.c                       # wWinMain entry point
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
make clean    # Remove generated build artifacts
make help     # Show available targets
```

To run the built executable from WSL on Windows:

```bash
./build/PCManager.exe
```

## Current Features

- **Power management:** Confirmed shutdown/restart scheduling, immediate actions, and cancellation.
- **Storage:** Drive capacity listing and read-only folder scans with largest-file summaries.
- **Cleanup:** Preview and confirmed cleanup for selected temporary locations and the Recycle Bin.
- **Monitoring:** CPU, memory, system-drive, battery charge, and battery capacity health estimate when reported by the device.
- **Network:** Adapter details, user-requested ICMP and DNS checks, and confirmed DNS cache flushing.
- **Windows maintenance:** Manually refreshed process snapshots, read-only startup entries, and a limited Windows Update service-status overview.
- **Logging:** Local activity summaries with a bounded log file.

Battery capacity health is unavailable on devices that do not expose design and full-charge capacity through Windows. The Windows Update panel reports service state only; it does not determine update history or whether the system is up to date.

## License

Licensed under the [MIT License](LICENSE).
