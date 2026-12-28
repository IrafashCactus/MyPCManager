# First genuine Windows runtime validation

Use this guide to separate a real Windows result from cross-compilation or CI
syntax. Do not mark a result verified until the actual behavior is observed.

## Trigger GitHub Actions

1. Push the `windows.yml` workflow or open a pull request that includes it.
2. Open the repository's **Actions** page.
3. Select **Windows build and test**.
4. Use **Run workflow** for a manual run, or inspect the next push/PR run.

Verify each workflow run:

- Debug build completes.
- Release build completes.
- Interoperability smoke test builds and executes.
- Unit smoke test builds and executes.
- PE signature, x64 architecture, PE32+ format, and GUI subsystem are validated.
- Release executable starts and closes successfully.
- The `shine-cactus-windows-release` artifact uploads.

No local cross-build or workflow syntax review proves the workflow passed.

## Host preparation

Use Windows 10 and Windows 11 hosts or VMs with:

- 64-bit Windows.
- Direct3D 11-capable graphics.
- A standard non-administrator test account.
- A separate administrator account for privilege comparisons.
- Network access.
- VM snapshots enabled before destructive tests.

Copy only `build/PCManager.exe`. Do not copy loose assets. Startup should not
show a console or request administrator elevation.

## Runtime checklist

### Window and renderer

- Window opens at the default 1400x900 size.
- Native icon, logo, wordmark, and sidebar render.
- Direct3D 11 initialization succeeds.
- Resizing, maximizing, minimizing, and restoring work.
- Normal close terminates the process.
- Closing during a worker operation does not hang or crash.

### Nine dashboard pages

Verify navigation and real page behavior for:

- Overview
- System Monitor
- Storage Scanner
- Power Management
- Safe Cleaner
- Network Tools
- Battery
- Windows Maintenance
- Settings

Check unavailable states, stale state, and error text for every page.

### Windows behavior

- CPU and memory approximate Task Manager.
- System-drive capacity approximates File Explorer.
- Logical volumes and labels match Windows.
- Battery/AC state and charge match Windows or OEM reporting.
- Process and startup lists agree with Windows tools.
- Update service status matches Services.msc.
- Network adapter and DNS values match Windows network settings.

### Storage and cleaner

- Start a small read-only folder scan.
- Confirm progress and cancellation.
- Confirm reparse points and symlinks are skipped.
- In a VM, create disposable TEMP files.
- Confirm preview makes no changes.
- Cancel confirmation and verify no deletion.
- Confirm cleanup and compare the report with actual changes.
- Test locked files and cleanup cancellation.
- Confirm personal folders never appear.

### Power and network

In a VM only:

- Schedule shutdown and restart with short delays.
- Cancel confirmations and scheduled actions.
- Test standard and insufficient-privilege behavior.
- Test DNS resolution and unreachable targets.
- Cancel DNS flushing and verify no cache change.
- Confirm DNS flushing only with authorization and a restorable VM.
- Verify no adapter or DNS configuration is changed by the app.

### Error handling and shutdown

- Close while idle and during each worker-backed operation.
- Test missing/denied folders and locked files.
- Test disconnected network and invalid input.
- Test logger initialization failure.
- Capture screenshots and exact Windows errors.

## Performance measurements

Do not invent or report values without Windows output.

- **Idle CPU:** 5-minute Task Manager or Process Explorer sample.
- **Working set:** Private Working Set and Commit Size at startup and after
  five minutes idle.
- **Startup time:** process creation until window visibility and first frame.
- **UI responsiveness:** measure sidebar navigation and refresh latency.
- **Worker behavior:** measure CPU/disk/network/memory during storage, cleaner,
  network, and maintenance operations.

Use [docs/WINDOWS_TEST_REPORT_TEMPLATE.md](WINDOWS_TEST_REPORT_TEMPLATE.md).
