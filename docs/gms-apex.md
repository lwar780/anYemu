# Investigation: GMS APEX Packaging Failure (`com.google.android.gmssystem`)

> **Status:** Investigation only. No code files were modified; this document specifies the exact root causes, proposed changes, and on-device verification plan.

## 1. Executive Summary

- **One UI 9.5** (`hvwv: No apex package name found` from `GmsApplication.attachBaseContext`) fails because `vine_apex_service` returns an **empty array** for `IApexService.getAllPackages()` (transaction code `8`), while returning flattened directories for `IApexService.getActivePackages()` (transaction code `7`). As a result, `PackageManagerService` scans the GMS APK inside `/apex/com.google.android.gmssystem/` and launches it, **but never registers `com.google.android.gmssystem` as an APEX package**. That leaves `pm list packages --apex-only` empty for Google packages and breaks `PackageInfo.getApexPackageName()` / `ApexManager.getActiveApexPackageNameContainingPackage()`.
- **ColorOS 17** (`NoClassDefFoundError: j$.util.concurrent.ConcurrentHashMap`) is **a different immediate failure** (desugared core-library `j$` class resolution / DEX or shared-library loading), not the missing APEX package name check. However, once `j$` resolution is fixed on ColorOS 17, it would hit the same `No apex package name found` error unless `getAllPackages()` and flattened APEX metadata are fixed.
- **microG** is **not realistic** as a drop-in GMS replacement on unmodified One UI 9.5 / ColorOS 17 frameworks because neither ships signature-spoofing support (`FAKE_PACKAGE_SIGNATURE`) and this project does not run a Zygisk/LSPosed hook stack or per-ROM `services.jar` patches.

---

## 2. Framework Call Chain (Android 16/17)

Two distinct `ApexManager` paths explain why `com.google.android.gms` can be **launched as an app** while having **no APEX package name**:

### Path A — Scanning APKs inside `/apex/<module>/{priv-app,app}` (currently works)
1. `PackageManagerService` initializes apps via `InitAppsHelper` (`frameworks/base/services/core/java/com/android/server/pm/InitAppsHelper.java`).
2. `ApexManager.getActivePackages()` (`frameworks/base/services/core/java/com/android/server/pm/ApexManager.java`) calls `IApexService.getActivePackages()` (Binder transaction code `7` on service `"apexservice"`).
3. `vine_apex_service` (`app/src/main/cpp/apex_service/apex_service_main.cpp:136-138`) returns all flattened `/apex/<name>` directories for code `7`.
4. `PackageManagerService` therefore discovers and launches `com.google.android.gms` from `/apex/com.google.android.gmssystem/{priv-app,app}/...`.

### Path B — Registering APEX packages & supplying `apexPackageName` (currently broken)
1. During `system_server` boot, `PackageManagerService` calls:
   - `mApexManager.scanApexPackagesTraced(packageParser, mExecutorService)`
     (`frameworks/base/services/core/java/com/android/server/pm/PackageManagerService.java`, constructor; exact line varies across OEM A16/17 trees).
2. `ApexManager.ApexManagerImpl.scanApexPackagesTraced(...)`
   (`frameworks/base/services/core/java/com/android/server/pm/ApexManager.java`) calls:
   - `waitForApexService().getAllPackages()` (`android.apex.IApexService`, transaction code `8`).
3. For each returned `ApexInfo`, `ApexManagerImpl` parses the APEX package manifest (to populate `PackageInfo` with `isApex = true`), building:
   - The `MATCH_APEX` package table queried by `PackageManager.getPackageInfo(pkg, MATCH_APEX)` and `pm list packages --apex-only`.
   - `mApexModuleNameToActivePackageName` and `mPackageNameToApexModuleName` (backing `ApexManager.getActiveApexPackageNameContainingPackage(String packageName)`).
   - `mActivePackages` / `mAllPackagesCache`.
4. `PackageInfoWithoutStateUtils.generate(...)`
   (`frameworks/base/services/core/java/com/android/server/pm/parsing/PackageInfoWithoutStateUtils.java`) copies the owning APEX module package name into `PackageInfo.apexPackageName` (`frameworks/base/core/java/android/content/pm/PackageInfo.java`, exposed via `PackageInfo.getApexPackageName()`).
5. When `co.g.App` (`GmsApplication.attachBaseContext`) queries its own APEX package name (via `PackageManager.getPackageInfo(..., MATCH_APEX)` / `PackageInfo.getApexPackageName()` / the framework APEX mapping), it receives `null`/empty and throws `hvwv: No apex package name found`.

> **Why exact AOSP line numbers are omitted above:** We do not have an AOSP checkout or the OEM Samsung/Oppo `frameworks/base` trees in this repo, so line numbers in `PackageManagerService.java`, `ApexManager.java`, `PackageInfo.java`, and `PackageInfoWithoutStateUtils.java` vary across OEM Android 16/17 builds. Every class/method name above is the standard AOSP path; exact guest offsets should be confirmed on-device via `IApexService$Stub` in `framework.jar`.

---

## 3. Failing Condition in Our Code

### 3.1 `IApexService.getAllPackages()` returns empty
In `app/src/main/cpp/apex_service/apex_service_main.cpp:131-145`:

```cpp
binder_status_t on_transact(AIBinder*, transaction_code_t code,
                            const AParcel*, AParcel* out) {
    // IApexService transaction codes (1-based from FIRST_CALL_TRANSACTION):
    // 4 = getSessions, 7 = getActivePackages, 8 = getAllPackages, 20 = markBootCompleted.
    AParcel_writeInt32(out, 0);  // EX_NONE
    if (code == 7) {             // getActivePackages()
        AParcel_writeInt32(out, static_cast<int32_t>(g_apexes.size()));
        for (const auto& n : g_apexes) write_apex_info(out, n);
    } else if (code == 4 || code == 6 || code == 8) {
        // getSessions / getStagedApexInfos / getAllPackages -> empty array
        // (getAllPackages empty prevents PackageParser from trying to unzip flattened dirs)
        AParcel_writeInt32(out, 0);
    }
    return STATUS_OK;
}
```

The comment on line 141 explains why it was stubbed: returning flattened `/apex/<pkg>` directories from `getAllPackages()` caused `PackageParser` to attempt to unzip a directory as an `.apex` archive. Returning `0` avoided that crash, but silently broke `pm list packages --apex-only` and `getApexPackageName()` for every APEX package, including `com.google.android.gmssystem`.

### 3.2 `apex_flatten.cpp` deletes the original `.apex`/`.capex` and discards manifest metadata
In `app/src/main/cpp/rootless/apex_flatten.cpp`:
- **Lines 119–154:** `manifest_name()` decodes only protobuf field `1` (`name`) from `apex_manifest.pb` and discards `version` (field `2`), `provideSharedApexLibs`, etc.
- **Lines 258–280:** `flatten_one()` extracts `apex_payload.img` into `rootfs + "/apex/" + pkg` (a directory) and then executes:
  ```cpp
  unlink(file_path.c_str());
  ```
  deleting the original preinstalled `.apex`/`.capex` file (e.g., `/product/apex/com.google.android.gmssystem*.apex`).
- **Lines 286–313:** `flatten_apex_files()` scans `/system/apex`, `/system_ext/apex`, `/product/apex`, `/vendor/apex`, and `/odm/apex`, so it **knows the source partition** at prep time, but does not persist it anywhere for `vine_apex_service` to read.

### 3.3 Current workaround disables GMS post-boot
In `strategies/rom-profiles.json`:
- `coloros.disable_packages` (line 199): includes `"com.google.android.gms"` (commit `6f34fd7`).
- `oneui.disable_packages` (line 284): includes `"com.google.android.gms"` (commit `3200404`).
- Both profiles also set `"ro.apex.updatable=false"` (`coloros`: lines 167, 214; `oneui`: line 302).

Applied in `app/src/main/cpp/rootless/rootless_instance.cpp:656-660` via `pm disable-user --user 0 <pkg>`.

---

## 4. Comparison: Generated `/apex/apex-info-list.xml` & `vine_apex_service` vs PackageManager Expectations

| Field / Behavior | Our Implementation | PackageManager / `ApexManager` Expectation | Impact |
| --- | --- | --- | --- |
| `getAllPackages()` (code `8`) | Empty array (`apex_service_main.cpp:139-142`) | Non-empty `ApexInfo[]` for active + factory APEXes | **Primary One UI failure:** `pm list packages --apex-only` empty, `apexPackageName` unset |
| Directory vs. file check | `/apex/<name>` is a directory; original `.apex`/`.capex` unlinked (`apex_flatten.cpp:280`) | `PackageParser` / `ParsingPackageUtils` expects either a zip `.apex`/`.capex` file or a flattened APEX directory containing `apex_manifest.pb` and `AndroidManifest.xml` | Previously forced `getAllPackages()` to be stubbed empty |
| `modulePath` | `/apex/<name>` (`apex_service_main.cpp:92,109`) | Active path `/apex/<moduleName>` (or `/apex/<moduleName>@<version>`) | Prefix matching works for `/apex/<name>/...` once registered |
| `preinstalledModulePath` | Hardcoded `/system/apex/<name>` (`apex_service_main.cpp:93,110`) | Actual source path (for GMS on Android 17: `/product/apex/com.google.android.gmssystem*.apex`) | Wrong partition path and dangling file after `unlink` |
| `versionCode` / `versionName` | Hardcoded `1` / `"1"` (`apex_service_main.cpp:93-94,114-115`) | Parsed from `apex_manifest.pb` (field 2 = `int64 version`, field 1 = `string name`) | Version checks see `1` instead of real APEX version |
| `isFactory` / `isActive` | Both `true` (`apex_service_main.cpp:94,116-117`) | `true` / `true` for active preinstalled factory APEXes | Matches |
| `hasClassPathJars` / `provideSharedApexLibs` | `false` (`apex_service_main.cpp:95,118`) | `true` if APEX provides `javalib/*.jar` or shared APEX libs | May omit classpath/shared-lib metadata |
| `activeApexChanged` | `false` (`apex_service_main.cpp:96,119`) | `false` on stable boot | Matches |
| `partition` | Inferred only from `etc/vintf/*.xml`: `device` -> `VENDOR`, else `SYSTEM` (`apex_service_main.cpp:51-73`) | True source partition: `SYSTEM`, `SYSTEM_EXT`, `PRODUCT`, `VENDOR`, `ODM` | Misreports `PRODUCT`, `SYSTEM_EXT`, `ODM` APEXes (incl. GMS) as `SYSTEM` |
| `ro.apex.updatable` | `false` in both profiles (`strategies/rom-profiles.json:167,214,302`) | `false` disables updatable-APEX assumptions; `true` enables updatable-APEX paths | Consistent with flattened APEXes, though GMS builds targeting updatable APEXes should be tested with `getAllPackages()` fixed |
| `ApexInfo` parcel layout | Manual `AParcel` writes ending at `partition` (`apex_service_main.cpp:104-126`) | Must match guest's `android.apex.ApexInfo.aidl` field order and `IApexService$Stub` transaction codes | Size prefix skips trailing new fields, but any reordered field or shifted transaction code in Android 17 breaks parsing |

---

## 5. Does One Cause Explain Both ROMs?

**No — there are two distinct immediate failure modes in the same flattened-APEX environment:**

1. **One UI 9.5** — `RuntimeException: Unable to instantiate application co.g.App; Caused by: hvwv: No apex package name found`:
   - Directly explained by `vine_apex_service` returning an empty `getAllPackages()` array (code `8`), leaving `ApexManager`'s package-to-APEX mapping and `pm list packages --apex-only` empty.
2. **ColorOS 17** — `NoClassDefFoundError: j$.util.concurrent.ConcurrentHashMap`:
   - A **desugared core-library (`j$`) class-resolution failure**, not an APEX package name lookup error. It occurs when a `j$` desugar library / secondary DEX / shared-library jar required by GMS is missing from the app's classloader path, wasn't exposed properly by APEX flattening, or failed to load on ColorOS 17.
   - Fixing `getAllPackages()` alone is **not expected to fix ColorOS 17's `NoClassDefFoundError`**, and fixing `j$` on ColorOS 17 will likely expose the same `No apex package name found` error until `vine_apex_service` is also fixed.

---

## 6. Proposed Code Change (Design Only — Not Applied)

### 6.1 Persist real APEX metadata during `flatten_apex_files()` (`app/src/main/cpp/rootless/apex_flatten.cpp`)
1. Extend the `apex_manifest.pb` decoder (`manifest_name`, lines 119–154) into a small struct reading:
   - field `1`: `name` (`string`)
   - field `2`: `version` (`int64` varint)
   - `provideSharedApexLibs` (if present)
2. Record the true source partition and original `preinstalledModulePath` (which `flatten_apex_files()` already knows at lines 288–294) into a sidecar metadata file (e.g., `/apex/<pkg>/.vine_apex_meta`), containing:
   ```
   partition=<SYSTEM|SYSTEM_EXT|PRODUCT|VENDOR|ODM>
   preinstalled=<original_path>
   versionCode=<int64>
   versionName=<string>
   hasClassPathJars=<0|1>
   ```
   (`hasClassPathJars` can be inferred from whether `/apex/<pkg>/javalib/` contains any `*.jar`.)
3. Keep `/apex/<pkg>/apex_manifest.pb` present inside the flattened directory (extract or copy it from the zip wrapper if the payload image didn't already include it).
4. **Do not break `PackageParser` with flattened dirs:** Before returning non-empty results from `getAllPackages()`, verify on the One UI 9.5 / ColorOS 17 guest whether `PackageParser` / `ParsingPackageUtils.parseApexPackage` accepts a flattened directory containing `apex_manifest.pb` + `AndroidManifest.xml`, **or** requires a minimal stub `.apex` zip containing only `apex_manifest.pb` and `AndroidManifest.xml` (no `apex_payload.img`) at `preinstalledModulePath`.
   - If a stub `.apex` zip is required, write a tiny uncompressed zip (`apex_manifest.pb` + `AndroidManifest.xml`) at `preinstalledModulePath` instead of deleting it in `apex_flatten.cpp:280` — avoiding keeping the full 148 MB payload image on disk while giving `PackageParser` a valid zip to parse!

### 6.2 Serve real metadata from `vine_apex_service` (`app/src/main/cpp/apex_service/apex_service_main.cpp`)
1. In `scan_flattened_apexes()` (lines 29–43), load each `/apex/<name>/.vine_apex_meta` file (falling back to current defaults if absent).
2. Use the real `preinstalledModulePath`, `partition`, `versionCode`, `versionName`, and `hasClassPathJars` in both `write_apex_info_list_xml()` (lines 83–102) and `write_apex_info()` (lines 104–126).
3. In `on_transact()` (lines 131–145), return the populated `ApexInfo[]` array for **both** `code == 7` (`getActivePackages`) **and** `code == 8` (`getAllPackages`) — pointing `modulePath` to the valid `/apex/<name>` (and `preinstalledModulePath` to the stub zip if `PackageParser` requires a zip file).
4. Keep `code == 4` (`getSessions`) and `code == 6` (`getStagedApexInfos`) returning empty arrays.
5. Verify `IApexService` transaction codes (`7`, `8`) and `ApexInfo` parcel field order against the guest's `framework.jar` before shipping.

### 6.3 Separate ColorOS 17 investigation for `j$.util.concurrent.ConcurrentHashMap`
Before re-enabling `com.google.android.gms` on ColorOS 17, inspect the flattened `/apex/com.google.android.gmssystem/` contents and GMS APK manifest (`uses-library`, `javalib/`, split APKs, `nativeLibraryDir`, and `logcat` classloader dump) to identify which DEX/jar is supposed to provide `j$.util.concurrent.ConcurrentHashMap`.

---

## 7. Is microG Realistic Here?

**No — not for unmodified One UI 9.5 / ColorOS 17 GSIs without framework patching.**

Evidence:
- microG (`com.google.android.gms` replacement) is signed with microG's key, not Google's. Apps and Play services clients that verify Google's signing certificate reject it unless the OS grants **signature spoofing** (`android.permission.FAKE_PACKAGE_SIGNATURE` / `PackageManagerService` hook).
- Stock Samsung One UI 9.5 and Oppo ColorOS 17 do not ship signature-spoofing support in their frameworks.
- This project runs rootless inside `tawcroot` without Magisk/Zygisk/LSPosed, and does not patch OEM `services.jar` per ROM build.
- Even if signature spoofing were bypassed, preinstalled `com.google.android.gms` in `/apex/com.google.android.gmssystem` would conflict on package name and shared UID unless stripped during prep.
- **Conclusion:** Fixing `vine_apex_service` (so the real preinstalled `com.google.android.gmssystem` APEX works) is more realistic than microG; microG would only cover the small subset of apps that do not verify Google's signature unless signature spoofing is separately added.

---

## 8. On-Device Test Plan

Run on a **clean** One UI 9.5 instance first (and then ColorOS 17) using `ADB=/path/to/adb tools/probe.sh` plus the targeted checks below:

1. **Confirm guest `IApexService` contract & current baseline**
   ```sh
   adb shell pm list packages --apex-only | grep -i google || echo "no google apex"
   adb shell cat /apex/apex-info-list.xml | grep -i gms || echo "no gms in apex-info-list.xml"
   adb shell ls -la /apex/com.google.android.gmssystem/
   adb shell ls -la /product/apex/ /system/apex/ /system_ext/apex/ | grep -i gms
   ```
   Expected before fix: no Google package in `pm list packages --apex-only`; `/apex/apex-info-list.xml` shows `versionCode="1"`, `preinstalledModulePath="/system/apex/com.google.android.gmssystem"`, `partition="SYSTEM"`; original `.apex` file missing from `/product/apex/`.

2. **Check `PackageParser` directory-vs-zip behavior with `getAllPackages()` enabled**
   - Deploy updated `vine_apex_service` (with `.vine_apex_meta` and `code == 8` returning `g_apexes`).
   - Boot a clean instance and watch `logcat -b system` for `PackageParser`, `ApexManager`, or `ZipException` / `failed to parse` errors referencing `/apex/`.
   - If `PackageParser` rejects flattened directories, switch to the minimal stub `.apex` zip (`apex_manifest.pb` + `AndroidManifest.xml`) described in §6.1 step 4 and re-test.

3. **Verify APEX registration after fix**
   ```sh
   adb shell pm list packages --apex-only | grep com.google.android.gmssystem
   adb shell dumpsys package com.google.android.gms | grep -E "codePath|apexModuleName|versionName"
   adb shell cat /apex/apex-info-list.xml | grep com.google.android.gmssystem
   ```
   Expected:
   - `package:com.google.android.gmssystem` appears in `pm list packages --apex-only`.
   - `apex-info-list.xml` shows the real `versionCode`, `partition="PRODUCT"`, and actual `preinstalledModulePath`.

4. **Test GMS startup (temporarily re-enable without modifying repo defaults first)**
   ```sh
   adb shell pm enable --user 0 com.google.android.gms
   adb logcat -c
   adb shell am startservice -n com.google.android.gms/.chimera.GmsIntentOperationService || true
   adb logcat -d | grep -E "No apex package name found|hvwv|ConcurrentHashMap|co\.g\.App|AndroidRuntime" | head -n 40
   ```
   - **One UI 9.5 pass criterion:** no `hvwv: No apex package name found` and process stays alive without crash-looping.
   - **ColorOS 17 check:** confirm whether `NoClassDefFoundError: j$.util.concurrent.ConcurrentHashMap` still occurs independently of `getAllPackages()`.

5. **Regression gate**
   - Confirm `system_server` stays alive with no new crash loops for 5 minutes (`docs/bringup-rigor.md` DoD stage 4).
   - Confirm `pm list packages --apex-only` still does not break `PermissionController`, `WifiContext`, or `ConnectivityResources`.
   - Only remove `"com.google.android.gms"` from `strategies/rom-profiles.json` `disable_packages` for a ROM after its clean-instance boot and 5-minute stability gate both pass.
