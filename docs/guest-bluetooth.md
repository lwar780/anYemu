# Guest Bluetooth & SVCAgent Investigation (One UI 9.5)

Investigation of the two remaining post-boot crash-loop disables added in
`7b76083` (`strategies/rom-profiles.json:286-287`) on Samsung One UI 9.5
(`m3q`, Android 17), with the user's goal in mind: **the host phone keeps
doing the real Bluetooth work while the guest displays its state and can
toggle it**.

> **Verification scope:** This repository host does not have `adb` or an
> extracted One UI 9.5 rootfs on disk. All repository paths, line numbers,
> and commits below are verified directly against this checkout. AOSP call
> chains describe standard Android / `packages/modules/Bluetooth` behavior.
> One UI–specific bytecode details (especially the exact string/property
> indexed inside `SVCAgent.apk`) are marked as requiring confirmation from
> the device's dropbox stack trace before setting any property.

---

## 1. Existing Host Bridge Inventory

The host side already implements the Bluetooth IPC files in the instance
run directory (`app/src/main/java/com/hexadecinull/vineos/bridge/HostHardwareBridge.kt`):

- **Writes `bluetooth.json`** (`HostHardwareBridge.kt:427`, builder at
  `907-1006`):
  - When `bluetoothManager?.adapter == null`:
    `timestamp_ms`, `present: false`, `enabled: false`,
    `state: "unavailable"`, `permission_granted`, `last_action`,
    `last_action_status`.
  - When adapter is present:
    `timestamp_ms`, `present: true`, `enabled`, `state` (`on` /
    `turning_on` / `turning_off` / `off` / `unknown`), `state_code`,
    `permission_granted`, `scan_permission_granted`, `name`, `address`,
    `discovering`, `bonded_devices` (array of `{name, address, type}`),
    `last_action`, `last_action_status`.
- **Reads `bluetooth.req`** (`HostHardwareBridge.kt:1100-1102`, handler at
  `1271-1341`):
  - Actions: `enable` (launches `BluetoothAdapter.ACTION_REQUEST_ENABLE`
    or falls back to `ACTION_BLUETOOTH_SETTINGS`), `disable` (opens
    `ACTION_BLUETOOTH_SETTINGS`, because Android 13+ disallows direct
    `BluetoothAdapter.disable()` for non-system apps), `scan`,
    `stop_scan` / `cancel_scan`.
- **Gap on the guest side:** `app/src/main/cpp/rootless/vine_host_bridge.c`
  currently has **no** references to `bluetooth.json` or `bluetooth.req`,
  and there is no Bluetooth HAL adapter under `app/src/main/cpp/` (only
  `allocator_hal`, `camera_hal`, `power_hal`, `radio_hal`, and
  `sensors_hal`).

---

## 2. Crash 1: `com.android.bluetooth`

**Signature:** `IllegalStateException: Could not open Gatt server`
(`docs/bringup-rigor.md:51`, `strategies/rom-profiles.json:289`,
`notes/oneui95-bringup.md:254`).

### 2.1 Call Chain

1. **Prior failure (already fixed):** `com.android.bluetooth` initially
   aborted with `Alarm: cannot create timerfd: Operation not permitted`
   because `CLOCK_REALTIME_ALARM` (8) and `CLOCK_BOOTTIME_ALARM` (9)
   require `CAP_WAKE_ALARM`, which an unprivileged app does not have.
   Commit `3b33587` added a fallback in
   `tawcroot/src/syscalls_control.c:643-653` (`handle_timerfd_create`)
   that retries with `CLOCK_REALTIME` (0) or `CLOCK_BOOTTIME` (7) on
   `TAWC_EPERM`.
2. **Feature advertising & process start:** Because the guest image still
   ships `android.hardware.bluetooth` (and usually
   `android.hardware.bluetooth_le`) feature XML under
   `/system/etc/permissions/`, `/vendor/etc/permissions/`, or
   `/product/etc/permissions/`, `SystemConfig` advertises the features to
   `PackageManager`. `system_server`'s `BluetoothManagerService` sees a
   Bluetooth-capable device and binds/starts `com.android.bluetooth`
   (`AdapterService`).
3. **Missing vendor HAL:** On boot, `AdapterService` initializes the
   native Bluetooth stack (Fluoride/GD), which binds to the HCI HAL:
   - Modern Android (AIDL): `android.hardware.bluetooth.IBluetoothHci/default`
     via `servicemanager`.
   - Legacy Waydroid vendor (HIDL):
     `android.hardware.bluetooth@1.0::IBluetoothHci/default` (or `@1.1`)
     via `hwservicemanager`.
   The Waydroid vendor image has **no Bluetooth HAL** (and
   `android.hardware.bluetooth` is not in the generated
   `/system/etc/hosthals.xml` in `rootless_prep.cpp:2046-2127` or any
   VINTF manifest fragment added by `rootless_prep.cpp`).
4. **Failure to open GATT server:** Without a working HCI HAL, the native
   adapter/BLE GATT interface fails to initialize and does not reach an
   active GATT-ready state. When Bluetooth/GATT startup or a profile
   attempts to open the GATT server (`BluetoothManager.openGattServer()` /
   `GattService` native registration path) without an active `IBluetoothGatt`
   / `mGatt` handle, it throws:
   `java.lang.IllegalStateException: Could not open Gatt server`.
   Because `com.android.bluetooth` is restarted by `BluetoothManagerService`
   when the feature is advertised, this produces a crash loop.

### 2.2 Options & Trade-Offs

| Option | How it works | Pros | Cons |
| --- | --- | --- | --- |
| **A. Keep `disable_packages`** (status quo) | `rootless_instance.cpp:656-660` runs `pm disable-user --user 0 com.android.bluetooth` after boot. | Zero code changes; stops crash loop. | Runs *after* boot (can still crash before `pm disable-user` completes); `PackageManager.hasSystemFeature(FEATURE_BLUETOOTH)` still returns `true`, so Samsung apps believe BT hardware exists and try to bind a disabled package; persists across upgrades in `packages.xml`. |
| **B. Remove Bluetooth feature XMLs** (`android.hardware.bluetooth` & `android.hardware.bluetooth_le`) | During `rootless_prep.cpp`, remove or neutralise feature XML files declaring `android.hardware.bluetooth` and `android.hardware.bluetooth_le` (and remove `com.android.bluetooth` from `oneui.disable_packages`). | Stops `BluetoothManagerService` from starting `com.android.bluetooth` **at all** (even pre-boot); `hasSystemFeature(FEATURE_BLUETOOTH{,_LE})` accurately returns `false`, so well-behaved Samsung apps degrade cleanly instead of hanging/crashing; zero new HAL daemon or binder overhead; matches the user's goal of keeping real BT on the host. | Guest Settings shows Bluetooth as unavailable unless paired with a host-bridge UI/toggle; any Samsung app that ignores `hasSystemFeature` and assumes BT exists can still throw (must be checked in device tests). |
| **C. Minimal AIDL or HIDL `IBluetoothHci` stub** | Ship a tiny guest HAL daemon registering `android.hardware.bluetooth.IBluetoothHci/default` (AIDL, like `app/src/main/cpp/power_hal/power_hal_main.cpp`) or HIDL `@1.0`/`@1.1` (like `app/src/main/cpp/rootless/hal_service.cpp`) + a VINTF manifest fragment. | Keeps `com.android.bluetooth` running and `FEATURE_BLUETOOTH` true. | **A no-op stub will not stay up.** The native GD `HciLayer` sends real HCI initialization commands (`HCI_Reset`, `Read_Local_Version_Information`, `Read_BD_ADDR`, `Read_Local_Supported_Features`, `LE_Read_Buffer_Size`, etc.) and aborts on timeout if valid HCI Command Complete events are not returned. Making it harmless requires implementing a stateful virtual HCI controller (or embedding `rootcanal`). Even then, it would **not** give real host Bluetooth — only a fake empty adapter disconnected from the phone's radio. |
| **D. Feature removal (B) + host-bridge UI/consumer** | Do **B** so the guest Bluetooth stack never crashes, and wire `vine_host_bridge.c` (or a small guest companion/QS tile) to read `bluetooth.json` and write `bluetooth.req`. | Cleanest separation: zero guest BT crashes, honest feature reporting, and directly achieves the user's goal (host does real BT, guest shows state and can toggle it). | Needs a small follow-up change to surface `bluetooth.json` state and forward `bluetooth.req` toggles in the guest. Note: host `disable` already opens Android Settings on Android 13+ (`HostHardwareBridge.kt:1304-1305`). |

### 2.3 Recommendation (`com.android.bluetooth`)

**Choose Option B (remove `android.hardware.bluetooth` and
`android.hardware.bluetooth_le` feature XMLs) as the immediate fix, then
layer Option D (consume `bluetooth.json` / `bluetooth.req`) on top.**

Why not a stub `IBluetoothHci` HAL?
- The user wants the **host phone** to keep performing real Bluetooth
  operations. A stub `IBluetoothHci` adds a daemon, AIDL/HIDL ABI
  maintenance, and a fake HCI state machine (just to avoid `HciLayer`
  init timeouts) without forwarding a single real Bluetooth operation.
- Removing the feature XMLs fixes the crash before `system_server` ever
  spawns `com.android.bluetooth`, avoids the post-boot `pm disable-user`
  race, and makes `hasSystemFeature(FEATURE_BLUETOOTH)` tell the truth to
  Samsung apps.

### 2.4 Exact Files & Lines to Change (`com.android.bluetooth`)

1. **`app/src/main/cpp/rootless/rootless_prep.cpp`** (around lines
   `2153-2163`, next to the existing `android.hardware.wifi.direct.xml`
   handling):
   - Add a helper that scans `R + "/system/etc/permissions"`,
     `R + "/vendor/etc/permissions"`, `R + "/product/etc/permissions"`,
     and `R + "/system_ext/etc/permissions"` for XML files containing
     `<feature name="android.hardware.bluetooth"` (covering both
     `android.hardware.bluetooth` and
     `android.hardware.bluetooth_le`) and removes those `<feature .../>`
     lines (preserving any unrelated `<feature>`/`<permission>` entries
     in the same file).
   - Also check `R + "/vendor/etc/vintf/manifest.xml"` (using the existing
     `drop_manifest_hal_fqnames()` helper at `rootless_prep.cpp:502`,
     mirroring line `1698`) in case a vendor image declares
     `android.hardware.bluetooth` without a running service.
2. **`strategies/rom-profiles.json`** line `286`:
   - Remove `"com.android.bluetooth",` from `profiles.oneui.disable_packages`
     (and update the `notes` string at line `289`).
3. **`docs/bringup-rigor.md`** line `51`:
   - Remove `com.android.bluetooth` from the Known Broken Packages table
     once verified on a clean instance.
4. *(Follow-up for Option D — out of scope for the crash fix itself)*:
   - `app/src/main/cpp/rootless/vine_host_bridge.c`: add readers/writers
     for `run/bluetooth.json` and `run/bluetooth.req` (matching the schema
     already produced/consumed by `HostHardwareBridge.kt:907-1006` and
     `1271-1341`).
   - Note that on existing instances, run
     `pm enable com.android.bluetooth` once if testing that the package is
     no longer started even when enabled (since `pm disable-user` persists
     in `/data/system/users/0/package-restrictions.xml`).

---

## 3. Crash 2: `com.samsung.android.svcagent`

**Signature:** `StringIndexOutOfBoundsException: length=0; index=0`
(`docs/bringup-rigor.md:52`, `strategies/rom-profiles.json:287,289`,
`notes/oneui95-bringup.md:229,254`).

### 3.1 Call Chain & Verification Gap

- `com.samsung.android.svcagent` (`SVCAgent`) is a Samsung privileged
  system package (`DIRECTBOOT UID=android.uid.system`, registers a
  `SETUPWIZARD_COMPLETE` listener; see `notes/oneui95-bringup.md:229`).
- The exact crash signature `StringIndexOutOfBoundsException: length=0;
  index=0` means code in `SVCAgent` called `charAt(0)` (or `substring(0,
  ...)`) on an empty string `""` without a length check.
- Public crash reports for `com.samsung.android.svcagent` show
  `com.samsung.android.service.svcagent.MainService` throwing
  `StringIndexOutOfBoundsException` while handling broadcast intent
  `com.samsung.android.service.svcagent.intent_action_last_command` in a
  string-parsing helper (`MainService.t`), though Samsung also reads
  device/CSC/carrier/serial/factory properties in `SVCAgent`.
- **Important gap:** Because this workspace does not contain the One UI
  9.5 `SVCAgent.apk` or device dropbox logs, **the exact property or
  string variable that is empty on `m3q` Android 17 cannot be confirmed
  from this repo alone.** Do **not** guess a property name and add it to
  `init_props` blindly.

To capture the exact line on a device with the instance running:

```sh
# 1. Inspect the dropbox crash entry for svcagent
adb shell "ls -lt /data/user/0/.../files/instances/<id>/rootless/data/system/dropbox | grep -i crash | head -20"
adb shell "zcat <dropbox_entry> | grep -A 35 'com.samsung.android.svcagent'"

# 2. Locate and inspect SVCAgent.apk from the guest rootfs
adb shell "find <instance>/rootless -name '*SVCAgent*.apk' -o -name '*svcagent*.apk'"
# Pull the APK and inspect the crashing method with jadx:
#   jadx -d /tmp/svcagent SVCAgent.apk
# Check whether the empty string comes from:
#   - SystemProperties.get("...")  -> fixable via init_props if benign
#   - Intent.getStringExtra(...)   -> NOT fixable via init_props
#   - Settings.Global/System/Secure or /efs file -> NOT fixable via init_props
```

### 3.2 Options & Trade-Offs

| Option | How it works | Pros | Cons |
| --- | --- | --- | --- |
| **A. Keep `disable_packages`** (status quo) | `rootless_instance.cpp:656-660` runs `pm disable-user --user 0 com.samsung.android.svcagent` after boot. | Zero risk; no guessed properties; `SVCAgent` is a Samsung service/factory agent unrelated to Bluetooth toggling or core UI. | Still leaves one package in `oneui.disable_packages`; could crash briefly before `pm disable-user` completes. |
| **B. Set the missing property in `oneui.init_props`** | After confirming via `jadx` that the empty string comes from `SystemProperties.get("<prop>", "")`, add `"<prop>=<value>"` to `profiles.oneui.init_props` (`strategies/rom-profiles.json:301-306`) and remove `svcagent` from `disable_packages`. | Clean, declarative, zero APK patching; matches how `is_expressive_design_enabled=0` was fixed (`strategies/rom-profiles.json:305`). | **Only works if the source is a system property** and setting it has no side effects (e.g., CSC/sales-code/model properties can alter carrier behavior or Knox checks). Unusable if the empty string comes from an intent extra or `/efs` file. |
| **C. Patch `SVCAgent.apk` via patch-pack** | Use `strategies/patch-packs/oneui95.json` to add a bounds check or stub the receiver. | Works even if source is an intent extra or `/efs` file. | High maintenance across One UI builds; unnecessary for an agent not needed by the user's goal. |

### 3.3 Recommendation (`com.samsung.android.svcagent`)

**Choose Option A (keep `com.samsung.android.svcagent` disabled in
`strategies/rom-profiles.json:287`) for now.**

Once you pull the dropbox stack trace and decompile `SVCAgent.apk` on a
connected device, **switch to Option B only if** the crashing expression
is a benign `SystemProperties.get(...)` read. Otherwise keep Option A;
`SVCAgent` is unrelated to host Bluetooth bridging and is not worth a
fragile APK patch.

### 3.4 Exact Files & Lines to Change (`com.samsung.android.svcagent`)

- **Option A (recommended now):** No code change required. Keep:
  - `strategies/rom-profiles.json:287` (`"com.samsung.android.svcagent"`).
  - `docs/bringup-rigor.md:52` (update the Reason column once the exact
    method/property from the dropbox stack trace is recorded).
- **Option B (only if dropbox + `jadx` confirms a benign property):**
  - `strategies/rom-profiles.json:301-306` (`profiles.oneui.init_props`):
    append `"<confirmed_prop>=<safe_value>"`.
    (Applied by `rootless_prep.cpp:1949-1960` into `/vendor/waydroid.prop`
    and echoed into `/vendor/build.prop` at `rootless_prep.cpp:2006-2039`.)
  - `strategies/rom-profiles.json:287`: remove
    `"com.samsung.android.svcagent"`.
  - `docs/bringup-rigor.md:52`: remove the row after clean-instance
    verification.

---

## 4. Device Test Plan

Follow `docs/bringup-rigor.md` on a **clean** One UI 9.5 instance (no
leftover manual edits inside `rootless/`):

1. **Standard bring-up gate**
   ```sh
   ADB=/path/to/adb tools/probe.sh [DEVICE_SERIAL] [INSTANCE_ID]
   ```
   Verify all 5 stages pass: `boot`, `boot_completed`,
   `launcher/SetupWizard focused`, `no new system_server crashes for 5 min`,
   and `bridge smoke`.

2. **Bluetooth feature stripping & no crash loop (Option B)**
   - In the guest:
     ```sh
     pm list features | grep -i bluetooth
     ```
     Expected: empty output (neither `android.hardware.bluetooth` nor
     `android.hardware.bluetooth_le` present).
   - Check process & disabled state:
     ```sh
     pm list packages -d | grep -E 'bluetooth|svcagent'
     ps -A | grep com.android.bluetooth
     ```
     Expected: `com.android.bluetooth` is **not** disabled and **not**
     running; `com.samsung.android.svcagent` remains disabled (until
     Option B is confirmed).
   - Inspect `rootless/data/system/dropbox` and `rootless/data/tombstones`
     for 5 minutes after `sys.boot_completed=1`: zero
     `Could not open Gatt server` or `com.android.bluetooth` crash entries.

3. **Samsung app sanity check**
   - Open Settings → Connections (or Bluetooth entry), Samsung Launcher,
     and any Samsung apps that query Bluetooth availability.
   - Expected: no crash dialogs, no ANRs, and no endless spinner waiting
     for a disabled `com.android.bluetooth` binder.

4. **Host bridge smoke check (Option D prep)**
   - On the host device, verify
     `<instance>/rootless/run/bluetooth.json` exists and tracks host BT
     toggles (`enabled`, `state`, `bonded_devices`).
   - Write `enable` to `<instance>/rootless/run/bluetooth.req` and verify
     `HostHardwareBridge.kt:1281-1302` consumes the file and updates
     `last_action` / `last_action_status` in `bluetooth.json`.

5. **SVCAgent root-cause capture (Option A → B decision)**
   - Capture the full `StringIndexOutOfBoundsException` stack trace from
     dropbox (commands in §3.1) and inspect `SVCAgent.apk` with `jadx`.
   - Record the exact class, method, and property/extra name in
     `docs/bringup-rigor.md:52`.
