# anYemu Rootless ROM Bring-Up Log — All Blockers, Fixes & Open Gaps

Last updated: 2026-12-24.
Scope: Android 16/17 OEM GSIs under anYemu `tawcroot` rootless engine — **OneUI 9.5** (`CP4A.261205.008`, Android 17), **OriginOS 16** (`V2505A` AxisGSI), and shared generic/ColorOS 17 prerequisites.

Verification labels used below:
- **Verified on-device**: observed passing on the Xiaomi 15 test device.
- **Built / golden-tested**: compiled and covered by hosted tests (`99ec32d`), not yet re-verified on a clean instance rebuild.
- **Unverified**: code committed or offline-validated only; needs live on-device confirmation.

---

## 1. OneUI 9.5 (`CP4A.261205.008`, Android 17) — Blockers & Fixes

Milestone reached (`a8be75f`, build-171): `sys.boot_completed=1`, `SecSetupWizard` focused, Settings usable after post-boot fixes. Clean-instance full Definition-of-Done check (`docs/bringup-rigor.md`) is **unverified** (fold-in boxes unchecked).

| # | Blocker | Symptom | Root Cause | Fix | Where in Code / Commit | Status |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Rootfs absolute symlinks | Broken guest links during rootless prep/execution | Extracted rootfs contains absolute symlinks that resolve against the host root instead of guest rootfs | Relativize absolute symlinks inside the rootfs during prep | `app/src/main/cpp/rootless/rootless_prep.cpp` (`dcbb0cc`) | Built; unverified standalone on clean rebuild |
| 2 | `netd` Samsung BPF maps + `Controllers::init` | `netd` aborts/exits during `SemApeController::initMaps()` / L4s / MBB controller init under stub BPF | Stub BPF map metadata mismatched Samsung/QTI map key/value sizes; `Controllers::init` also calls into unsupported Samsung/QTI BPF maps | Type stub maps in `tawcroot`: `ape_uid_dest6_map` `{1,2,1,0}` (`BpfMapRO<ushort,uchar>`), `ape_uid_dest_map` `{1,4,1,0}`, `oem_uid_owner_map` `{1,4,8,0}`, `l4s_accecn_ce_map` `{1,4,4,0}`, `l4s_rt_uid_map` `{1,4,1,0}`, `semSmartHS_mbb_mac_gpause_map` `{1,4,8,0}`, `semSmartHS_mbb_mac_total_map` `{1,4,8,0}`, `semSmartHS_mbb_ip_priority_map` `{11,16,1,0}`, `semSmartHS_mbb_*` `{1,8,8,0}`. Also patch `/system/bin/netd` (`Controllers::init` early `return true` at `0xb5c94` + NOP 3 `cbnz w0` exit branches at `0xb5cbc`, `0xb5cd0`, `0xb5d18`) and guard tethering APEX `libservice-connectivity.so` / `libnet_utils_device_common_bpfjni.so` | `tawcroot/src/syscalls_control.c` (`dcbb0cc`, `2b93369`, `8413424`, `9a3510b`); `strategies/patch-packs/oneui95.json` (`2ab76f6`, `9a3510b`) | Verified patch offsets on `CP4A.261205.008`; full clean-instance re-test unverified |
| 3 | Zygote `--abi-list` mismatch | `system_server` crashes/loops ~50k/s: `Failed to connect to Zygote through socket zygote_secondary` (ENOENT) | `init.zygote64.rc` already passed `--abi-list=arm64-v8a,armeabi-v7a,armeabi` while prep rewrote `ro.product.cpu.abilist=arm64-v8a`; Android 17 `ZygoteInit.forkSystemServer` calls `hasSecondZygote(--abi-list)` and mismatches | Rewrite `*.cpu.abilist`/`*.cpu.abilist32` and **replace** any existing `--abi-list=` value (not only append when missing) in `init.zygote64.rc` when no `zygote64_32` exists | `app/src/main/cpp/rootless/rootless_prep.cpp` (~line 1484) (`79c278b`, `86961df`) | Verified on-device (`system_server` boots & runs) |
| 4 | Vulkan ICD path | Vulkan ICD fails to load under A17 `libvulkan` | Without generated `/linkerconfig/ld.config.txt`, `android_load_sphal_library("vulkan.gfxstream.so")` falls back to default namespace searching `/vendor/lib64`, not `/vendor/lib64/hw` | Copy `libvine_vk_gfxstream.so` to `/vendor/lib64/vulkan.gfxstream.so` in addition to `/vendor/lib64/hw/` | `app/src/main/cpp/rootless/rootless_prep.cpp` (~line 2094) (`79c278b`) | Built; unverified standalone vs combined boot |
| 5 | ANGLE `bresenhamLineRasterization` | SurfaceFlinger aborts before drawing (`VK_ERROR_EXTENSION_NOT_PRESENT` at `vkCreateDevice`) | A17 ANGLE requests `VK_KHR_line_rasterization` when advertised; Mesa gfxstream advertises the KHR alias but rejects it at `vkCreateDevice` | Set `debug.angle.feature_overrides_disabled=bresenhamLineRasterization` in `rootless_rc()` | `app/src/main/cpp/rootless/rootless_prep.cpp` (~line 401) (`79c278b`) | Built; boot milestone passed with it |
| 6 | SurfaceFlinger `interface aidl SurfaceFlingerAIDL` + lib path/env | `system_server` looped `Waited one second for SurfaceFlingerAIDL`; manual SF failed to find `libdisplayconfig.system.qti.so` or hit ANGLE Vulkan error `-3` | Missing `/linkerconfig/ld.config.txt` omits `/system_ext/lib64` from linker search path; manual SF launch lacked `XDG_RUNTIME_DIR`, `WAYLAND_DISPLAY`, `VIRTGPU_KUMQUAT*` env from `vine-rootless.rc`. The `interface aidl SurfaceFlingerAIDL` rc edit was tested early (`86961df`) and later **reverted** (`a8be75f`) as unrelated to the actual `init` stall (blocker #8) | Run SF via `init` with `vine-rootless.rc` env (and `LD_LIBRARY_PATH` including `/system_ext/lib64` for manual runs). Keep `interface aidl SurfaceFlingerAIDL` removed from `rootless_prep.cpp` | `app/src/main/cpp/rootless/rootless_prep.cpp` (`86961df`, reverted in `a8be75f`); `continue.md` | Verified on-device via `init` once blocker #8 was fixed |
| 7 | `hwcomposer.waydroid.so` null-handle SIGSEGV | Early-boot SIGSEGV in `create_android_wl_buffer()` at `ldrsw x8, [x21, #8]` | Vendor Waydroid hwcomposer predates upstream null-handle guard (`android_hardware_waydroid` `b5f7e35`) when SF passes a null buffer handle | Binary-patch `create_android_wl_buffer`: replace `ldrsw x8,[x21,#8]` with `cbz x21, cave`; cave writes `str xzr,[x23]` (`sret=null`) and branches to restore epilogue. `a8be75f` fixed an off-by-4 branch offset bug from `86961df` (expected patched md5 `dec449e633b4304217c91ec3a2eb86e4` for this vendor build). `af98291` logs patch misses instead of discarding return value | `app/src/main/cpp/rootless/rootless_prep.cpp` (`patch_hwcomposer_null_handle`, ~line 1083) (`86961df`, `a8be75f`, `99ec32d`, `af98291`) | Verified on-device + golden-tested |
| 8 | `init` `class_start hal` stall + undeclared `allocator@4.0` + Samsung fs netlink | `init` stuck after `class_start hal`, never completes `class_start core`; pending control queue overflows with `ctl.interface_start aidl/SurfaceFlingerAIDL`. SF also hung in `GraphicBufferAllocator` (watchdog SIGSEGV on null `Scheduler`). `vold` `FsHandlerThread` spun at 193% CPU on netlink `EACCES` | (a) `init`'s keychord watcher (triggered by `keycodes` in `system/etc/init/dumpstate.rc`) blocks in `open(O_RDONLY)` on `/dev/input/wl_keyboard_events` FIFO created by hwcomposer; (b) VINTF manifest still declared `@4.0::IAllocator/default` while minigbm `allocator@4.0` is disabled; (c) Samsung fs netlink (`proto 28`) refused by host | (a) `drop_keychords()` strips `keycodes` lines from `.rc` files; (b) `drop_manifest_hal_fqnames()` removes undeclared `@3.0::`/`@4.0::` `android.hardware.graphics.allocator` entries; (c) stub `NETLINK_SEC_FS_PROTO` (`28`) in `socket()` fallback for init sessions (unconnected stubs accept `sendto`/`sendmsg`) | `app/src/main/cpp/rootless/rootless_prep.cpp` (`drop_keychords` lines 620/1585, VINTF drop ~line 1675); `tawcroot/src/syscalls_socket.c` (`NETLINK_SEC_FS_PROTO 28`, line 87) (`a8be75f`) | Keychord + allocator verified on-device (boot milestone) + golden-tested; `vold` loop post-stub needs re-check |
| 9 | Missing `audio_effects.xml` libraries | `audioserver` abort on missing effect `.so` libraries | Vendor/system `audio_effects.xml` references effect libraries not present in rootless image | `sanitize_audio_effects_config()` strips missing effect library entries across `/vendor`, `/system`, `/odm`, `/product`, `/system_ext` | `app/src/main/cpp/rootless/rootless_prep.cpp` (lines 1313, 1452) (`215ea3a`) | Built; unverified standalone on clean rebuild |
| 10 | Settings / Developer options crash | Opening Developer options throws `InflateException` | Vendor image sets `is_expressive_design_enabled=1`; SettingsLib expressive switch layouts require theme attributes missing from `SecPreferenceTheme` | Add `is_expressive_design_enabled=0` to `oneui` profile `init_props` | `strategies/rom-profiles.json` (`b82abd9`) | Committed; clean-boot re-test unverified |
| 11 | Display `wm size`/`density` partial draw | Partial draw / clipped UI at `568x1280` -> `1080` scaling (`BALANCED` preset) | Forced logical `wm size`/`density` override triggers broken scaling on OneUI (native `1200x2670` works) | Set `oneui` `display.override_below_width: 0`; issue `wm size reset` and `wm density reset` when profile does not request an override so stale overrides do not persist | `strategies/rom-profiles.json`, `app/src/main/cpp/rootless/rootless_instance.cpp` (lines 681–691) (`9d27144`) | Committed; note `vm_instances` DB should seed `NATIVE`/`HIGH` |
| 12 | GMS crash loop | `com.google.android.gms` crash loop at SetupWizard: `No apex package name found` | GMS expects APEX package metadata unavailable with flattened APEXes | Add `com.google.android.gms` to `oneui.disable_packages` (applied via `pm disable-user` post-boot) | `strategies/rom-profiles.json`, `app/src/main/cpp/rootless/rootless_instance.cpp` (lines 656–658) (`3200404`) | Verified on-device (disables loop) |
| 13 | Bundled browser missing (OneUI allow-list) | FOSS Browser placed as system app does not appear (`Package is not in allowed list`) | OneUI `PackageManager` rejects system apps outside its allow list | Install `FossBrowser.apk` as a user app post-boot via `pm install -r` once (guarded by `/data/misc/vine_browser_installed`); CI fetches `libvine_browser.so` before APK build | `app/src/main/cpp/rootless/rootless_instance.cpp` (lines 662–669) (`b82abd9`); CI (`2adad6b`) | Committed; unverified on clean rebuild |
| 14 | `vine_host_bridge` busy loop + `persist.*` mirrors | Bridge burns 1 full CPU core; dial clients cannot connect | Init's `vine_dial` socket was never `listen()`'d, returning `POLLHUP` forever in poll loop; sensor/location mirrors wrote `persist.*` props | Call `listen()` on `vine_dial` socket; stop using `persist.*` props for sensor/location mirrors | `app/src/main/cpp/rootless/vine_host_bridge.c` (lines 431–457) (`b82abd9`) | Committed; unverified on device after rebuild |
| 15 | NetworkStack `JNI_OnLoad` failure | `com.google.android.networkstack.process` dies with `JNI_ERR returned from JNI_OnLoad in libnetworkstackutilsjni.so` → `system_server` `Lost network stack` crash loop | `NETLINK_GENERIC` socket creation fails without kernel support | Stub `NETLINK_GENERIC` sockets in `netemu.c` so `genl` lookup returns `ENOENT` immediately | `tawcroot/src/netemu.c` (lines 82–84, 819, 828) (`3f95cf9`) | Built; unverified on device |
| 16 | Bluetooth `timerfd` `EPERM` (then GATT crash) | `com.android.bluetooth` aborts: `Alarm: cannot create timerfd: Operation not permitted` | `CLOCK_BOOTTIME_ALARM`/`REALTIME_ALARM` require `CAP_WAKE_ALARM` | `handle_timerfd_create` retries with non-alarm clock on `EPERM`; however, BT still crashed later with `Could not open Gatt server`, so it was disabled (Section 3) | `tawcroot/src/syscalls_control.c` (lines 595, 690) (`3b33587`); `strategies/rom-profiles.json` (`7b76083`) | `timerfd` built; BT still disabled due to GATT crash |

### Related Shared / ColorOS 17 Rootless Fixes (Active for All ROMs)

- Private mount namespaces on `unshare(CLONE_NEWNS)` for non-init processes: `691bd73` (verified on ColorOS 17 UI milestone).
- Precreate app data subdirs (fixes `system_server` SQLite `ENOENT` crashes): `a4a75fa` (verified on ColorOS 17).
- Restore `ENOENT` for empty BPF batch lookups (fixes `NetworkStats` watchdog spin): `e51b767`.
- Guest `iptables` shim under fake caps: `dddff9f`; `NETLINK_XFRM` stub: `4e7d199`; large `rtnetlink` `writev` cap: `ad6c7d1`, `7f7cd0f`, `ba6cffc`.
- `vine_apex_service` sets `partition="SYSTEM"` / infers per-APEX partition: `7aaf1f1`, `0b2c062`.
- Reject `VIRGL_FORMAT_YV12` in `gralloc_alloc`: `b649ec0`.
- Disable lockscreen via `locksettings` post-boot: `34830b7`; attach live `vinefb` even when status reset to `STOPPED`: `e408d4c`; default GPU accel on: `3c2a736`.
- Host bridge groundwork: `HostHardwareBridge` + `BatteryBridge` (`e1d3b61`, `4442d84`), `telephony.json` → `gsm.*` props (`eb993e4`), `sensors.json`/`location.json` parsing (`0c0eb5d`), host flashlight `torch.req` (`483d72d`), host stats notifier (`149ae40`).

---

## 2. OriginOS 16 (`V2505A` AxisGSI)

Status: **Offline-validated only — live on-device boot NOT yet performed.**
See `docs/originos-bringup.md` for box URLs, CI workflow (`boxes=originos`), and local packaging commands.

### Current Profile (`strategies/rom-profiles.json`)

- **`match`**: `["com.vivo.", "OriginOS", "vivo", "V2505A"]` (case-sensitive substring match via `has_match()` in `rootless_profile.cpp:315-324`).
- **`display`**: `logical_size: "1080x2400"`, `logical_density: 440`, `override_below_width: 720`, `refresh_hz: 0`.
- **`init_props`**: `ro.casefolding.adjusted=1`, `ro.apex.updatable=false`, `dalvik.vm.heapsize=512m`.
- **`init_strip_waits`** (9 A16/17 waits): `ro.casefolding.adjusted`, `apexd.status`, `keystore.module_hash.sent`, `odsign.key.done`, `odsign.verification.done`, `bpf.progs_loaded`, `kcmdline.loaded`, `arm64.memtag.bootctl_loaded`, `init.svc.kcmdlinemodprobe`.
- **`strategy`**: `gralloc: mapper4-passthrough`, `allocator: gralloc0-wrapped`, `audio: pulse-hal-7.1`.
- **`init_disable_services`**: none yet (`null`).
- **`disable_packages`** (3 conservative entries): `com.qti.phone`, `com.qualcomm.qti.telephonyservice`, `com.android.phone`. No `com.google.android.gms` or `com.vivo.*` disables added speculatively.
- **Generic prep fixes already active**: `drop_keychords()`, allocator VINTF fqname drop + rc disable, `sanitize_audio_effects_config()`, `vine_apex_service`, `apply_init_wait_strips_rootfs()`, conditional `wm size`/`density` reset (`9d27144`), zygote `--abi-list` rewrite, Vulkan ICD copy, ANGLE `bresenhamLineRasterization` override.

### What Remains to Boot & Quick Test Checklist

1. Package or download `factory-originos-*` `.vrom` (`boxes/originos.box.json`) and create a clean instance.
2. Run `ADB=/path/to/adb tools/probe.sh [DEVICE_SERIAL] [INSTANCE_ID]`.
3. Verify the 5 Definition-of-Done stages (`docs/bringup-rigor.md`):
   - `boot`: `init.svc.surfaceflinger=running`, `init.svc.zygote=running` (look for any Vivo-specific `wait_for_prop` or crashing OEM/vendor daemon for `init_disable_services`).
   - `boot_completed`: `sys.boot_completed=1`, `service.bootanim.exit=1`.
   - `launcher/SetupWizard focused`: valid `mCurrentFocus` in `dumpsys window`; check whether `override_below_width: 720` causes partial-draw scaling like OneUI 9.5 (if so, set to `0`).
   - `no new system_server crashes for 5 min`: inspect `rootless/data/system/dropbox` and `rootless/data/tombstones` for `com.google.android.gms` (`No apex package name found`), `com.android.bluetooth`, or `com.vivo.*` crash loops; also check if a Vivo-specific `netd` BPF patch pack is needed.
   - `bridge smoke`: verify `gsm.*` props and `dumpsys battery`.

---

## 3. What Stayed Disabled & Why

### OneUI `disable_packages` (31 total in `strategies/rom-profiles.json`)

- **Added after concrete runtime crashes (`docs/bringup-rigor.md`)**:
  - `com.google.android.gms` — `No apex package name found` crash loop at SetupWizard (`3200404`, 2026-12-24).
  - `com.android.bluetooth` — `Could not open Gatt server` crash after `timerfd` fix (`7b76083`, 2026-12-24).
  - `com.samsung.android.svcagent` — `StringIndexOutOfBoundsException` (`7b76083`, 2026-12-24).
- **28 pre-boot safe disables (verified absent of `COREAPP`/`HOME`/`SETUP` breakage by manifest audit, `c2e366f`)**:
  - Telephony/IMS/SIM: `com.android.phone`, `com.sec.nrsaentitlement`, `com.sec.unifiedwfc`, `com.samsung.unifiedtp`, `com.samsung.android.simagent`.
  - Knox/DRM/security hardware: `com.samsung.android.knox.sc`, `com.samsung.android.kmxservice`, `com.samsung.android.skpm.agent`, `com.skms.android.agent`, `com.samsung.android.ese`, `com.samsung.android.securitybrief`, `com.samsung.drm`, `com.samsung.android.dkey`.
  - QTI/location/AI daemons: `com.qualcomm.location` (`PERSISTENT`, no GNSS HAL), `com.qti.qcc`, `com.qti.snapdragon.qdcm_ff`, `com.qualcomm.qaior.screen_understanding`, `com.qualcomm.qaior.screen_understanding.sample_app`, `com.samsung.android.mhs.ai`, `com.samsung.android.wifi.ai`, `com.samsung.android.wifi.intelligence`.
  - OTA/marketing/push: `com.wssyncmldm`, `com.samsung.oda.agent`, `com.samsung.android.sia`, `com.samsung.galaxybetaservice`, `com.samsung.android.warrantycare`, `com.samsung.android.app.paynow`, `com.sec.spp.push`.
- **10 risky disables pruned** during manifest audit (`c2e366f`, see `notes/oneui95-bringup.md` §9) because they are `COREAPP` or referenced by SetupWizard/Launcher.

### OneUI `init_disable_services` (12 services)

`vendor.atfwd`, `SMD-daemon`, `at_distributor`, `DR-daemon`, `BCS-daemon`, `imsd`, `perfmond`, `spqr_service`, `vendor.perfservice`, `qccsyshal_aidl-service`, `dualdard`, `ztd` — Samsung/QTI modem, diagnostic, perf, or telemetry daemons lacking backing hardware/kernel support (`35fd58f`, verified non-disabled & non-oneshot in `notes/oneui95-bringup.md` §8).

### Disabled / Gated HALs & Features

- **Experimental Camera & Sensors HALs**: `3713ce7` builds them against in-tree binder headers, but installs them **only** under `debug/experimental_hals` (not enabled by default for clean boots).
- **Minigbm `allocator@4.0`**: disabled in `rootless_prep.cpp` (~line 1623–1630) and stripped from VINTF manifest (`a8be75f`) so SurfaceFlinger does not hang waiting for it.
- **ColorOS `com.google.android.gms`**: disabled in ColorOS profile (`6f34fd7`, missing `j$` desugar class crash loop).
- **OneUI `hwcomposer` vs `surfaceflinger.rc` edit**: `interface aidl SurfaceFlingerAIDL` rc edit was intentionally dropped (`a8be75f`).

---

## 4. Open Gaps & Deferred Items

- **Location / GNSS**: `oneui95` `vendor.img` ships no `android.hardware.gnss` HAL; `com.qualcomm.location` stays disabled. `vine_host_bridge` parses `location.json` (`0c0eb5d`), but no guest GNSS HAL consumes it yet. **Unverified / deferred.**
- **Sensors**: `vine_host_bridge` parses `sensors.json` (`0c0eb5d`) and an experimental guest sensors AIDL HAL exists (`3713ce7`), gated behind `debug/experimental_hals`. **Unverified on-device.**
- **Telephony**: `vine_host_bridge` mirrors `telephony.json` into `gsm.*` props (`eb993e4`) and has `--imei`/`--dial` design (`app/src/main/cpp/rootless/TELEPHONY_BRIDGE_DESIGN.md`, `215ea3a`), but `com.android.phone` remains disabled and no full RIL HAL is active. **Unverified end-to-end.**
- **Camera (after `85cc0f6`)**: `oneui95` `vendor.img` ships only external camera provider `@2.7-external-service` and no Samsung Camera APK. Latest commit `85cc0f6` (`CameraSession`, `buffer_copy`, `camera_metadata_builder`, `torch_control`, unit tests) implements host/guest camera provider scaffolding, gated behind `debug/experimental_hals`. **Live capture/preview in guest is unverified.**
- **Quick Share / Face Unlock / Biometrics**: `com.samsung.android.app.sharelive` is absent from the ShortGSI image (no UWB HAL); no `biometrics.face` or `fingerprint` HAL in `vendor.img`. Left enabled (`HWResourceShare`, `StorageShare`, `BiometricSetting`, `FaceService`) to avoid keyguard/setup breakage. **Deferred.**
- **NetworkStack & `vold` post-fix verification**: Confirm `NETLINK_GENERIC` stub (`3f95cf9`) resolves the `Lost network stack` crash loop and `NETLINK_SEC_FS_PROTO` stub (`a8be75f`) stops `vold` `FsHandlerThread` CPU spin on a fresh boot. **Unverified.**
- **Clean-instance fold-in**: `docs/bringup-rigor.md` fold-in checklist for `oneui`, `coloros`, and `nothing` is still unchecked; verify all committed fixes reproduce from a fresh instance with zero manual rootfs edits.
- **Snapshots / COW**: Not supported yet in rootless mode (see `docs/rootless.md:79,249`). **Deferred.**

---

## 5. DerpFest 17 (A17 GSI) camera + Bluetooth chain (2026-12-25)

Boot with the shared A17 Samsung-style vendor, `debug/experimental_hals` set, `build-238`:

1. cameraserver saw 0 devices → guest camera provider AIDL transaction codes were off
   (`getCameraDeviceInterface` / `getConcurrentCameraIds` / `notify` swapped). Fixed in `camera_provider_main.cpp`.
2. `Malformed camera metadata`: every out-of-line camera metadata entry needs 8-byte
   alignment and padded size (`DATA_ALIGNMENT`). Fixed in `camera_metadata_builder.cpp`.
3. `SensorService` abort `Event.h:699 ... Tag::data assertion` → AIDL rotation vector uses
   `EventPayload::Data { float[16] values }` (tag 10), not `Vec4`. Fixed in `sensor_engine.cpp`
   (keeps up to 16 sample values for rotation vector types 11 / 20). This abort crashed
   system_server every boot (looked like "display flicker").
4. CameraX NPE `CameraMetadataNative.getPhysicalCameraIds` (`Attempt to get length of null array`) →
   host camera advertises `LOGICAL_MULTI_CAMERA` (11) but the guest HAL has no
   `LOGICAL_MULTI_CAMERA_PHYSICAL_IDS`. Strip capability 11 in `camera_metadata_builder.cpp`.
5. Bluetooth: vendor `android.hardware.bluetooth@1.1-service.sim` (RootCanal, ASan) aborts on
   boot; without it system_server's GD HCI backend fatal-asserts (`hci_backend_hidl.cc:129`);
   removing `com.android.bluetooth` makes `BluetoothComponent.validateServiceInfo` fatal.
   Fix: new profile field `remove_features` (`rootless_profile.*`, `rootless_prep.cpp`)
   strips `<feature name="android.hardware.bluetooth"/>` lines from the guest permission XMLs;
   DerpFest profile also `init_disable_services: ["vendor.bluetooth-1-1"]`.
6. Black preview: host frames (1600x1200 YUV_420_888) were copied into every output buffer
   using the stream's own stride → `fill_output_buffer ... destination row stride too small
   for width`. Added `copy_yuv420_frame_scaled` / `copy_yuv420_to_rgba8888_scaled`
   (nearest-neighbour) and used them when `frame.width/height != stream.width/height`.

Also: `AHardwareBuffer_lock` on the guest IMPLEMENTATION_DEFINED buffer returns -38 and the
HAL falls back to mmap (works). The host `libvine_camera.so` daemon is single-connection
sequential; once a session wedges (`open_camera` timeouts), the whole daemon blocks in
`futex_wait_queue` — restart the instance to recover.
