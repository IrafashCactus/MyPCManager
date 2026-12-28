# Windows release testing checklist

Use a disposable Windows 10/11 VM or test PC. Keep system-changing steps in the
VM, never on a user's primary machine. Real results are not inferred from a
cross-compiled or CI build.

## 1. Launch and startup

- Copy only `build/PCManager.exe`; do not copy source or development files.
- Launch by double-clicking the executable.
- Confirm the Shine Cactus branding, native icon, and 1400x900 default window
  appear without a development console.
- Confirm startup succeeds with no administrator elevation prompt.
- Resize, minimize, restore, and close the window.
- Confirm no process remains after close and no crash dialog appears.
- Inspect `%LOCALAPPDATA%\MyPCManager\activity.log` after a logger operation.

## 2. Navigation

For each sidebar item, confirm it opens correctly:

- Overview
- System Monitor
- Storage Scanner
- Power Management
- Safe Cleaner
- Network Tools
- Battery
- Windows Maintenance
- Settings

Confirm window resizing does not overlap controls or truncate tables.

## 3. Overview and System Monitor

- Compare CPU and memory usage with Task Manager.
- Confirm 1-second refresh occurs after startup.
- Confirm 60-sample history fills and remains bounded.
- Confirm system drive capacity matches File Explorer.
- Change the Settings refresh interval and confirm it affects monitoring.
- Verify unavailable or no-battery states are clearly labelled.

## 4. Storage Scanner

- Refresh logical volumes and compare labels/capacity with Windows.
- Choose a small disposable folder.
- Start a scan and confirm progress and result totals.
- Start another scan and confirm cancellation stops promptly.
- Confirm the scanner never modifies files or follows junction/reparse points.

## 5. Safe Cleaner

- Select only a disposable test TEMP location or category.
- Start preview and inspect candidates.
- Cancel preview if supported, then retry.
- Confirm no delete occurs before explicit confirmation.
- Cancel the confirmation dialog and verify no deletion.
- Confirm and run cleanup in the VM.
- Verify report counts, locked-file skips, and Recycle Bin behavior.
- Confirm personal folders never appear in candidates.

## 6. Power Management

- In an isolated VM, enter a short delay and confirm a shutdown/restart prompt.
- Cancel the confirmation dialog and verify Windows is unchanged.
- Schedule shutdown and verify the countdown.
- Cancel the scheduled action and verify it stops.
- Repeat for restart only in the VM.
- Avoid immediate shutdown/restart unless the VM is disposable.

## 7. Network Tools

- Refresh adapters and compare key fields with Windows network settings.
- Test connectivity against a reachable and unreachable target.
- Resolve a valid and invalid hostname.
- Trigger the DNS flush confirmation, then cancel and verify no change.
- Confirm DNS flush only in the VM or with authorization.
- Confirm no DNS configuration or adapter settings are changed.

## 8. Battery

- Test on an AC-only device and a battery device.
- Confirm charge, AC, charging, and no-battery states are correct.
- Compare capacity health with firmware or OEM utility when reported.
- Note that devices may correctly report unavailable capacity fields.

## 9. Windows Maintenance

- Refresh process, startup, and Windows Update service lists.
- Confirm process and startup results are read-only.
- Confirm no process termination, startup modification, or update action occurs.
- Compare startup entries and service states with Windows tools.
- Confirm Windows Update status is described as service state, not compliance.

## 10. Shutdown

- Close while idle and while storage/cleaner workers are active.
- Confirm close waits for or cancels workers without crash or hang.
- Repeat after network and maintenance refreshes.
- Confirm all no-longer-used handles and COM/D3D resources are released.

## 11. Failure cases

- Deny elevation or run with standard privileges.
- Remove an ordinary network connection.
- Use an empty or access-denied folder.
- Use a locked/temporarily unavailable file.
- Repeat startup with a missing Segoe UI font or unavailable D3DCompiler.
- Capture screenshots and exact Windows error text for failures.
