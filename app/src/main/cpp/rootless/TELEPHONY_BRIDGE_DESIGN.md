# Telephony Bridge & Device-Spoofing Design (Rootless Guest)

## 1. Current Verified State (Implemented in this build)

### Guest -> Host Dial Request Writer (`vine_host_bridge`)
- File: `app/src/main/cpp/rootless/vine_host_bridge.c`
- CLI: `/system/bin/vine_host_bridge --dial <number|tel:uri>`
- Behavior:
  - Trims whitespace, strips optional case-insensitive `tel:` prefix.
  - Validates characters (`0-9`, `+`, `*`, `#`, `,`, `;`, `-`, `(`, `)`, space), max length 64, requires at least one dialable digit (`0-9`, `*`, `#`).
  - Atomically writes `<state_dir>/dial.req` (default `/run/user/1000/dial.req`, overridable via `VINE_STATE_DIR` for tests) using sibling temp file + `O_NOFOLLOW` + `fsync` + `rename`.
  - Matches `HostHardwareBridge.kt`'s `StateWriters.consumeRequestFile()` (atomic rename + delete) and `handleDialRequest()` (launches `Intent.ACTION_DIAL` or posts `"Tap to dial <number>"` notification).

### Host -> Guest Telephony State Mirror (`vine_host_bridge`)
- Reads `/run/user/1000/telephony.json` every 1s and mirrors:
  - `gsm.sim.state`, `gsm.operator.alpha`, `gsm.sim.operator.alpha`, `gsm.operator.numeric`, `gsm.sim.operator.numeric`, `gsm.operator.iso-country`, `gsm.sim.operator.iso-country`, `gsm.operator.isroaming`, `gsm.current.phone-type`.
- **Privacy boundary:** `HostHardwareBridge.kt` intentionally never reads or sends the host's IMEI, phone number, or subscriber ID.

### Guest-Only Deterministic Luhn-Valid IMEI Derivation (`vine_host_bridge`)
- Derives a stable 15-digit Luhn-valid IMEI from **guest** device identity only:
  - Inputs: `ro.product.manufacturer` / `brand` / `model` / `device` (fallback `ro.product.vendor.*`) + optional `ro.boot.serialno` (ignoring empty/`unknown`).
  - Hash: two independent FNV-1a 64-bit hashes -> `"35"` GSMA RBI + 6-digit deterministic TAC + 6-digit deterministic SNR + Luhn check digit.
  - Example (`oneui` profile `samsung / samsung / m3q / m3q`): `353000348851166` (verified Luhn-valid).
  - Example (`coloros` profile `oneplus / oneplus / OP594DL1 / OP594DL1`): `358994700700968` (verified Luhn-valid).
- Publishes to guest-only properties:
  - `persist.vine.imei` (canonical VineOS source of truth for the future `IRadioModem` stub / framework hook)
  - `ro.ril.oem.imei`, `ril.imei`, `ril.imei0`, `gsm.imei` (OEM/diagnostic cache names).
- CLI helpers: `--imei`, `--imei-identity <mfr> <brand> <model> <device> [serial]`, `--verify-imei <imei>`.

### Privileged Local Unix Socket IPC (`vine_dial`)
- Server: `app/src/main/cpp/rootless/vine_host_bridge.c` (integrated into the 1s daemon loop via `poll()` with `CLOCK_MONOTONIC` deadline so IPC requests complete immediately without drifting the mirror cadence).
- Init wiring: `app/src/main/cpp/rootless/rootless_prep.cpp` declares `socket vine_dial stream 0666 system system` on `service vine_host_bridge`.
- Socket discovery: reads Android `init`'s `ANDROID_SOCKET_vine_dial` fd if present, otherwise binds `VINE_DIAL_SOCKET` (for host testing / standalone runs). No socket is opened if neither is set.
- Line-oriented protocol (max 128 bytes, 2s `SO_RCVTIMEO`/`SO_SNDTIMEO`, `SIGPIPE` ignored):
  - `PING` -> `PONG`
  - `GET_IMEI` -> `<15-digit Luhn-valid guest IMEI>` (derived from guest properties only)
  - `DIAL <number|tel:uri>` -> validates via `normalize_dial_number()`, atomically writes `<state_dir>/dial.req`, replies `OK` / `ERR invalid number` / `ERR write failed`
  - Any other command -> `ERR unknown command`
- CLI client helper: `/system/bin/vine_host_bridge --dial-ipc <number|tel:uri>` (uses `VINE_DIAL_SOCKET`, defaults to `/dev/socket/vine_dial`).
- Host selftest: `app/src/main/cpp/rootless/vine_host_bridge_selftest.py` (verifies `--imei-identity`, `--verify-imei`, `--dial`, invalid-number rejection, and `vine_dial` IPC `PING`/`GET_IMEI`/`DIAL`/`--dial-ipc`).

---

## 2. Outgoing Calls from Guest Dialer -> Host OS (Designed; Requires APK)

### Why `app_process` Cannot Intercept Dialer Calls
In Android, tapping the Call button in `com.samsung.android.dialer` (or any app calling `TelecomManager.placeCall()` / `Intent.ACTION_CALL`) routes through `TelecomService` -> `PhoneAccountRegistrar` -> `CallsManager.startOutgoingCall()`.

`PhoneAccountRegistrar` requires a `PhoneAccountHandle` whose `ComponentName` belongs to an **installed APK package** verified via `PackageManager.queryIntentServices()` with `android.permission.BIND_TELECOM_CONNECTION_SERVICE`, and Telecom binds it via `ActivityManager.bindService()`. A standalone Java process run via `app_process` is NOT registered in `PackageManager` and cannot be bound as a `ConnectionService`.

### Minimal Required Guest APK (`com.hexadecinull.vineos.telephony`)
Install as `/system/priv-app/VineTelephonyBridge/VineTelephonyBridge.apk` (~15 KB, zero UI):
1. **`AndroidManifest.xml`**
   - Permissions: `android.permission.MANAGE_OWN_CALLS`, `android.permission.RECEIVE_BOOT_COMPLETED`, `android.permission.CALL_PHONE`.
   - `CallIntentActivity` (`@android:style/Theme.NoDisplay`): intent-filters for `android.intent.action.CALL` and `android.intent.action.CALL_PRIVILEGED` with `<data android:scheme="tel"/>`. Extracts `intent.data?.schemeSpecificPart`, hands off to host dial writer, calls `finish()`.
   - `HostDialConnectionService` extending `android.telecom.ConnectionService`, `android:permission="android.permission.BIND_TELECOM_CONNECTION_SERVICE"`, intent-filter `android.telecom.ConnectionService`.
   - `BootReceiver` on `ACTION_BOOT_COMPLETED` (and `LOCKED_BOOT_COMPLETED`) registering a `PhoneAccount` (`CAPABILITY_CALL_PROVIDER`, **omit** `CAPABILITY_PLACE_EMERGENCY_CALLS`).
2. **`HostDialConnectionService.onCreateOutgoingConnection()`**
   - Extract `request.address?.schemeSpecificPart`.
   - Hand off number over the implemented `/dev/socket/vine_dial` Unix socket (`DIAL <number>\n` -> `OK\n`) so the APK does not need root or write permission on `/run/user/1000/` (can also invoke `GET_IMEI\n` over the same socket).
   - Return a `Connection` immediately transitioned to `STATE_DISCONNECTED` with `DisconnectCause(DisconnectCause.OTHER, "Handed off to host dialer")` so the guest Dialer exits the calling screen cleanly instead of hanging.
3. **Default account selection**
   - During first-boot provisioning, set the default outgoing `PhoneAccount` via `telecom set-user-selected-outgoing-phone-account` (or let Telecom select the sole registered `CAPABILITY_CALL_PROVIDER` account).
4. **`com.android.phone` interaction**
   - Keep `com.android.phone` **disabled** if using only `CallIntentActivity` + `HostDialConnectionService` (verify Telecom's `CallsManager` starts cleanly without TeleService on OneUI 9.5; if Samsung Dialer explicitly queries `ITelephony`, pair with Section 4 Option A below).

### Optional Host-Side Hardening (`HostHardwareBridge.kt`)
- `handleDialRequest()` currently tries `appContext.startActivity(dialIntent)` and falls back to `postDialNotification(rawNumber, dialIntent)` on exception. On Android 10+, background activity launches (BAL) can be silently blocked without throwing; when the host app is not in the foreground, preferring `postDialNotification` (or checking foreground state) ensures the user always sees `"Tap to dial <number>"`.

---

## 3. TrickyStore vs PlayIntegrityFix / Device-Spoofing Modules

| Mechanism | What it does | Applies to anYemu telephony/IMEI? |
|---|---|---|
| **TrickyStore** | Hooks Keystore2/KeyMint (Zygisk/LSPosed) and swaps the hardware attestation certificate chain for a leaked OEM keybox per target package (`target.txt`). | **No** — Keystore/attestation only, not a property or telephony mechanism. |
| **PlayIntegrityFix / Device-Spoofing** | (a) Sets a **coherent boot-time property identity** (`ro.product.{manufacturer,brand,model,device,name}`, vendor/odm variants, `ro.build.fingerprint`, `ro.build.tags=release-keys`, `ro.build.type=user`, `ro.debuggable=0`, `ro.secure=1`, `ro.boot.verifiedbootstate=green`, `ro.boot.flash.locked=1`). (b) Uses **runtime hooks** (Java/Zygisk/HAL) for non-property APIs (`TelephonyManager.getImei()`/`getDeviceId()`, `Build.getSerial()`, `SystemProperties.get()`). | **Yes** — mirror (a) in `strategies/rom-profiles.json` + `rootless_prep.cpp` identity block, and (b) for `TelephonyManager.getImei()`. |

### Recommended Coherent Identity Props (Outside This Slice's File Ownership)
In `strategies/rom-profiles.json`, `oneui.identity` currently defines `manufacturer`, `brand`, `model`, `device`, and 3 `props` (`ro.apex.updatable`, `dalvik.vm.heapsize`, `ro.casefolding.adjusted`). To match PlayIntegrityFix-style coherence, the owner of `strategies/rom-profiles.json` / `rootless_prep.cpp` identity block should emit:
- `ro.product.{manufacturer,brand,model,device,name}` and `ro.product.{system,vendor,odm,product}.{manufacturer,brand,model,device,name}`
- `ro.build.fingerprint` (and `ro.{vendor,odm,product,system}.build.fingerprint`)
- `ro.build.tags=release-keys`
- `ro.build.type=user`
- `ro.debuggable=0`
- `ro.secure=1`
- `ro.boot.verifiedbootstate=green`
- `ro.boot.flash.locked=1`

---

## 4. Wiring `persist.vine.imei` into `TelephonyManager.getImei()` (Designed)

### Where Android Reads IMEI
```
App -> TelephonyManager.getImei(slotIndex) / getDeviceId(slotIndex)
    -> ITelephony Binder service ("phone" / com.android.phone PhoneInterfaceManager)
    -> GsmCdmaPhone.getImei()
    -> RIL / android.hardware.radio.modem.IRadioModem/slot1 -> getImei()
```
AOSP `TelephonyManager.getImei()` does **not** read any system property. While `com.android.phone` is disabled, `ServiceManager.getService("phone")` returns `null` and `getImei()` returns `null`.

### Ranked Hook Options Under `tawcroot`

1. **Option A — Re-enable `com.android.phone` + Minimal AIDL `IRadioModem` Stub (Recommended, Version-Stable)**
   - Add a tiny native AIDL binary (same pattern as `vine_power_hal` / `vine_apex_service` / `vine_allocator_hal` in `app/src/main/cpp/`) registering `android.hardware.radio.modem.IRadioModem/slot1` (and matching minimal `IRadioSim`/`IRadioVoice`/`IRadioNetwork` stubs returning no-modem/idle defaults).
   - `IRadioModem.getImei()` reads `persist.vine.imei` (already populated by `vine_host_bridge`) and responds via `IRadioModemResponse.getImeiResponse()`.
   - Pros: `com.android.phone` runs unmodified stock code; AIDL HAL interface is versioned and far more stable across Android 14–17 than `ITelephony.aidl` (~200 methods whose transaction codes shift every release).
   - Trade-off: Higher bring-up surface (must satisfy `com.android.phone` init/VINTF expectations and avoid ANR/crash loops).

2. **Option B — Bytecode Patch in Guest `framework.jar` (`TelephonyManager.getImei` / `getDeviceId`)**
   - Patch `android.telephony.TelephonyManager.getImei(int)` and `getDeviceId(int)` (via `dex2oat`/smali during `rootless_prep` or a patch pack) to return `SystemProperties.get("persist.vine.imei", "")` when non-empty, falling back to `ITelephony` otherwise.
   - Pros: Zero extra daemons, works even with `com.android.phone` disabled, handles `*#06#` / Settings -> About Phone / apps calling `TelephonyManager.getImei()`.
   - Trade-off: Must resign/invalidate boot classpath dex checksums (`boot-framework.vdex`/`art`), ROM-version-specific.

3. **Option C — Native `ITelephony` Binder Stub (`"phone"` service)**
   - **Not recommended:** `ITelephony.aidl` has 200+ methods whose transaction codes change between Android releases (and Samsung adds OEM methods). Brittle across OneUI/ColorOS/NothingOS GSIs.

### Summary
- **Implemented & Host-Verified:**
  - `vine_host_bridge`: guest-only Luhn-valid IMEI derivation (`persist.vine.imei` + OEM cache props), atomic `dial.req` writer (`--dial`), `vine_dial` Unix domain socket IPC server (`PING`, `GET_IMEI`, `DIAL <number>`), and `--dial-ipc` client helper.
  - `rootless_prep.cpp`: declares `socket vine_dial stream 0666 system system` on `service vine_host_bridge`.
  - `vine_host_bridge_selftest.py`: compiled with `clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined` and passed all assertions on host.
- **Not Verified in This Pass (No `adb` / Android SDK / NDK / Live Device Available):**
  - Live guest logs for `com.samsung.android.dialer` `ACTION_CALL` / `TelecomManager.placeCall()` handling, actual `TelephonyManager.getImei()` / `getDeviceId()` return values, and `com.android.phone` state.
  - Android NDK cross-compile of `vine_host_bridge` and `rootless_prep.cpp` C++ build.
- **Designed (Next Slice Requiring Android SDK/NDK + Live Guest):**
  - Minimal `com.hexadecinull.vineos.telephony` APK (`CallIntentActivity` + `HostDialConnectionService` + `BootReceiver`) connecting to `/dev/socket/vine_dial`.
  - Option A (`IRadioModem` AIDL stub + re-enable `com.android.phone`) or Option B (`framework.jar` bytecode patch) to feed `persist.vine.imei` into `TelephonyManager.getImei()` / Settings -> About Phone.
  - Coherent identity/fingerprint/verified-boot props in `strategies/rom-profiles.json` + `rootless_prep.cpp`.
