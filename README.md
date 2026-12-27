# My PC Manager

A lightweight, native Windows desktop utility written in **C11** using the **Win32 API**.

> **Status:** Initial repository foundation. Only the minimal compilable entry point, window shell, module interfaces, build system, and documentation are in place. Maintenance features are planned and intentionally not implemented yet.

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
│   │   └── window.c                 # Minimal native Win32 main window
│   ├── modules/
│   │   ├── power.c                  # Shutdown, restart, countdown, cancel
│   │   ├── cleaner.c                # Safe temp-file preview and cleanup
│   │   ├── storage.c                # Logical volume capacity inspection
│   │   ├── monitor.c                # CPU, RAM, and disk usage sampling
│   │   ├── battery.c                # Battery status and health reporting
│   │   ├── network.c                # Network diagnostics and DNS helpers
│   │   ├── maintenance.c            # Maintenance & startup app inspection
│   │   └── logger.c                 # Activity logging and history
│   └── platform/
│       └── windows/
│           └── windows_utils.c      # Shared Win32 helper utilities
├── include/
│   ├── common.h                     # Shared constants and MpmStatus enum
│   ├── app/                         # Application and window headers
│   ├── modules/                     # Independent module headers
│   └── platform/                    # Windows platform helper headers
├── tests/
│   ├── unit/                        # Unit tests (future)
│   └── integration/                 # Integration tests (future)
├── assets/
│   └── icons/                       # Application icons and resources (future)
├── docs/
│   ├── ARCHITECTURE.md              # Design and module boundaries
│   ├── DEVELOPMENT.md               # WSL, MinGW-w64, build, debug, Git guide
│   └── SECURITY.md                  # Safety, privilege, and privacy policy
├── scripts/                         # Helper build/packaging scripts (future)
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

## Planned Features

- **Power management:** Shutdown, restart, countdown timer, and cancellation.
- **Storage management:** Drive capacity inspection and safe temporary-file cleanup (preview + confirmation).
- **System monitoring:** Lightweight CPU, RAM, and disk usage metrics.
- **Battery reporting:** Charge status, AC state, and battery capacity/health metrics on laptops.
- **Network tools:** Adapter/connectivity diagnostics and safe DNS cache flushing/management.
- **Windows maintenance:** Read-only startup application inspection and routine checks.
- **Maintenance history:** Local, bounded, privacy-aware activity log.

## License

Licensed under the [MIT License](LICENSE).
