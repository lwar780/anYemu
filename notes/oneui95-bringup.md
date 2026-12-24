# OneUI 9.5 (`CP4A.261205.008`, Android 17) Bring-Up Investigation

Offline analysis of `/tmp/boxes/oneui95/system.img` (Samsung `m3qxxx` / `SM-S948B`, Android 17, SDK 37.2, `ro.build.version.oneui=90500`, `ro.build.version.sep=180500`, `ro.build.version.sem=3702`, XGSI build) paired with `/tmp/boxes/oneui95/vendor.img` (`lineage-23.2-20260313-MAINLINE-waydroid_arm64-vendor`, Android 16 / SDK 36).

---

## Executive Summary (Prioritized)

| Priority | Area | Status | Finding |
|---|---|---|---|
| **P0** | Tethering APEX / `netd` | **New offsets needed** | `netd` `Controllers::init()` `exit(1)/(2)/(3)` branches (`0xb5cbc`, `0xb5cd0`, `0xb5d18`) have **no OneUI patch yet** in `rootless_prep.cpp`. |
| **P0** | Tethering APEX / `libnet_utils_device_common_bpfjni.so` | **New offset needed** | `fcntl(F_OFD_SETLK)` call at `0x8a6c` (`75 17 00 94`) has **no OneUI patch yet** (equivalent to older `bpfjni 0x555c`). |
| **P1** | Startup services (`.rc`) | **New risk** | 12 non-disabled, non-oneshot Samsung/QTI services exist (`vendor.atfwd` targets missing `/vendor/bin/ATFWD-daemon`, `imsd`, `SMD-daemon`, `DR-daemon`, `BCS-daemon`, `at_distributor`, `perfmond`, `spqr_service`, `vendor.perfservice`, `qccsyshal_aidl-service`, `dualdard`, `ztd`). |
| **P1** | `disable_packages` list | **Mostly stale** | Most Samsung packages currently in `strategies/rom-profiles.json` (`lool`, `kgclient`, `knox.sc`, `smdms`, `spay*`, `samsungpass*`, `mdm`, `voc`) are **absent** from this debloated ShortGSI image, while present Knox/IMS/QTI/AI/YUV-risk packages are not listed. |
| **P1** | Profile `build.prop` override | **Covered (verified)** | `/system/build.prop` sets `dalvik.vm.heapsize=36m` and `ro.apex.updatable=true` (mode `0600`). Disassembly of `/system/bin/init` confirms `/vendor/build.prop` is loaded **after** `/system/build.prop`, so `rootless_prep.cpp`'s injected block overrides them. |
| **P2** | Existing OneUI APEX patches | **Covered (verified)** | All 5 existing OneUI patch sites match exact bytes; `libnetd_updatable_init` at `0x128c0` is **already a no-op** (`mov w0, #0; ret`). |
| **P2** | `libnetd_resolv.so` / `libnetworkstats.so` | **Monitor on device** | `libnetd_resolv.so` has `FATAL: init.svc.mdnsd_netbpfload=stopped, yet !mainlineNetBpfLoadDone` (`0xfb184`). `libnetworkstats.so` has 49 `bl <abort@plt>` sites (no `abortOnMismatch` symbol name). |
| **P2** | Partitions / EROFS prefixes | **Covered (minor caveat)** | `/prism`, `/optics`, `/omr`, `/system_dlkm` are empty; `/odm` has no APKs/JARs; all prefixes are covered in `tawcroot/src/syscalls_fs.c`. Note `/efs/` is in the `W_OK` EROFS list even though `init.rc` creates subdirs under `/efs/` (not blocked today since only `access(W_OK)` checks it). |
| **P3** | APEX flatten / SELinux / 16KB | **Covered (verified)** | `apex_flatten.cpp` reads `apex_manifest.pb` field 1 so Samsung `.signed.apex`/`_signed.apex` and `*_compressed.apex` flatten cleanly. All sampled binaries are 16KB-aligned (`align=0x4000`, `delta=0x0`). `system.img` ships `202504.cil` + `plat_sepolicy_genfs_202504.cil` matching `vendor.img`'s `202504`. |
| **P3** | Box config | **Covered** | `boxes/oneui95.box.json` exists (`oneui95-a17`, API 37). Runtime args (`ram_mb=4096`, `graphics=gfxstream`, `boot_timeout=1800`) are passed to the helper `start` command, not stored in `boxVersion: 1`. |

---

## 1. Profile Match & Props

- **`strategies/rom-profiles.json` match**: `oneui.match` = `["com.samsung.", "OneUI", "One UI", "m3q", "samsung"]`. `rootless_profile.cpp:314-323` (`has_match`) does substring matching across `/system/build.prop` + `/vendor/build.prop` + `/vendor/odm/etc/build.prop`. `/system/build.prop` contains `samsung` and `m3q` (`m3qxxx`), so the **`oneui` profile matches**.
- **Where OneUI props live**:
  - `/system/build.prop` (inode mode **`0600`**, `root:root`): `ro.product.system.model=SM-S948B`, `ro.product.system.device=qssi_64`, `ro.product.system.name=m3qxxx`, `ro.build.id=CP4A.261205.008`, `ro.build.display.id=CP4A.261205.008.S948BXXU6ZZKN.XGSI`, `ro.product.property_source_order=odm,vendor,product,system_ext,system`, **`dalvik.vm.heapsize=36m`**, **`ro.apex.updatable=true`**.
  - `/system/system_ext/etc/build.prop` and `/system/product/etc/build.prop` contain no `dalvik.vm.heapsize`, `ro.apex.updatable`, or `ro.casefolding.adjusted`.
  - `/vendor` is an empty mountpoint in `system.img`. `vendor.img` `/build.prop` sets Waydroid identity (`ro.product.vendor.*=waydroid`) and no `dalvik.vm.heapsize` / `ro.apex.updatable`.
  - Note: `dalvik.vm.heapgrowthlimit` is **not** set anywhere in `system.img` or `vendor.img`.
  - Note: `/product` and `/system_ext` are **symlinks** to `system/product` and `system/system_ext`. `rootless_prep.cpp:1301-1305` checks `lstat("/product")` with `S_ISDIR`, so it correctly writes `vine-rootless.rc` to `/system/product/etc/init`.
- **Override order in Android 17 `/system/bin/init`** (verified by `llvm-objdump` on `system.img` `/system/bin/init`):
  - `0x8d31a8`: `/system/build.prop`
  - `0x8d3234`: `/system_dlkm/etc/build.prop`
  - `0x8d326c`: `/system_ext/etc/build.prop`
  - `0x8d32a4`: `/vendor/build.prop`
  - `0x8d32dc`: `/vendor_dlkm/etc/build.prop`
  - `0x8d3314`: `/odm_dlkm/etc/build.prop`
  - `LoadPropertiesFromFile` (`0x8d56f0`) is called with `filter = nullptr` and logs `Overriding previous property '` (`0x8d6864`, line 851 of `property_service.cpp`) on duplicate keys (last-write-wins in map before `PropertySetNoSocket`).
  - `rootless_prep.cpp:1321-1361` writes `profile.init_props` (`ro.apex.updatable=false`, `dalvik.vm.heapsize=512m`, `ro.casefolding.adjusted=1`) into both `/vendor/waydroid.prop` and a delimited block in `/vendor/build.prop`.

**Action**: Keep current `init_props`. Watch early boot logcat/getprop on device for `dalvik.vm.heapsize` and `ro.apex.updatable` to confirm runtime values.

---

## 2. Startup Services & Waits

Dumped 149 `.rc` files from `/system/etc/init`, `/system/etc/init/hw`, `/system/etc/init/config`, `/system/system_ext/etc/init`, `/system/product/etc/init`, `/init.container.rc`, and `/init.environ.rc`.

### `wait_for_prop` (9 total — **all 9 already in `init_strip_waits`**)
- `/system/etc/init/kcmdlinectrl.rc:21`: `wait_for_prop kcmdline.loaded 1`
- `/system/etc/init/kcmdlinemodprobe.rc:25`: `wait_for_prop init.svc.kcmdlinemodprobe "stopped"`
- `/system/etc/init/mtectrl.rc:25`: `wait_for_prop arm64.memtag.bootctl_loaded 1`
- `/system/etc/init/netbpfload.rc:53`: `wait_for_prop bpf.progs_loaded 1`
- `/system/etc/init/hw/init.rc:1222`: `wait_for_prop ro.casefolding.adjusted 1`
- `/system/etc/init/hw/init.rc:1288`: `wait_for_prop apexd.status activated`
- `/system/etc/init/hw/init.rc:1291`: `wait_for_prop keystore.module_hash.sent true`
- `/system/etc/init/hw/init.rc:1328`: `wait_for_prop odsign.key.done 1`
- `/system/etc/init/hw/init.rc:1373`: `wait_for_prop odsign.verification.done 1`

### `wait` (2 total — charger mode only)
- `/system/etc/init/init.sec-charger.rc:3`: `wait /dev/block/by-name/sec_efs` (`on charger`)
- `/system/etc/init/init.sec-charger.rc:66`: `wait /dev/block/by-name/cache` (`on charger`)

### `critical` / `reboot_on_failure`
- **0** `critical` services and **0** `reboot_on_failure` directives found across all 149 `.rc` files (only `shutdown critical` on standard AOSP services).

### Non-disabled, non-oneshot Samsung/QTI services (potential crash-loopers)
| File | Service | Class | Risk |
|---|---|---|---|
| `init.rilchip.qcom.rc` | `vendor.atfwd /vendor/bin/ATFWD-daemon` | `late_start` | Binary missing on Waydroid vendor |
| `init.rilchip.qcom.rc` | `SMD-daemon /system/bin/smdexe` | `main` | No QTI modem |
| `init.rilcommon.rc` | `at_distributor /system/bin/at_distributor` | `late_start` | No modem |
| `init.rilcommon.rc` | `DR-daemon /system/bin/ddexe` | `main` | No modem |
| `init.rilcommon.rc` | `BCS-daemon /system/bin/connfwexe` | `main` | No modem |
| `imsd.rc` | `imsd /system/bin/imsd` | `main` | No IMS/RIL |
| `perfmond.rc` | `perfmond /system/bin/perfmond` | `core` | Missing Samsung sysfs/perf nodes |
| `spqr_service.rc` | `spqr_service /system/bin/spqr_service` | `main` | Samsung telemetry |
| `perfservice.rc` | `vendor.perfservice /system_ext/bin/perfservice` | `main` | QTI perf HAL absent |
| `vendor.qti.qccsyshal_aidl-service.rc` | `qccsyshal_aidl-service` | `hal` | QTI telemetry HAL absent |
| `dualdard.rc` | `dualdard /system/bin/dualdard` | (none) | Runs as `vendor_knoxcore` |
| `ztd.rc` | `ztd /system/bin/ztd` | (none) | Samsung ZTD daemon |

### Installed APKs vs `oneui.disable_packages`
In `strategies/rom-profiles.json`, the following entries do **not** have corresponding APK directories in this ShortGSI image (kept harmlessly for stock/full OneUI): `lool`, `kgclient`, `knox.sc`, `knox.cloudmdm.smdms`, `spay`, `spayfw`, `samsungpass`, `samsungpassautofill`, `mdm`, `voc`.

Present APKs/priv-apps that are **candidates to disable** if they crash-loop during boot:
- **Security / Knox / Key**: `KmxService`, `SkpmAgent`, `SKMSAgent`, `SamsungSeAgent`, `SecurityClient`, `Securitybrief`, `ContainerService`, `SVCAgent`, `DrmBigdata`, `DigitalKey`
- **Telephony / IMS / QTI**: `imsservice`, `ImsSettings`, `EpdgService`, `EuiccService`, `EuiccGoogle`, `NrsaEntitlement`, `UnifiedWFC`, `UnifiedTetheringProvision`, `SimAgent`, `CarrierDefaultApp`, `com.qualcomm.location`, `com.qualcomm.qti.services.systemhelper`, `QCC`, `QdcmFF`, `MoseyApp`
- **AI / Background / Telemetry**: `RubinVersion39`, `SamsungAiCore`, `AICore`, `QaiorScreenUnderstandingService`, `screenunderstanding`, `MhsAiService`, `WifiAiService`, `WifiIntelligence`, `FotaAgent`, `OdaAgent`, `SIAAgent`, `GalaxyBetaService`, `WarrantyCare`, `PayNow`, `SPPPushClient`

---

## 3. Partitions & Read-Only Dex Checks

`tawcroot/src/syscalls_fs.c:1258-1281` covers `/system/`, `/system_ext/`, `/product/`, `/vendor/`, `/apex/`, `/my_`, `/odm/`, `/oem/`, `/prism/`, `/optics/`, `/omr/`, `/efs/`, `/vendor_dlkm/`, `/odm_dlkm/`, `/system_dlkm/`.

- `/prism`, `/optics`, `/omr`, `/system_dlkm`, `/system/hidden`, `/system/preload`, `/system/saiv` are **empty** in `oneui95/system.img`.
- `/odm` contains subdirectories (`apex`, `app`, `bin`, `etc`, `firmware`, `framework`, `lib`, `lib64`, `overlay`, `priv-app`, `usr`), with `app/`, `priv-app/`, `framework/`, `apex/` all empty.
- `/system/vendor_overlay/34` contains only `etc/`.
- `/system/etc/init/hw/init.rc` creates `/efs/sec_efs`, `/efs/rtts`, `/efs/ssm`, `/efs/Battery`, `/efs/Battery/qi_digests`. Currently only `access(W_OK)` checks the prefix list, so `mkdir` is unaffected.

---

## 4. Tethering APEX & `netd` Patch Sites

All extracted ELF binaries have `align=0x4000` (16KB) and `vaddr - file_offset == 0x0`.

### Verified existing OneUI 9.5 patches (all **MATCH** in `rootless_prep.cpp:1741-1758`)
- `libservice-connectivity.so @ 0xbd2c`: `00 0a 00 54` (ClatCoordinator JNI_OnLoad abort)
- `libservice-connectivity.so @ 0xf340`: `e8 01 00 35` (LocalNet GetRingbuf)
- `libservice-connectivity.so @ 0x11ea0`: `88 0a 00 35` (Loopback GetPoller)
- `libnet_utils_device_common_bpfjni.so @ 0x8624`: `41 0a 00 54` (BpfMap JNI KeySize)
- `libnet_utils_device_common_bpfjni.so @ 0x86c0`: `c1 05 00 54` (BpfMap JNI ValueSize)

### Already safe (no patch needed)
- `libnetd_updatable.so`: `libnetd_updatable_init` at `0x128c0` is already `mov w0, #0; ret` (`00 00 80 52 c0 03 5f d6`).

### **New** patch sites derived (not applied to `rootless_prep.cpp`)
1. **`/system/bin/netd`** — `Controllers::init()` exit branches (NOP to `1f 20 03 d5`):
   - `0xb5cbc`: `60 40 00 35` (`cbnz w0, 0xb64c8` → `exit(1)`, BandwidthController)
   - `0xb5cd0`: `a0 40 00 35` (`cbnz w0, 0xb64e4` → `exit(2)`, RouteController)
   - `0xb5d18`: `a0 3f 00 35` (`cbnz w0, 0xb650c` → `exit(3)`, XfrmController)
2. **`/apex/com.android.tethering/lib64/libnet_utils_device_common_bpfjni.so`** — `F_OFD_SETLK` (`mov w1, #0x25`):
   - `0x8a6c`: `75 17 00 94` (`bl fcntl@plt`) → `00 00 80 52` (`mov w0, #0`) if `F_OFD_SETLK` fails on stub BPF memfds.

### Watch on device
- `libnetd_resolv.so`: contains `FATAL: init.svc.mdnsd_netbpfload=stopped, yet !mainlineNetBpfLoadDone` (`0xfb184`, `DnsBpfHelper.cpp`) and references `/sys/fs/bpf/netd_shared/map_netd_configuration_map` (`0xfa738`, `0xfb044`).
- `libnetd_updatable.so`: same `FATAL` string at `0x2b2f`.
- `libnetworkstats.so`: references `map_netd_configuration_map` (`0x29270`) and has 49 `bl <abort@plt>` sites (no `abortOnMismatch` symbol name); check tombstones on boot if network stats aborts.

---

## 5. GPU YUV / YV12 ColorBuffer Risk

Samsung apps in `oneui95/system.img` likely to allocate YUV/YV12/camera/wallpaper surfaces during or shortly after boot:
- **Camera / scan / video**: `MotionPhoto`, `SingleTakeService`, `VideoScan`, `OneScan`, `VexScanner`, `DeviceAsWebcam`
- **Wallpaper / AOD / Lockscreen**: `LiveWallpapersPicker`, `SpriteWallpaper`, `DynamicLockscreen`, `AiWallpaper`, `AODService_v80`, `WallpaperCropper`, `DressRoom`
- **Media / Continuity**: `CMHProvider`, `SecMediaProvider`, `MultiControl`, `StorageShare`, `HWResourceShare`

If gfxstream YUV rejection is insufficient, disable `DeviceAsWebcam`, `MotionPhoto`, `SingleTakeService`, `VideoScan`, `AiWallpaper`, `SpriteWallpaper`, `DynamicLockscreen`, `AODService_v80` first.

---

## 6. SELinux, APEX Flattening, 16KB Alignment

- **APEX flattening**: `/system/apex` contains 50 `.apex` files including Samsung-specific `.signed.apex`/`_signed.apex` (`com.samsung.android.lifeguard.signed.apex`, `com.samsung.android.media.extractor_signed.apex`, `com.samsung.android.media.imagecodec.system.signed.apex`, `com.samsung.android.media.swcodec.system.signed.apex`, `com.samsung.android.mediacontextanalyzer_signed.apex`, `com.samsung.android.shell.apex`, `com.samsung.android.spqr.apex`) and `*_compressed.apex`. `apex_flatten.cpp` parses `apex_manifest.pb` field 1 (`manifest_name`) and handles both EROFS and ext4 payloads, so all Samsung and compressed APEXes flatten to canonical names without changes.
- **SELinux**: `system.img` ships `.cil` policies (`plat_sepolicy.cil` 3.4 MB, `system_ext_sepolicy.cil` 836 KB, `product_sepolicy.cil` 401 KB) with no precompiled policy. `vendor.img` specifies `plat_sepolicy_vers.txt=202504` and `genfs_labels_version.txt=202504`; `system.img` includes matching `mapping/202504.cil`, `202504.compat.cil`, and `plat_sepolicy_genfs_202504.cil`.
- **16KB alignment**: All 7 inspected binaries (`init`, `netd`, `libservice-connectivity.so`, `libnet_utils_device_common_bpfjni.so`, `libnetd_updatable.so`, `libnetd_resolv.so`, `libnetworkstats.so`) are 16KB-aligned (`align=0x4000`).

---

## 7. Box Config

- `boxes/oneui95.box.json` exists (`id: "oneui95-a17"`, `androidVersion: "17"`, `apiLevel: 37`, `status: "device-testing"`), pairing `m3q_oneui9.5_17.img` with `lineage-23.2-20260313-MAINLINE-waydroid_arm64-vendor.zip`.
- `boxVersion: 1` does not encode `ram_mb`, `graphics`, or `boot_timeout`; pass them on helper `start` (recommended: `ram_mb=4096 width=568 height=1280 dpi=220 refresh=60 graphics=gfxstream boot_timeout=1800`).

---

## 8. Applied `oneui` Profile Updates (`strategies/rom-profiles.json`)

Verified directly against `/tmp/boxes/oneui95/system.img` and `/tmp/boxes/oneui95/vendor.img` via `/opt/homebrew/opt/e2fsprogs/sbin/debugfs` (151 `.rc` files scanned; exact `AndroidManifest.xml` package names extracted from APKs).

### `init_disable_services` (12/12 verified present, non-disabled, non-oneshot)
Added top-level `init_disable_services` array to `profiles.oneui` (supported by Slice C parser in `rootless_profile.cpp:311`):
- `vendor.atfwd` (`/system/etc/init/init.rilchip.qcom.rc:18`, `class late_start` — `/bin/ATFWD-daemon` confirmed absent in `vendor.img`)
- `SMD-daemon` (`/system/etc/init/init.rilchip.qcom.rc:13`, `class main`)
- `at_distributor` (`/system/etc/init/init.rilcommon.rc:14`, `class late_start`)
- `DR-daemon` (`/system/etc/init/init.rilcommon.rc:19`, `class main`)
- `BCS-daemon` (`/system/etc/init/init.rilcommon.rc:24`, `class main`)
- `imsd` (`/system/etc/init/imsd.rc:1`, `class main`)
- `perfmond` (`/system/etc/init/perfmond.rc:1`, `class core`)
- `spqr_service` (`/system/etc/init/spqr_service.rc:10`, `class main`)
- `vendor.perfservice` (`/system/system_ext/etc/init/perfservice.rc:7`, `class main` — `/bin/perfservice` confirmed absent in `vendor.img`)
- `qccsyshal_aidl-service` (`/system/system_ext/etc/init/vendor.qti.qccsyshal_aidl-service.rc:49`, `class hal`)
- `dualdard` (`/system/etc/init/dualdard.rc:2`, no class)
- `ztd` (`/system/etc/init/ztd.rc:2`, no class)

### `init_strip_waits` & `init_props`
- All 9 `wait_for_prop` directives found across all 151 `.rc` files match the existing 9 entries in `init_strip_waits` and `waits.init_strip_waits` (no extras added).
- Kept `init_props` (`ro.apex.updatable=false`, `dalvik.vm.heapsize=512m`, `ro.casefolding.adjusted=1`); no additional props justified offline.

### `disable_packages` (38 verified present packages)
`rootless_instance.cpp:646` executes `pm disable-user <pkg>`, so entries must be exact `AndroidManifest.xml` package names.

- **Removed stale/absent entries (11)**: `com.qti.phone`, `com.qualcomm.qti.telephonyservice`, `com.samsung.android.lool`, `com.samsung.android.kgclient`, `com.sec.enterprise.knox.cloudmdm.smdms`, `com.samsung.android.spay`, `com.samsung.android.spayfw`, `com.samsung.android.samsungpass`, `com.samsung.android.samsungpassautofill`, `com.samsung.android.mdm`, `com.samsung.android.voc`.
- **Kept verified present entries (2)**:
  - `com.android.phone` (`/system/priv-app/TeleService`) — kept consistent across all profiles for modem-less Waydroid.
  - `com.samsung.android.knox.sc` (`/system/priv-app/SecurityClient`) — **correction** to Section 2 directory-name check: manifest package name IS `com.samsung.android.knox.sc`.
- **Added verified present Knox / Security / Key (9)**: `com.samsung.android.kmxservice` (`KmxService`), `com.samsung.android.skpm.agent` (`SkpmAgent`), `com.skms.android.agent` (`SKMSAgent`), `com.samsung.android.ese` (`SamsungSeAgent`), `com.samsung.android.securitybrief` (`Securitybrief`), `com.samsung.android.container` (`ContainerService`), `com.samsung.android.svcagent` (`SVCAgent`), `com.samsung.drm` (`DrmBigdata`), `com.samsung.android.dkey` (`DigitalKey`).
- **Added verified present IMS / eUICC / QTI / Carrier (13)**: `com.sec.imsservice` (`imsservice`), `com.samsung.advp.imssettings` (`ImsSettings`), `com.sec.epdg` (`EpdgService`), `com.samsung.euicc` (`EuiccService`), `com.google.android.euicc` (`EuiccGoogle`), `com.sec.nrsaentitlement` (`NrsaEntitlement`), `com.sec.unifiedwfc` (`UnifiedWFC`), `com.samsung.unifiedtp` (`UnifiedTetheringProvision`), `com.samsung.android.simagent` (`SimAgent`), `com.qualcomm.location` (`com.qualcomm.location`), `com.qualcomm.qti.services.systemhelper` (`com.qualcomm.qti.services.systemhelper`), `com.qti.qcc` (`QCC`), `com.qti.snapdragon.qdcm_ff` (`QdcmFF`).
- **Added verified present AI / Background / Telemetry / Update (14)**: `com.samsung.android.rubin.app` (`RubinVersion39`), `com.samsung.android.aicore` (`SamsungAiCore` / `AICore`), `com.qualcomm.qaior.screen_understanding` (`QaiorScreenUnderstandingService`), `com.qualcomm.qaior.screen_understanding.sample_app` (`screenunderstanding`), `com.samsung.android.mhs.ai` (`MhsAiService`), `com.samsung.android.wifi.ai` (`WifiAiService`), `com.samsung.android.wifi.intelligence` (`WifiIntelligence`), `com.wssyncmldm` (`FotaAgent`), `com.samsung.oda.agent` (`OdaAgent`), `com.samsung.android.sia` (`SIAAgent`), `com.samsung.galaxybetaservice` (`GalaxyBetaService`), `com.samsung.android.warrantycare` (`WarrantyCare`), `com.samsung.android.app.paynow` (`PayNow`), `com.sec.spp.push` (`SPPPushClient`).

### XDA Thread Quirks & Deferred Runtime Checks
- **Quick Share soft reboot**: Quick Share (`sharelive`) is **not present** in this ShortGSI image. `HWResourceShare` (`com.samsung.android.hwresourceshare`) and `StorageShare` (`com.samsung.android.hwresourceshare.storage`) exist and are left enabled pending runtime logs.
- **Galaxy Store broken**: Not present in this debloated ShortGSI image (`samsungapps` absent).
- **Face Unlock broken**: `FaceService` (`com.samsung.faceservice`) and `smartfaceservice` (`com.samsung.android.smartface`) exist; left enabled pending runtime verification so keyguard/BiometricSetting behavior is not prematurely broken.
- **Camera**: Reported working with MIUI/HyperOS camera on device ports (not applicable to offline bring-up).
- **First boot duration**: Expect several minutes on first boot (use `boot_timeout=1800`).
- **Brightness**: Verify backlight/brightness control behavior at runtime after boot.
- **Other deferred candidates**: `com.android.carrierdefaultapp` (`CarrierDefaultApp`) and `com.google.android.mosey` (`MoseyApp`) left enabled unless runtime logs show crash loops.
- **P0/P2 items**: `netd` / `bpfjni` offsets (Section 4) and `dalvik.vm.heapsize` / `ro.apex.updatable` runtime `getprop` confirmation (Section 1) remain for device-side verification.

---

## 9. Follow-Up Audit: Location, Camera, Quick Share, Face Unlock & Setup/Launcher Safety

Inspected `/tmp/boxes/oneui95/vendor.img` (`/etc/init`, `/bin/hw`, `/etc/vintf/manifest*`) and `/tmp/boxes/oneui95/system.img` APK manifests.

### Hardware/HAL Gaps & Deferred Rootless Requirements
- **Location / GNSS**: `vendor.img` ships **no** `android.hardware.gnss` HAL (absent from `/bin/hw`, `/etc/init`, and `/etc/vintf/manifest.xml`). `system.img` has `FusedLocation`, `NSFusedLocation_v6.0` (SamsungLocationSDK 6.5.13), `NfwLocationPrivacy`, and `com.qualcomm.location` (`PERSISTENT`, kept disabled to avoid crash-loops without a QTI/GNSS HAL). Deferred requirement: host-bridged or stub GNSS HAL if location is needed.
- **Camera**: `vendor.img` ships **only** `android.hardware.camera.provider@2.7-external-service` (`@2.7::ICameraProvider/external/0` — external webcam/USB provider only, no internal camera2 HAL). `system.img` contains no Samsung Camera APK (only `DeviceAsWebcam`). Deferred requirement: bridged camera provider HAL plus compatible camera APK (XDA ports report MIUI/HyperOS camera works on physical devices).
- **Quick Share**: `com.samsung.android.app.sharelive` is **absent** from this ShortGSI image (no UWB HAL in `vendor.img` either). `HWResourceShare` (`com.samsung.android.hwresourceshare`) and `StorageShare` (`com.samsung.android.hwresourceshare.storage`) exist and reference `com.samsung.android.sharelive.permission.REQUEST_CANCEL_PROTOCOL_X`; both are left **enabled** and deferred pending runtime soft-reboot logs. No Quick Share package was added to `disable_packages`.
- **Face Unlock / Biometrics**: `vendor.img` ships **no** `android.hardware.biometrics.face` or `fingerprint` HAL. `system.img` has `BiometricSetting`, `FaceService` (`com.samsung.faceservice`), and `smartfaceservice` (`com.samsung.android.smartface`). Left enabled to avoid breaking keyguard/`BiometricSetting` on first boot; Face Unlock cannot function without a vendor biometric face HAL.

### First-Boot Setup & Launcher Manifest Audit (Pruned 10 Risky Disables)
Checked `AndroidManifest.xml` attributes (`persistent`, `coreApp`, `directBootAware`, `sharedUserId`, `HOME`/`SETUP` intent filters) on all 38 previously disabled packages and scanned `SecSetupWizard_Global`, `SetupWizard`, `TouchWizHome_2017`, and `SystemUI` manifests for references:

- **Pruned (10)**:
  - `com.google.android.euicc` — `DIRECTBOOT`, referenced by `SecSetupWizard_Global` (`PROVISION_EMBEDDED_SUBSCRIPTION`, `SETUP_WIZARD_FINISHED`).
  - `com.samsung.euicc` — `DIRECTBOOT UID=android.uid.system` (deferred to runtime).
  - `com.samsung.android.aicore` (`SamsungAiCore`) — referenced by both `TouchWizHome_2017` launcher and `SystemUI`. *(Correction to Section 8: `/system/product/priv-app/AICore` is `com.google.android.aicore`, not `com.samsung.android.aicore`.)*
  - `com.samsung.android.rubin.app` — referenced by `TouchWizHome_2017` launcher.
  - `com.sec.imsservice` — `PERSISTENT COREAPP DIRECTBOOT UID=android.uid.system`, referenced by `SystemUI` (`imsd` daemon is already neutralized via `init_disable_services`).
  - `com.sec.epdg` — `COREAPP DIRECTBOOT UID=android.uid.system`.
  - `com.samsung.advp.imssettings` — `COREAPP`.
  - `com.samsung.android.container` — `COREAPP DIRECTBOOT`.
  - `com.samsung.android.svcagent` — `DIRECTBOOT UID=android.uid.system`, `SETUPWIZARD_COMPLETE` listener. *(Later re-added in `7b76083` after crashing on-device with `StringIndexOutOfBoundsException`.)*
  - `com.qualcomm.qti.services.systemhelper` — `PERSISTENT UID=android.uid.system`, declares `android.intent.category.HOME`.
- **Verified safe to keep (28 total)**:
  - `com.android.phone` remains disabled (repo-wide convention across all profiles for modem-less Waydroid; `PERSISTENT COREAPP DIRECTBOOT UID=android.uid.phone` noted).
  - `com.samsung.android.knox.sc` (`SecurityClient`) is `UID=android.uid.ker`, non-`persistent`, non-`coreApp`, non-`directBootAware`, with no `HOME`/`SETUP` filters or references from SetupWizard/Launcher/SystemUI — safe to keep disabled.
  - `com.qualcomm.location` (`PERSISTENT`) and `com.qti.qcc` (`PERSISTENT DIRECTBOOT`) kept disabled to prevent crash-loops without GNSS/QTI HALs.
  - Remaining 24 Knox/IMS-ancillary/AI/telemetry/OTA packages are non-`coreApp`, non-`persistent`, and unreferenced by SetupWizard/Launcher/SystemUI.

---

## 10. On-Device Bring-Up Log (2026-12-24, `build-169` → `build-171`+)

**Milestone reached (`a8be75f`, `build-171`)**: `sys.boot_completed=1`, `SecSetupWizard` focused on Xiaomi 15. Clean-instance Definition-of-Done re-verification (`docs/bringup-rigor.md`) is still pending.

Full symptom / root-cause / fix / verification table lives in `notes/rom-all-fixes.md`. Summary of on-device fixes landed after the offline audit above:

- **Rootfs symlinks (`dcbb0cc`)**: relativize absolute symlinks in `rootless_prep.cpp`.
- **`netd` Samsung BPF maps + `Controllers::init` skip (`dcbb0cc`, `2b93369`, `8413424`, `9a3510b`, `2ab76f6`)**: typed `ape_uid_dest6_map`, `ape_uid_dest_map`, `oem_uid_owner_map`, `l4s_*`, `semSmartHS_mbb_*` in `tawcroot/src/syscalls_control.c`; added `netd` + `bpfjni` guards and early-return patch in `strategies/patch-packs/oneui95.json`.
- **Zygote `--abi-list` mismatch (`79c278b`, `86961df`)**: replace existing `--abi-list=` value in `init.zygote64.rc` to match rewritten `ro.product.cpu.abilist=arm64-v8a` (verified on-device).
- **Vulkan ICD path (`79c278b`)**: copy `libvine_vk_gfxstream.so` to `/vendor/lib64/vulkan.gfxstream.so` (fallback when `/linkerconfig/ld.config.txt` is absent).
- **ANGLE `bresenhamLineRasterization` (`79c278b`)**: set `debug.angle.feature_overrides_disabled=bresenhamLineRasterization` in `rootless_rc()`.
- **SurfaceFlinger `interface aidl SurfaceFlingerAIDL` + lib path (`86961df`, reverted in `a8be75f`)**: the `surfaceflinger.rc` edit was unrelated to the real `init` stall and removed; manual SF launches need `/system_ext/lib64` on `LD_LIBRARY_PATH` and `vine-rootless.rc` env vars.
- **`hwcomposer.waydroid.so` null-handle patch (`86961df`, `a8be75f`, `99ec32d`, `af98291`)**: patched `create_android_wl_buffer()` (fixed branch offset in `a8be75f`; expected md5 `dec449e633b4304217c91ec3a2eb86e4`; golden-tested + verified on-device).
- **`init` `class_start hal` stall (`a8be75f`)**: `drop_keychords()` removes `keycodes` (e.g. `dumpstate.rc`) so `init` no longer blocks opening `/dev/input/wl_keyboard_events`; dropped undeclared `allocator@3.0::`/`@4.0::` from VINTF manifest; stubbed Samsung fs netlink `proto 28` (`NETLINK_SEC_FS_PROTO`) in `tawcroot/src/syscalls_socket.c` (verified boot milestone; `vold` post-stub loop needs re-check).
- **Missing `audio_effects.xml` libs (`215ea3a`)**: `sanitize_audio_effects_config()` strips missing effect `.so` entries.
- **Post-boot package disables (`3200404`, `7b76083`)**: `com.google.android.gms` (`No apex package name found`), `com.android.bluetooth` (`Could not open Gatt server` even after `CLOCK_*_ALARM` timerfd fallback `3b33587`), `com.samsung.android.svcagent` (`StringIndexOutOfBoundsException`). Total `oneui.disable_packages` is now **31** (28 pre-boot safe + 3 crash-loop disables).
- **Display override (`9d27144`)**: `oneui` sets `override_below_width: 0` (native `1200x2670` works; `568x1280` → `1080` caused partial draw) and resets stale `wm size`/`density`.
- **Settings crash, browser allow-list, bridge busy loop (`b82abd9`)**: `is_expressive_design_enabled=0` fixes Developer options `InflateException`; `FossBrowser.apk` installed once via `pm install -r` (bypasses OneUI system allow-list); `vine_host_bridge` calls `listen()` on `vine_dial` socket (stops `POLLHUP` CPU spin) and drops `persist.*` sensor/location mirrors.
- **NetworkStack `NETLINK_GENERIC` stub (`3f95cf9`)**: added in `tawcroot/src/netemu.c` (built, unverified on-device).

### Open Gaps (Unverified / Deferred)

- Location/GNSS, Sensors, Telephony, Camera (after `85cc0f6`, gated behind `debug/experimental_hals`), Quick Share, Face Unlock/Biometrics, NetworkStack + `vold` re-verification on a fresh boot, and rootless snapshots/COW (deferred). See `notes/rom-all-fixes.md` §4.
