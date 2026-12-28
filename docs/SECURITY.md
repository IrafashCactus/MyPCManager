# Security & Safety Policy

My PC Manager performs maintenance operations that can affect system availability, files, and configuration. Security and user safety take priority over convenience.

## 1. Least Privilege & Elevation Policy

- **Default non-admin execution:** The application is designed to launch and perform read-only inspection (storage, CPU/RAM monitoring, battery status, startup listing, and temp-file preview) without administrator privileges.
- **Maintenance inspection:** Process listing, startup inspection, and Windows Update service queries are read-only. The app does not terminate processes, change startup settings, or modify services or updates.
- **No blanket UAC manifest:** Do not require `requireAdministrator` for the main executable.
- **Targeted elevation only:** When a specific future operation genuinely requires administrator rights (for example, certain system-wide maintenance or network changes), request elevation strictly for that action and clearly inform the user beforehand.
- **Graceful denial handling:** If elevation is declined or unavailable, return `MPM_ERR_ACCESS_DENIED` and leave system state unchanged.

## 2. Safe File Cleanup Principles

- **Preview before delete:** `mpm_cleaner_scan()` runs read-only and builds a candidate plan and estimates before deletion.
- **Explicit confirmation gate:** The UI requires confirmation and `mpm_cleaner_execute_plan()` requires `user_confirmed` before deleting previewed candidates. The convenience `mpm_cleaner_execute()` API remains a guarded legacy entry point.
- **Allow-list only:** Only clean explicitly defined, runtime-resolved temporary locations (e.g., `GetTempPathW`). Never recursively delete broad user folders (`Documents`, `Desktop`, `Downloads`), system directories, or unknown paths.
- **Reparse point protection:** Skip symlinks, junctions, and directory reparse points during traversal to prevent escaping the intended directory.
- **No hardcoded paths:** Never assume `C:\` or fixed user profile paths.
- **Respect locked files:** Files currently in use must be skipped cleanly without forcing termination or corrupting active applications.

## 3. User Confirmation Requirements

The following actions must always require explicit, informed user confirmation in the UI before executing:

- Deleting temporary or cache files.
- Scheduling a shutdown or restart (with a visible countdown and working cancel action).
- Changing DNS or network adapter configuration.
- Modifying startup applications or Windows maintenance settings.

## 4. Network Configuration Safeguards

- Diagnostics (`mpm_network_run_diagnostics()`) must be strictly read-only.
- Any future DNS modification feature must:
  - Display the current configuration before applying changes.
  - Provide a straightforward rollback/restore-to-DHCP option.
  - Avoid silently sending telemetry or contacting external servers without user consent.
- Never shell out to `cmd.exe`, PowerShell, or external scripts with unescaped user input.

## 5. Logging and Privacy Considerations

- **Local only:** Logs are written under `%LOCALAPPDATA%\MyPCManager` resolved at runtime.
- **Minimal data:** Record timestamps, severity levels, module names, operation outcomes, and aggregate totals (e.g., file count and bytes removed).
- **No sensitive content:** Never log passwords, tokens, network payloads, clipboard contents, or full lists of personal filenames when summaries suffice.
- **Bounded size:** Implement log rotation or maximum file size limits so logging cannot fill the user's disk.
- **No hidden tracking:** My PC Manager does not collect analytics or transmit user data anywhere.
