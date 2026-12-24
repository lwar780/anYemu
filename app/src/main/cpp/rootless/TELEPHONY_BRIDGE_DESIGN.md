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

## 2. Outgoing Calls from Guest Dialer -> Host OS (Alternative Design; Requires APK)

The radio HAL in section 5 covers this path without an APK, but only while the host has a READY, registered SIM. The APK below remains the option for hosts without one, or if a ROM's `com.android.phone` cannot be made to run.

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

## 4. Wiring `persist.vine.imei` into `TelephonyManager.getImei()` (Option A Built, Not Yet Installed: See Section 5)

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
  - Section 5 prep wiring for the radio HAL (Option A), or Option B (`framework.jar` bytecode patch), to feed `persist.vine.imei` into `TelephonyManager.getImei()` / Settings -> About Phone.
  - Coherent identity/fingerprint/verified-boot props in `strategies/rom-profiles.json` + `rootless_prep.cpp`.

---

## 5. Radio HAL (`radio_hal/`, Option A)

`libvine_radio_hal.so` (guest: `vendor.vine.radio-service`) serves the AIDL radio HALs that stock `com.android.phone` binds. It is built and packaged; nothing installs or starts it yet.

### Interfaces

All version 5, frozen, from `hardware/interfaces/radio/aidl/aidl_api` at `android-17.0.0_r1`. `compatibility_matrix.202604.xml` accepts 3-5. `RIL.getServiceHalVersion()` knows version 5 on Android 16 and 17, but not on 15.

| Service | Needed for |
|---|---|
| `android.hardware.radio.modem.IRadioModem/slot1` | IMEI, radio power |
| `android.hardware.radio.voice.IRadioVoice/slot1` | `dial()` |
| `android.hardware.radio.network.IRadioNetwork/slot1` | Voice registration: a call fails as `OUT_OF_SERVICE` before `dial()` without it |
| `android.hardware.radio.sim.IRadioSim/slot1` | A subscription: Telecom does not offer the SIM-less `EMERGENCY_CALLS_ONLY` account for normal calls |
| `android.hardware.radio.config.IRadioConfig/default` | Slot and modem count |
| `android.hardware.radio.data.IRadioData/slot1`, `android.hardware.radio.messaging.IRadioMessaging/slot1` | Not needed for either goal. Undeclared, `RIL.java` falls back to looking up HIDL `IRadio` for them |

IMEI alone needs only modem and config. `IRadioIms`, `IImsMedia` and `ISap` are not served.

### Behavior

- **IMEI:** `getImei()` returns `persist.vine.imei` as PRIMARY. `getDeviceIdentity()` returns it with an empty ESN and MEID. If the property appears late, `onImeiMappingChanged` delivers it.
- **Dial:** `dial()` and `emergencyDial()` write `dial.req` and answer `CANCELLED`. `GsmCdmaCallTracker` then polls `getCurrentCalls()`, gets an empty list, drops its pending call, and reads `NORMAL` from `getLastCallFailCause()`. If the write fails the answers are `INTERNAL_ERR` and `ERROR_UNSPECIFIED`.
- **Emergency numbers are not connected.** The host only opens its dialer or posts a notification, and the user has to place the call there.
- **SIM:** follows `telephony.json`. READY becomes a USIM with a derived ICCID and IMSI (guest IMEI + host operator; the host's own are never known). PIN, PUK and network locks appear as not ready, because the guest could never unlock them. The SIM is absent until the IMEI is known.
- **Network:** voice registration follows the host operator and roaming state. Data is never registered, so the guest never tries a cellular data call. Signal strength is unknown, since the host does not send it.
- **Everything else** answers `REQUEST_NOT_SUPPORTED`, including SMS and USSD. `regen.py` generates one such reply per request and fails if any request has no matching response.
- The HAL reads `telephony.json` itself, not the `gsm.*` properties: once the phone process runs, it writes those from what this HAL reports.

### Prep changes needed (`rootless_prep.cpp` and profiles, not done here)

Gate all of it on a flag such as `<instance>/debug/experimental_radio` until it has booted on each ROM.

1. Copy `libvine_radio_hal.so` to `/vendor/bin/hw/vendor.vine.radio-service`, mode 0755.
2. `/vendor/etc/init/vendor.vine.radio-service.rc` (root, like `vine_host_bridge`, which already writes the same directory):
   ```
   service vendor.vine.radio-service /vendor/bin/hw/vendor.vine.radio-service
       class hal
       user root
       group root system radio
       task_profiles ServiceCapacityLow
   ```
3. `/vendor/etc/vintf/manifest/anyemu_radio.xml`. Without it `servicemanager` refuses the services, and the HAL retries every 30 s:
   ```xml
   <manifest version="1.0" type="device">
       <hal format="aidl">
           <name>android.hardware.radio.config</name>
           <version>5</version>
           <fqname>IRadioConfig/default</fqname>
       </hal>
       <hal format="aidl">
           <name>android.hardware.radio.data</name>
           <version>5</version>
           <fqname>IRadioData/slot1</fqname>
       </hal>
       <hal format="aidl">
           <name>android.hardware.radio.messaging</name>
           <version>5</version>
           <fqname>IRadioMessaging/slot1</fqname>
       </hal>
       <hal format="aidl">
           <name>android.hardware.radio.modem</name>
           <version>5</version>
           <fqname>IRadioModem/slot1</fqname>
       </hal>
       <hal format="aidl">
           <name>android.hardware.radio.network</name>
           <version>5</version>
           <fqname>IRadioNetwork/slot1</fqname>
       </hal>
       <hal format="aidl">
           <name>android.hardware.radio.sim</name>
           <version>5</version>
           <fqname>IRadioSim/slot1</fqname>
       </hal>
       <hal format="aidl">
           <name>android.hardware.radio.voice</name>
           <version>5</version>
           <fqname>IRadioVoice/slot1</fqname>
       </hal>
   </manifest>
   ```
4. `/vendor/etc/permissions/anyemu_telephony.xml`. `PhoneGlobals` creates no phones without `telephony`, and `getActiveModemCount()` is 0 without `telephony.calling`. Leave out `.data`, `.messaging` and `.ims`:
   ```xml
   <permissions>
       <feature name="android.hardware.telephony" />
       <feature name="android.hardware.telephony.calling" />
       <feature name="android.hardware.telephony.gsm" />
       <feature name="android.hardware.telephony.radio.access" />
       <feature name="android.hardware.telephony.subscription" />
   </permissions>
   ```
5. Remove `com.android.phone` from `disable_packages` in all five profiles of `strategies/rom-profiles.json`. Existing instances also need `pm enable com.android.phone` once, because `pm disable-user` persists.
6. Keep `persist.radio.multisim.config` unset. With `dsds` the framework also expects `slot2`.
7. Stop `vine_host_bridge` mirroring `gsm.*` when this HAL is installed. Otherwise it and the phone process keep overwriting each other, for example `gsm.sim.state` as READY and LOADED.

### Verified

- `radio_state_test.cpp` on the host with ASan and UBSan: JSON, IMEI, SIM files, dial numbers, atomic `dial.req`.
- `radio_hal_test.cpp` on an arm64 Android 16 phone, in one process with real binder parcels in both directions: IMEI, SIM, registration, dial, hangup, unsupported requests, SIM swap.

### Not verified

- Nothing has run inside a guest: not service registration, not `com.android.phone` startup, not a dial from a guest dialer.
- One UI 9.5's `telephony-common.jar` also references Samsung's `ISehRadio{Data,Messaging,Network,Satellite,Sim}` HALs, which are not served. There is no Samsung modem or voice HAL among them, but whether the phone process tolerates their absence is unknown. This is the main risk on that ROM.
- The ColorOS RIL was not examined.

### On-device checks (guest shell, after the prep changes)

```
service list | grep android.hardware.radio      # 7 services
logcat -d -s vine_radio                         # "registered ..." x7
pidof com.android.phone                         # same pid a minute later: no crash loop
getprop persist.vine.imei
cmd phone get-imei                              # root on a userdebug/eng build only; else dial *#06#
dumpsys isub                                    # one active subscription (host SIM READY)
dumpsys telephony.registry | grep mServiceState # voice IN_SERVICE
dumpsys telecom | grep -A3 PhoneAccount         # an account with CallProvider
am start -a android.intent.action.CALL -d tel:5550100
dumpsys telecom | grep mCalls                   # no call left afterwards
logcat -b radio -d | grep -E "DIAL|GET_IMEI|LAST_CALL_FAIL"
```

`TelephonyManager.getImei()` throws or returns null for ordinary apps on Android 10+ whatever the HAL answers. Only privileged callers such as the dialer and Settings see the IMEI.
