# Feature integration checklist

| Area | Current integration state | Remaining work |
| --- | --- | --- |
| System monitoring | Connected on Overview and System Monitor; 1-second CPU/memory history, disk snapshot | CPU model/name not exposed by module |
| Storage | Volume list/refresh connected | Background folder selection, progress, cancel, largest-file results |
| Power | Module API exists, dashboard page pending | Confirmation, schedules, countdown, cancellation UI |
| Safe Cleaner | Module API exists, dashboard page pending | Background preview/execute workflow and explicit confirmation |
| Network | Module API exists, dashboard page pending | Adapter list, async tests/diagnostics, confirmed DNS flush |
| Battery | Charge/power/capacity shown on Overview; sampled every 15 seconds | Dedicated page |
| Windows Maintenance | Module API exists, dashboard page pending | Read-only process/startup/update views and refresh controls |
| Logging | Logger API exists; dashboard integration pending | Initialize, operation summaries, lifecycle, thread-safe writes |

## Safety and concurrency notes

- Storage and cleaner scan/execute calls must run off the UI thread.
- Power requests and DNS flush must show confirmation dialogs before module calls.
- Cleaner preview plans are owned by the app state and released only with
  `mpm_cleaner_plan_free()`.
- Process/startup inspection is read-only; unavailable fields remain labelled
  unavailable/unknown.
- Cross compilation can verify the Windows binary and symbols, but not actual
  runtime dialogs, filesystem cancellation, networking, or power behavior.
