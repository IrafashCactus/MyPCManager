# Development Guide

## Toolchain

Build from Ubuntu/WSL using MinGW-w64 GCC, G++, GNU Make, and binutils:

```bash
sudo apt install gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64 make binutils-mingw-w64-x86-64
x86_64-w64-mingw32-gcc --version
x86_64-w64-mingw32-g++ --version
```

The project vendors Dear ImGui v1.93.1 core and its official Win32/DX11
backends under `third_party/imgui/`; no separate ImGui download is needed.
The MinGW package also needs `windres`, used to embed the brand JPEGs and icon.
Windows Imaging Component (`windowscodecs`) decodes the embedded JPEGs.

## Build

```bash
make             # release build at build/PCManager.exe
make debug       # debug build at build/PCManager.exe
make release     # optimized release build at build/PCManager.exe
make interop-check # build C modules with a C++17 caller and link the C symbols
make unit-check   # build the focused C unit smoke executable
make test         # build the cross-compiled test suite
make clean
```

C files compile as C11 with GCC. C++ files compile as C++17 with G++. The
resulting objects are linked by G++; libgcc and libstdc++ are linked statically.
Dear ImGui and brand image decoding use the Windows system libraries D3D11,
DXGI, D3DCompiler, DWM, Windows Imaging Component, and the existing
Win32/module libraries. Header dependency files are generated
under separate `build/obj/debug` and `build/obj/release` trees.

## Run and runtime verification

On Windows, run `build\\PCManager.exe` from Explorer, Command Prompt, or
PowerShell. WSL cross-compilation creates a Windows PE executable but does not
verify window creation, rendering, resize behavior, device-driver compatibility,
live metrics, or shutdown on a real Windows desktop. Those require Windows 10/11
runtime testing.

Inspect the artifact and imports from WSL:

```bash
file build/PCManager.exe
x86_64-w64-mingw32-objdump -p build/PCManager.exe | grep 'DLL Name'
```

The expected file type is PE32+ x86-64 GUI. C++ runtime DLLs should not be
required because libgcc/libstdc++ are statically linked. Windows system DLLs,
including D3DCompiler, remain runtime requirements supplied by Windows.

## Project structure

- `src/modules/*.c`: retained C11 system APIs.
- `src/gui/imgui_host.cpp`: Win32/D3D11 host and dashboard.
- `include/gui/imgui_host.h`: minimal C-compatible entry point.
- `third_party/imgui/`: pinned upstream Dear ImGui core and official backends.
- `assets/` and `resources/app.rc`: supplied Shine Cactus artwork and embedded app icon.
- `src/app/application.c`, `src/app/window.c`: preserved legacy GUI source,
  excluded from the new executable.

Keep module headers independent from GUI types. If a future connected feature
can run for a noticeable time (folder scans or network diagnostics), run it on a
worker and marshal an owned result snapshot back to the UI thread. Never call
Dear ImGui from worker threads.
