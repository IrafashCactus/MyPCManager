# Feature integration checklist

| Area | Current integration state | Remaining work |
| --- | --- | --- |
| System monitoring | Connected on Overview and System Monitor; 1-second CPU/memory history, disk snapshot | CPU model/name not exposed by module |
| Storage | Volume list/refresh and worker-backed folder scan connected | Real Windows runtime verification |
| Power | Integrated | Native confirmation, schedules, countdown, cancellation UI |
| Safe Cleaner | Integrated | Background preview/execute workflow and explicit confirmation |
| Network | Integrated | Adapter list, async tests/diagnostics, confirmed DNS flush |
| Battery | Charge/power/capacity shown on Overview and dedicated page; sampled every 15 seconds | Real device health reporting may vary |
| Windows Maintenance | Integrated | Read-only process/startup/update views and refresh controls |
| Logging | Integrated | Initialize, operation summaries, lifecycle, synchronized writes |

## Safety and concurrency notes

- Storage and cleaner scan/execute calls must run off the UI thread.
- Power requests and DNS flush must show confirmation dialogs before module calls.
- Cleaner preview plans are owned by the app state and released only with
  `mpm_cleaner_plan_free()`.
- Process/startup inspection is read-only; unavailable fields remain labelled
  unavailable/unknown.
- Cross compilation can verify the Windows binary and symbols, but not actual
  runtime dialogs, filesystem cancellation, networking, or power behavior.
