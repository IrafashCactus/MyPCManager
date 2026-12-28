# Final release readiness audit

Audit date: 2026-12-28

## A. Audit summary

The repository has a cohesive C11/C++17 architecture and no new feature work was
added. The executable build system, all nine dashboard pages, worker ownership,
cleaner confirmation gates, and native-module boundaries are materially
present.

Repository builds passed after the fixes in this audit. Real Windows, GitHub
Actions, hardware, destructive-operation, and performance results remain
separate evidence and must not be inferred from Linux cross-compilation.

## B. Defects discovered

### Medium: Cleaner worker did not initialize COM for Recycle Bin APIs

- Location: `src/modules/cleaner.c`
- Root cause: Recycle Bin shell APIs were called from a C++ worker thread after
  COM had been initialized only for the UI thread.
- Resolution: Initialize an apartment on the cleaner worker only for Recycle Bin
  preview/empty operations and balance it with `CoUninitialize()`.
- Status: Fixed and cross-compiled.

### Medium: Unit test target omitted storage formatting implementation

- Location: `Makefile`
- Root cause: The expanded unit smoke test linked `storage.h` declarations
  without linking `storage.c`.
- Resolution: Added `src/modules/storage.c` to `UNIT_C_SRCS`.
- Status: Fixed.

### Low: Failed swap-chain resize could leave no recreated render target

- Location: `src/gui/imgui_host.cpp`, `WM_SIZE`
- Root cause: The render target was released before `ResizeBuffers()`; on resize
  failure, no target recreation fallback remained.
- Resolution: Attempt render-target recreation even after resize failure.
- Status: Fixed; real rendering behavior remains Windows-verified only.

### Low: Unit tests did not cover storage formatting

- Location: `tests/unit/power_cleaner_smoke.c`
- Root cause: Existing focused smoke test covered power and cleaner only.
- Resolution: Added 0-byte and 1024-byte formatting checks.
- Status: Added and cross-compiled.

## C. Changes made

- `src/modules/cleaner.c`
  - Added COM initialization and cleanup around Recycle Bin shell calls.
- `src/gui/imgui_host.cpp`
  - Added render-target recreation fallback after DXGI resize failure.
- `Makefile`
  - Added `storage.c` to the unit test executable.
- `tests/unit/power_cleaner_smoke.c`
  - Added cleaner plan cleanup and storage size-format checks.
- `docs/FINAL_RELEASE_AUDIT.md`
  - Added this audit record.

No dashboard redesign or new product feature was introduced.

## D. Tests executed

Actual local results:

- Clean Debug build: passed.
- Clean Release build: passed.
- C/C++ interoperability smoke build: passed.
- Unit smoke executable build: passed after adding `storage.c`.
- Unit and interoperability PE execution: not executed on this Linux host.
- PE64/GUI executable inspection: passed.
- SHA-256 release artifact inspection: passed.
- GitHub Actions run: not executed by this audit environment.
- Windows 10/11 UI/API runtime tests: not executed by this audit environment.
- Cleaner deletion and power operations: not executed.

The unit test now covers:

- Positive and invalid delay parsing.
- Cleaner no-confirmation rejection.
- Empty cleanup plan release.
- 0 B and 1.00 KB formatting.

## E. Performance

No Windows performance measurements were invented or claimed. The fixed
monitoring cadence remains one second by default, with battery sampling at 15
seconds and 60-entry bounded history arrays.

Use exact Windows measurements from
`docs/WINDOWS_RUNTIME_VALIDATION.md` and
`docs/WINDOWS_TEST_REPORT_TEMPLATE.md` for:

- Idle CPU.
- Private working set and commit size.
- Startup to first frame.
- UI navigation latency.
- Storage/cleaner worker resource usage.
- Memory growth after repeated scans/open-close cycles.

## F. Security and safety

- Cleaner preview is read-only and uses a confirmation gate before execution.
- The cleaner allow-list covers current-user TEMP, Windows TEMP, and Recycle
  Bin only.
- Personal directories are not cleaner targets.
- Previewed files and directories are revalidated for type, size, timestamp,
  reparse point, system attribute, and strictly nested root path.
- Directory deletion uses `RemoveDirectoryW`, so recursive directory deletion
  is not performed.
- Partial cleanup failures are represented by skipped/failed report counters.
- Shutdown/restart calls require UI confirmation and never force application
  termination.
- Power and privilege failures use explicit status and Win32 error reporting.
- DNS flushing requires UI confirmation and only flushes the local resolver
  cache.
- Maintenance APIs enumerate processes, startup entries, and service states
  only; they do not terminate processes or modify services/startup settings.

Final destructive tests remain required in an isolated restorable VM.

## G. Outstanding issues

- Real Windows 10/11 startup, rendering, and shutdown remain unverified locally.
- GitHub Actions execution and artifact download are unverified.
- Real battery and capacity reporting depend on Windows/device firmware.
- Real power and cleaner operations require VM validation.
- Network, DNS, service, and permission denial behavior need Windows validation.
- Network/maintenance worker calls have bounded native operations but no module
  cancellation callback.
- Legacy `src/app/application.c` and `src/app/window.c` remain excluded and
  archived; deletion is optional and requires repository-wide confirmation.

## H. Release recommendation

**READY WITH DOCUMENTED LIMITATIONS**

The cross-platform build and repository audit are sufficient for an initial
Windows test artifact, but not enough for a public release claim. Destructive
VM testing, Windows runtime validation, and actual GitHub Actions evidence
remain prerequisites for public-release readiness.
