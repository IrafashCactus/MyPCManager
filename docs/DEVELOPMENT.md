# Development Guide

## Environment Setup (Ubuntu on WSL)

My PC Manager is developed on Ubuntu under WSL and cross-compiled to a native Windows x64 executable using MinGW-w64.

### 1. Install Required Packages

```bash
sudo apt update
sudo apt install -y gcc-mingw-w64-x86-64 make git
```

Optional tools useful for inspecting executables and debugging:

```bash
sudo apt install -y binutils-mingw-w64-x86-64 file
```

### 2. Verify Installation

```bash
x86_64-w64-mingw32-gcc --version
make --version
```

## Building the Project

All build commands run from the repository root:

| Command | Effect |
| --- | --- |
| `make` | Builds the optimized release binary at `build/PCManager.exe`. |
| `make debug` | Builds with `-g3 -O0 -DMPM_DEBUG` for debugging. |
| `make release` | Builds with `-O2 -DNDEBUG` and strips symbols (`-s`). |
| `make clean` | Removes `build/obj/` and `build/PCManager.exe` (keeps `build/.gitkeep`). |
| `make help` | Prints available targets and descriptions. |

Object files are separated under `build/obj/debug/` and `build/obj/release/`, so switching between debug and release never mixes incompatible `.o` files. Header dependency files (`.d`) are generated automatically with `-MMD -MP`.

## Running and Verifying on Windows

WSL can launch Windows executables directly via interop:

```bash
./build/PCManager.exe
```

You can also copy `build/PCManager.exe` to a Windows folder or run it from PowerShell/Command Prompt:

```powershell
.\build\PCManager.exe
```

To verify the binary format and imported DLLs from WSL:

```bash
file build/PCManager.exe
x86_64-w64-mingw32-objdump -p build/PCManager.exe | grep "DLL Name"
```

The executable should be a `PE32+ executable (GUI) x86-64`. Imported DLLs vary with the APIs linked by the Makefile; they should be Windows system libraries. This inspection does not replace running the application on Windows.

## Debugging

1. Build with debugging symbols:
   ```bash
   make debug
   ```
2. On Windows, you can attach a MinGW-compatible debugger (such as `gdb` from MSYS2/WinLibs) or inspect runtime errors using `mpm_win32_format_error()`.
3. Keep compiler warnings clean: the `Makefile` compiles with `-std=c11 -Wall -Wextra -Wpedantic`. Resolve warnings at the root cause instead of disabling them.

## Git Workflow

- Create feature branches from `master`/`main` (e.g., `git checkout -b feat/storage-volumes`).
- Never commit generated binaries, object files, or local logs; `.gitignore` already excludes them.
- Keep commits focused and descriptive:
  ```bash
  git status
  git add <files>
  git commit -m "Add logical volume enumeration in storage module"
  ```
- Before committing code changes, run:
  ```bash
  make clean && make debug && make release
  ```

## Adding a New Module

1. Add declarations and doc comments in `include/modules/<name>.h`.
2. Add the implementation in `src/modules/<name>.c`.
3. Register the `.c` file in `SRCS` inside the `Makefile`.
4. Add focused tests when a test harness is available.
5. Update `docs/ARCHITECTURE.md` if module boundaries change.
