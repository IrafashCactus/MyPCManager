# Windows release validation

## Release artifact

The release artifact is `build/PCManager.exe`. A clean Linux/WSL cross-build
produced a valid PE32+ Windows GUI executable for x86-64. The portable test
release version is `0.1.0`; Windows file properties include a matching
`VERSIONINFO` resource.

It imports Windows system DLLs only, including:

- `ADVAPI32.dll`
- `D3DCOMPILER_47.dll`
- `D3D11.dll`
- `DNSAPI.dll`
- `GDI32.dll`
- `IPHLPAPI.DLL`
- `KERNEL32.dll`
- `SETUPAPI.dll`
- `SHELL32.dll`
- `USER32.dll`
- `WS2_32.dll`
- `DWMAPI.dll`
- `OLE32.dll`

The executable embeds the ICO and three JPEG brand assets through
`resources/app.rc`. It does not require files from `assets/` after linking.
MinGW C/C++ runtimes are statically linked; no development-only DLL or
MinGW runtime DLL is intended.

The application uses Direct3D 11, DXGI, D3DCompiler, Windows Common Controls,
Windows Imaging Component, IP Helper, DNS API, Setup API, PSAPI, and standard
Win32 libraries. Windows 10/11 supplies these runtime components or reported
missing dependencies must be investigated before release.

## Launch procedure

The runnable release executable is exactly:

```text
build/PCManager.exe
```

Do not use a source file or a development object as the launch target.

1. On Windows 10/11 x64, copy `build/PCManager.exe` to the Windows system and
   double-click it.
2. In Windows Command Prompt or PowerShell, run:

   ```powershell
   .\build\PCManager.exe
   ```

3. From Ubuntu/WSL with Windows interoperability enabled, launch the same
   cross-built executable from the repository root:

   ```bash
   ./build/PCManager.exe
   ```

   WSL starts the Windows GUI executable, but Linux/WSL itself cannot substitute
   for Windows desktop, Direct3D, battery, power, DNS, and filesystem runtime
   validation.

4. Confirm no console window appears and no administrator prompt appears at
   startup.
5. Use the sidebar to navigate. Test no-administrator read-only and diagnostic
   operations first.
6. Use [docs/WINDOWS_TEST_CHECKLIST.md](WINDOWS_TEST_CHECKLIST.md) for complete
   manual release validation.

Do not move the executable to an administrator-only folder as a startup test.
Power and network-changing operations may require separate authorization.

## Legacy code decision

`src/app/application.c` and `src/app/window.c`, plus the legacy headers in
`include/app/`, are obsolete for the current executable. The executable is built
from `src/main.c` and `src/gui/imgui_host.cpp`; neither legacy source file is
listed in `C_SRCS`.

Retain both files temporarily as archival reference and document their excluded
status. Before removal, confirm no external build scripts or downstream
consumers compile them. Safe removal then requires:

- Delete `src/app/application.c`
- Delete `src/app/window.c`
- Delete or retain `include/app/application.h` and `include/app/window.h`
  according to downstream API consumers
- Remove stale legacy references from documentation

Do not remove them without repository-wide build-script verification.

## Performance measurement preparation

Measure only on the Windows test environment and record the exact machine,
Windows build, graphics adapter, CPU, memory, and power state.

- **Idle CPU:** use Process Explorer or Task Manager for a 5-minute idle sample,
  report percentage and process CPU time; or use Windows Performance Recorder
  and WPA for higher-resolution sampling.
- **Working set:** record Private Working Set and Commit Size in Task Manager,
  Process Explorer, or PowerShell `Get-Process PCManager`, after startup and
  after a 5-minute idle period.
- **Startup time:** instrument the host or use a UI automation event to measure
  process creation until the main window becomes visible and first frame
  completes. Do not report elapsed process launch time as UI-ready time.
- **UI responsiveness:** use Windows Performance Analyzer or UI automation
  to measure navigation, table/scroll, and worker-result latency. For a simple
  local baseline, use the UI Automation `GetCurrentPropertyValue` or
  stopwatch test for sidebar navigation and refresh actions.
- **Worker behavior:** use Task Manager or Resource Monitor to confirm CPU,
  disk, network, and memory activity only during the corresponding operation.
- **Idle polling:** confirm no non-monitoring network, disk, or power action
  occurs outside its refresh/refresh-button interval.
