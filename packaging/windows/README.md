# Windows installer

The first portable beta installer packages `build/PCManager.exe` only.
Application assets are embedded in the executable, so no `assets/`, `build/obj/`,
source, test, or WSL files belong in the installation directory.

## Requirements

- Windows 10/11 x64 for runtime testing.
- Inno Setup 6 for installer compilation.
- The Release executable built by `make release`.

Inno Setup and MinGW-w64 are build tools only. They are not packaged or
required when running the installed application.

## Build on Windows

From an MSYS2 or Windows shell:

```powershell
make release
powershell -ExecutionPolicy Bypass -File .\scripts\build_installer.ps1
```

The script verifies `build/PCManager.exe`, locates Inno Setup, compiles
`packaging/windows/installer.iss`, and writes:

```text
dist/ShineCactus-PCManager-Setup-1.0.0-beta.1.exe
dist/ShineCactus-PCManager-Setup-1.0.0-beta.1.exe.sha256
```

## Installation behavior

- Per-user installation by default.
- Default directory:
  `{localappdata}\Programs\Shine Cactus\PC Manager`.
- Optional user-selected directory.
- Start Menu and optional desktop shortcuts.
- Standard per-user uninstaller.
- No service, startup task, environment variable, file association, or automatic
  update registration.

The stable Inno Setup AppId preserves one application identity across upgrades.
The installer does not silently terminate a running application. A locked
`PCManager.exe` must be closed or the upgrade retried safely.

## Uninstall and user data

Uninstallation removes application files and installer-created shortcuts.
The application stores activity logs under:

```text
%LOCALAPPDATA%\MyPCManager
```

That directory is outside the installation directory and is intentionally not
removed by the installer.

## Trust and signing

The beta installer is unsigned unless a valid code-signing certificate is
explicitly supplied to the build process. Unsigned builds may trigger Microsoft
Defender or SmartScreen warnings. This packaging does not disable those controls.
