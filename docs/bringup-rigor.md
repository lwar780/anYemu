# Bring-Up Rigor

Standardized verification and hygiene rules for rootless OEM GSI bring-up (OneUI, ColorOS, NothingOS, etc.).
Use `tools/probe.sh` as the single bounded diagnostic command instead of ad-hoc `adb` greps:

```sh
ADB=/path/to/adb tools/probe.sh [DEVICE_SERIAL] [INSTANCE_ID]
```

## 1. Per-ROM Definition of Done

A ROM profile is **not** considered booted until all five stages pass in order on a clean instance prepared by `rootless_prep.cpp`:

1. **`boot`**: `init`, `zygote`, `surfaceflinger`, and `system_server` start and stay alive (`init.svc.surfaceflinger=running`, `init.svc.zygote=running`).
2. **`boot_completed`**: `getprop sys.boot_completed` equals `1` and `service.bootanim.exit` equals `1`.
3. **`launcher/SetupWizard focused`**: `dumpsys window` reports a valid `mCurrentFocus` on either the OEM Launcher or SetupWizard (not `Application Not Responding`, fallback blank window, or crash dialog).
4. **`no new system_server crashes for 5 min`**: No new `system_server` dropbox crash entries or tombstones under `rootless/data/system/dropbox` and `rootless/data/tombstones` for 5 consecutive minutes after `boot_completed`.
5. **`bridge smoke`**: Guest-to-host bridge properties respond with sane values:
   - `getprop | grep '^\[gsm\.'` (non-empty telephony/bridge properties)
   - `dumpsys battery` (or `getprop` battery bridge keys) responds without hanging

## 2. Rule: No Permanent Manual Rootfs Edits

Every manual edit made inside a device instance's `rootless/` tree during debugging **must**:

1. Be folded into `app/src/main/cpp/rootless/rootless_prep.cpp` (or the corresponding profile in `strategies/rom-profiles.json`).
2. Be **removed / reverted on device** (or verified by recreating the instance from scratch) so the repo reproduces the exact working state.

### Fold-In Checklist

| ROM | Manual rootfs / DB edits folded into `rootless_prep.cpp` or profile? | Re-verified on clean instance? | Leftover device-only edits removed? |
| --- | --- | --- | --- |
| `oneui` | [ ] | [ ] | [ ] |
| `coloros` | [ ] | [ ] | [ ] |
| `nothing` | [ ] | [ ] | [ ] |

## 3. `disable_packages` Policy & Known-Broken Table

Every entry added to `disable_packages` in `strategies/rom-profiles.json` **must** carry:

- **Reason**: concrete failure signature (crash message, exception, or deadlock).
- **Date**: ISO date (`YYYY-MM-DD`) when the entry was added or last verified.

Packages disabled due to platform/emulator limitations must be tracked in the table below.

### Known Broken Packages

| ROM | Package | Reason | Date |
| --- | --- | --- | --- |
| `oneui` | `com.google.android.gms` | GMS crashes with `No apex package name found` from flattened APEX. | 2026-12-24 |
| `oneui` | `com.android.bluetooth` | Crashed with `Could not open Gatt server` after timerfd fix. | 2026-12-24 |
| `oneui` | `com.samsung.android.svcagent` | Crashes with `StringIndexOutOfBoundsException`. | 2026-12-24 |
| `coloros` | `com.google.android.gms` | Tracked in ColorOS profile `disable_packages` (see `continue.md`). | 2026-12-24 |
