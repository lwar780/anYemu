# Continue — anYemu: ColorOS 17 bring-up (2026-12-24)

## State at handoff (after build-138 + local hot-swap tests)
- Device: Xiaomi 15, adb `192.168.1.50:40799` (port rotates). Phone went AFK for ~30 min at 14:52 CST.
- Instance stopped cleanly before AFK. Instance id `ed608d26-e2ed-4cd7-a515-2a1db9700216`.
- Rootless helper was restarted from `/data/user/0/com.hexadecinull.vineos.debug/files/libtest` via
  `--libdir .../files/libtest` (hot-swap of locally built `libtawcroot.so`); the installed app's jniLibs
  were NOT replaced. A fresh APK from main will supersede this (normal helper path / lib dir).
- Repo main (local) has a batch of unpushed commits (this file + all ColorOS fixes below). Push to main →
  CI `Build Wayondroid APK` (~2 min) publishes next `build-*` release.

## What was fixed & verified (all in repo now)
1. **system_server OOM at 16MB heap** — ColorOS `my_product/build.prop` sets
   `dalvik.vm.heapgrowthlimit=384m` but omits `dalvik.vm.heapsize` (commented), so ART's 16MB default max
   clamped it. Fix: `strategies/rom-profiles.json` coloros `init_props` adds `dalvik.vm.heapsize=512m`.
   Verified: system_server boots.
2. **netd couldn't initialize iptables** (fake caps / no CAP_NET_ADMIN; `/proc/net/ip_tables*` EACCES).
   Fix: guest iptables shim (`app/src/main/cpp/rootless/iptables_shim.c`, provisioned to `/system/bin/iptables`
   by `rootless_prep.cpp`, backing up original). Implements netd's persistent
   `iptables-restore --noflush -w -v` protocol (`#PING` comment echo ACK) and minimal `-L`/`-S` listings.
3. **tawcroot netlink writev gap** — netd `NetlinkCommands::sendNetlinkRequest` (and SockDiag/Xfrm) use
   `writev()` on NETLINK_ROUTE stubs; netemu only hooked write/sendmsg. Fix: `TAWC_SYS_writev`,
   netemu gather/stream into scratch (`nl_write_guestv`), lazy dispatch. Large iovec lists (RouteController
   rule = 18 iov) handled via scratch (keep `NE_MAX_IOV=16` for stack frame limit).
4. **tawcroot NETLINK_XFRM stub** — netd `XfrmController::Init` opened NETLINK_XFRM → EACCES → exit(3).
   Fix: netemu creates stubs for NETLINK_XFRM (port flag bit `NE_PORT_XFRM`), ACKs requests.
5. **Waydroid composer@2.4-service crash loop** — `failed to get hwcomposer2 function 54` (HWC1 Waydroid
   module vs composer 2.4) → exits 1; its rc `onrestart restart surfaceflinger` killed SF every 5s.
   Fix in `rootless_prep.cpp`: add `disabled` to `vendor.hwcomposer-2-4` in
   `/vendor/etc/init/android.hardware.graphics.composer@2.4-service.rc`. SF uses composer@2.1.
6. **Waydroid hwcomposer `hwc_binder_thread` threadpool shrink race** — calls `configureRpcThreadpool(1,true)`
   after main configured 4 → vendor libhidlbase LOG_ALWAYS_FATAL `Binder threadpool cannot be shrunk after
   starting` → composer@2.1 SIGABRT (~uptime 2s). Fix in `rootless_prep.cpp`:
   `patch_hwcomposer_threadpool()` patches `mov w0,#1` → `mov w0,#4` before the unique BL to
   configureRpcThreadpool in `/vendor/lib64/hw/hwcomposer.waydroid.so` (pattern `20 00 80 52 21 00 80 52`
   + BL word; offset 0x3d5f4 in this vendor build). Verified composer+SF stable.
7. **Android 17 ClatCoordinator JNI_OnLoad BPF/APEX ownership check abort** — libservice-connectivity checks
   `/apex/com.android.tethering/bin/for-system*` uid/gid/SELinux and `/sys/fs/bpf/net_shared/*` mode/gid/context,
   aborts if they mismatch (they do under rootless). Fix: NOP `b.eq 0xc080` at 0xbf40 in
   `/apex/com.android.tethering/lib64/libservice-connectivity.so` (`00 0a 00 54` → NOP).
8. **BpfMap JNI KeySize/ValueSize checks** — `libandroid_net_connectivity_com_android_net_module_util_jni.so`
   offsets 0x4aac (`61 0a 00 54`) and 0x4b4c (`c1 05 00 54`) NOP'd (rootless_prep guarded patches).
9. **LocalNet / Loopback BPF ringbuf init aborts** — libservice-connectivity aborts when ringbuf init fails:
   NOP `cbnz w8` branches at 0xf5e4 (`e8 01 00 35`) and 0x1227c (`48 0a 00 35`). (rootless_prep)
10. **ART "Attempt to load writable dex file"** — `access(path, W_OK)` sees real app-uid-owned 0644 files
    (fake root uid doesn't apply in kernel). tawcroot already returned EROFS for W_OK on system partitions
    in init sessions, but missed ColorOS `my_*` partitions (WebView APK on `/my_product`).
    `tawcroot/src/syscalls_fs.c`: added `/my_*`, `/odm/`, `/oem/` prefixes → WebView zygote preload works,
    system_server continues past phase 550.
11. **tawcroot bpf emulation** (`tawcroot/src/syscalls_control.c` `handle_bpf_fake`): pre-existing
    memfd-based stub maps/`g_bpf_meta`; changes: MAP_LOOKUP_BATCH/25/27 return 0 with `count@32 = 0`
    (was -ENOENT → native "Failed to parse network stats"), and `configuration_map` LOOKUP_ELEM returns a
    zeroed 32-byte value (struct bpf_attr elem: map_fd@0, key@8, value@16) instead of ENOENT.
12. **boot_monitor reboot loop** — `persist.sys.boot_monitor.mode=opex_incremental_disable` (escalated by
    earlier incomplete boots) made `/system_ext/bin/boot_monitor_service` request
    `sys.powerctl=reboot,opex_incremental_disable`, which stops all services (looks like system_server die).
    Reset on device by rewriting `rootless/data/property/persistent_properties` entry to `normal`.
    **TODO: add an idempotent reset of this property to rootless_prep (pending).**

## Where boot got to before AFK
- With fixes 1–11 + boot_monitor reset: system_server passed `MakeConnectivityServiceReady`,
  `StartSystemUI`, `startApexServices`, `resumeTopActivities`, `USER_SWITCHED`, then crashed on
  NetworkStats "Failed to parse network stats" (fix 11 applied after; not yet re-verified far).
- Last quick boot (after config-lookup fix build) stalled at **StartNetworkManagementService** because
  **netd was restart-looping**: logcat `E/Netd: Failed NFULNL_CFG_CMD_PF_UNBIND: Invalid argument` /
  `Unable to open strict socket` every ~5s, `pidof netd` changing. Not yet diagnosed — check whether the
  bpf `LOOKUP_BATCH` returning 0 changed netd's TrafficController behavior, or whether netd exits for a new
  reason (check kmsg `Service 'netd' ... exited with status N`, logcat `-s Netd NetdNative`).
- Boot still not completed (no `sys.boot_completed=1`); bootanimation still running.

## Next actions
1. **Push local main commits** → wait CI → install new `build-*` APK on phone when back.
2. Diagnose netd restart loop from `live10.log` / `kmsg5` (in `/tmp/coloros_logs/` if still present):
   - `logcat -d -s Netd NetdNative | grep -v -e COMMAND -e ERROR -e COMMIT`.
   - Check kmsg for `Service 'netd' (pid N) exited with status X` and init restart count (`exited 4 times`).
   - Compare with previous working boot (14:47) where netd stayed alive; suspect bpf batch/config change or
     `Unable to open strict socket` path (StrictController netlink NFLOG stub already exists in tawcroot
     syscalls_socket? maybe strict socket needs NETLINK_NETFILTER stub behavior).
3. Verify boot completes with new APK (watch `sys.boot_completed`, `init.svc.bootanim=stopped`, SystemUI).
4. Then **OneUI 9.5** (`m3q_oneui9.5_17.img`, box in boxes/oneui95.box.json or /tmp/boxes/OneUI95-m3q-waydroid-arm64.vrom):
   same bring-up procedure; reuse ColorOS fixes conditionally where applicable.
5. Add rootless_prep reset for `persist.sys.boot_monitor.mode` (`opex_incremental_disable` → `normal`)
   and consider default `ram_mb` 4096 for coloros start recipe (phone has 11.4GB RAM).

## Helper recipe (UI cannot be tapped on this phone)
```bash
ADB=/opt/homebrew/share/android-commandlinetools/platform-tools/adb
DEV=192.168.1.50:40799        # rotates — ask user for current ip:port
PKG=com.hexadecinull.vineos.debug
LIB=$(ls -d /data/app/*/com.hexadecinull.vineos.debug*/lib/arm64 | head -1)/libvine_helper.so
ID=ed608d26-e2ed-4cd7-a515-2a1db9700216
# start helper detached (needs stdin kept open — fifo trick)
$ADB -s $DEV shell "run-as $PKG sh -c 'cd /data/user/0/$PKG/files; rm -f hin rootless.sock; mkfifo hin; (setsid sh -c \"exec sleep 1000000 > hin\" >/dev/null 2>&1 &); sleep 0.3; (setsid $LIB --rootless --base /data/user/0/$PKG/files/instances --debug-socket /data/user/0/$PKG/files/rootless.sock < hin > helper.log 2>&1 &); sleep 1; echo ok'"
# commands (start needs full instance dir path; add boot_timeout=1800, ram_mb=4096)
$ADB -s $DEV shell "run-as $PKG $LIB --send files/rootless.sock status $ID"
$ADB -s $DEV shell "run-as $PKG $LIB --send files/rootless.sock start $ID /data/user/0/$PKG/files/instances/$ID ram_mb=4096 width=568 height=1280 dpi=220 refresh=60 graphics=gfxstream boot_timeout=1800"
$ADB -s $DEV shell "run-as $PKG $LIB --send files/rootless.sock stop $ID"
$ADB -s $DEV shell "run-as $PKG $LIB --send files/rootless.sock exec $ID 20000 sh -c '<cmd>'"
```
Note: `pidof system_server` returns empty (process name is `app_process`); use `ps -A -o PID,PPID,NAME | grep app_process`.
Logcat ring is flooded by SF/bootanimation GED/gralloc errors; `logcat -G 32M` helps; dropbox at
`rootless/data/system/dropbox/system_server_crash@*.txt` (guest `/data` == host `rootless/data`).
Guest rootfs: `/data/user/0/$PKG/files/instances/$ID/rootless/rootfs`; logs `.../rootless/logs/`.

## Do not
- Do NOT patch `system/lib64/libui.so`, do NOT fake `ro.build.version.sdk` / `android_get_device_level()`, do NOT flip the aconfig flag.
- Do NOT use `input tap` on the host phone.
- Do NOT leave the ColorOS instance running in a crash loop — stop it (phone was AFK 30 min at 14:52 CST).
- Repo root is `/Users/aaykumar/Documents/Self/code/oss/anYemu` (not parent `oss/`); public identity `lwar780` only.
- CI builds only on GitHub Actions (`Build Wayondroid APK`); GPU libs from cached release `gpu-libs-*` (~2 min).
- Vendor binary patches in rootless_prep are offset+bytes guarded (idempotent, skip on mismatch).

## Latest background work (device AFK)
- Pushed main through build-141 (CI success). Code includes: all ColorOS fixes above + BootMonitorReset
  (rootless_prep resets persist.sys.boot_monitor.mode opex_incremental_disable→normal) + netd fix
  (`configuration_map` value_size back to 4 with zero_on_lookup; batch lookup success count@32=0).
- OneUI 9.5 profile updated in `strategies/rom-profiles.json` (same lineage-23.2-20260313 vendor as ColorOS):
  `dalvik.vm.heapsize=512m` (OneUI image sets 36m in /system/build.prop), `ro.casefolding.adjusted=1`,
  init_strip_waits += `ro.casefolding.adjusted`, `kcmdline.loaded`, `arm64.memtag.bootctl_loaded`,
  `init.svc.kcmdlinemodprobe`; Samsung disable_packages list appended. `tawcroot/src/syscalls_fs.c` EROFS
  prefixes extended with `/prism/`, `/optics/`, `/omr/`, `/efs/`, `*_dlkm/`.
- OneUI 9.5 (`CP4A.261205.008`) tethering APEX patch offsets derived from `/tmp/boxes/oneui95/system.img`
  and added to rootless_prep (guarded by exact bytes): libservice-connectivity.so 0xbd2c (ClatCoordinator
  abort), 0xf340 (LocalNet GetRingbuf), 0x11ea0 (Loopback GetPoller); libnet_utils_device_common_bpfjni.so
  0x8624/0x86c0 (BpfMap JNI KeySize/ValueSize). Build-143 contains them.
- Next when phone returns: install latest `build-*` APK (build-143+), restart helper WITHOUT `--libdir`
  (normal installed libs; the hot-swap `files/libtest` helper is still running and must be restarted via the
  recipe), then start ColorOS with `ram_mb=4096 ... boot_timeout=1800` and verify boot reaches
  `sys.boot_completed=1` (after netd fix; expect phase 600→boot complete; watch for next blocker in
  dropbox / crash buffer). Then validate OneUI 9.5 box.

## Upstream notes
- See `docs/upstream-coloros17.md` for issues to report upstream/waydroid, upstream/aosp, upstream/tawcroot, and ROM-specific items.

## 2026-12-24 14:18 IST — ColorOS 17 REACHED boot_completed=1 (one-shot)
- Hot-swapped tawcroot (bpf batch ENOENT revert committed as e51b767) + local gfxstream FATAL bypass:
  guest reached `sys.boot_completed=1` and SystemUI started (~60s from instance start, no watchdog spin).
- Then system_server crashed 0.6s later in `com.oplus.athena` (`SQLiteCantOpenDatabaseException` opening
  `/data/user_de/0/com.oplus.athena/databases/...`) + exsystemservice/telephony same cause. Root cause:
  `ContextImpl.ensurePrivateDirExists()` mkdir ENOENT for per-package subdirs (databases/shared_prefs/cache).
  Creating those subdirs for all packages under `/data/user_de/0` and `/data/data` fixed "Failed to ensure"
  to 0. Added engine fix `precreate_app_data_subdirs(l.data)` in rootless_prep (commit a4a75fa, pushed).
- With dirs pre-created, system_server stayed up past PackageManager -> StartAudioService; audio HAL was
  verified healthy (vine_hal_service registered audio@7.1 IDevicesFactory/effect@7.0, audioserver created
  AudioPolicy after ~12s). The later watchdog at StartAudioService was from a zygote/system_server restart
  cycle triggered by the earlier Athena crash (audioserver stopped/restarted with zygote), so fixing the
  Athena crash should let boot stay up.
- GPU server: host gfxstream FATAL on YV12 ColorBuffer (guest `com.android.wallpaper.livepicker`/SystemUI
  alloc 384x240 YV12 via VineAllocatorHal; blur/EGL failed as a consequence). Proper fix merged from agent:
  `deps/rutabaga-patches/rutabaga_gfx/07-gralloc-service.patch` rejects VIRGL_FORMAT_YV12 (and YV21) in
  `KumquatGpu::gralloc_alloc`, replies error status, keeps server alive; `scripts/gpu/build-gpu.sh` hash
  bumped (GPU_HASH=30e9a2c6dceb) so CI rebuilds cached GPU libs (was in progress, ~5+ min).
  My local binary bypass of gfxstream FATAL was quick + dirty (skips cleanup -> later abort 134); do not use.
- Declarative patch-packs merged (ad3033c): `strategies/patch-packs/{coloros17,oneui95}.json`,
  `app/src/main/cpp/rootless/rootless_patchpacks.{h,cpp}`, wired into prep + VineApplication asset
  extraction; ColorOS/OneUI tethering APEX patches migrated out of rootless_prep.cpp; docs/patch-packs.md.
- OneUI 9.5 investigation merged: `notes/oneui95-bringup.md` (d4a805f).
- Device went offline at ~14:18 IST (port 36391 offline); next APK build (triggers on a4a75fa) rebuilds GPU
  libs and includes bpf fix + precreate fix + patch packs. When phone returns: install latest build-*, kill
  old helper, restart helper WITHOUT --libdir (so installed libs incl. new libvine_kumquat are used), start
  ColorOS ram_mb=4096 boot_timeout=1800; expect boot_completed=1 to persist; verify SystemUI/launcher and
  live wallpaper; then OneUI per notes/oneui95-bringup.md.

## MILESTONE (15:18 IST, build-148 + local tawcroot hot-swap 691bd73)
- ColorOS 17 reached boot_completed=1 and a real UI: dumpsys window shows
  mFocusedApp=com.google.android.setupwizard/.SetupWizardActivity and
  mCurrentFocus=QsCenterModeSelectDialog, bootanim stopped, no system_server crash/watchdog.
- Root cause of the Athena SQLiteCantOpen / exsystemservice crash: NOT just missing dirs. Android 17 app
  data isolation calls unshare(CLONE_NEWNS) per app process and mounts tmpfs over /data/user, /data/user_de
  and /data/data with only that app's data bound back. tawcroot kept "one view" for every process in the
  init session, so those mounts leaked into the global session table (confirmed via work/tawcroot/mounts
  entries: tmpfs at data/user, data/user_de, data/data + per-app binds) and hid every other app's data
  from system_server after the first few apps started. Fix 691bd73 in tawcroot/src/namespace.c: only the
  root init process itself keeps the old one-view behavior; every other unshare(CLONE_NEWNS) creates a
  private mount table (tawcroot_mounts_unshare). Verified after restart: mntns/ has ~36 private tables and
  the global mounts table has zero leaked tmpfs/per-app entries.
- Kept precreate_app_data_subdirs (a4a75fa) as belt-and-braces; it is harmless.
- Getting to boot_completed earlier on build-148 also included: GPU YV12 reject libs (gpu-libs-30e9a2c6dceb),
  bpf batch ENOENT revert, boot_monitor mode reset, patch packs, tawcroot writev/netlink/bpf/xfrm fixes,
  composer 2.4 disable + hwcomposer threadpool patch. Build-151 CI succeeded and was installed cleanly.
- VERIFIED on build-151 (installed libs, no libtest hot-swap): fresh ColorOS boot -> boot_completed=1,
  bootanim stopped, mCurrentFocus=com.android.launcher/com.android.launcher.Launcher, global mount table 27
  entries with 0 leaked tmpfs/per-app mounts, mntns=67 private tables, no new system_app_crash/GMS churn.
- Added com.google.android.gms to ColorOS profile disable_packages (profile commit 6f34fd7): its
  com.google.android.gms.persistent crash-looped 800+ times (NoClassDefFoundError
  j$.util.concurrent.ConcurrentHashMap from its 217MB APEX APK despite the class being present), pegging
  load; profile post-boot pm disable-user now stops it automatically on fresh boots.
- Next: user can open the app and interact with ColorOS launcher; then OneUI 9.5 box per
  notes/oneui95-bringup.md (same mount-namespace fix applies to OneUI).

## OneUI 9.5 (2026-12-24 evening, on-device, build-169)

State: instance 11111111-2222-4333-8444-555555555555; helper via app shortcut intent
(`am start -a com.hexadecinull.vineos.action.LAUNCH_APP -n pkg/.MainActivity --es ...INSTANCE_ID <id> --es ...PACKAGE com.android.settings`).

Progress + on-device fixes (NOT yet in rootless_prep):
1. zygote `--abi-list=` mismatch: OneUI rc already had `--abi-list=arm64-v8a,armeabi-v7a,armeabi`
   while prep rewrites `ro.product.cpu.abilist=arm64-v8a` → hasSecondZygote() true → system_server
   crashed "Failed to connect to Zygote through socket zygote_secondary".
   Fix: replace existing `--abi-list=` value (not only append when missing). Verified on-device:
   system_server now boots and runs.
2. `interface aidl SurfaceFlingerAIDL` missing in `/system/etc/init/surfaceflinger.rc` (SF binary
   registers that AIDL name). Added the option line.
3. `hwcomposer.waydroid.so` (vendor image) predates upstream null-handle guard (waydroid
   android_hardware_waydroid commit b5f7e35): `create_android_wl_buffer` SIGSEGVs on null handle.
   Binary-patched copy: at `create_android_wl_buffer` (0x39418 in build) replace `ldrsw x8,[x21,#8]`
   with `cbz x21, cave`; cave at 0x38084 (3 NOPs): `str xzr, [x23]` (sret=null) + `b 0x3955c`
   (restore epilogue). Works when SF starts with env.
4. SF needs `/system_ext/lib64/libdisplayconfig.system.qti.so`; without /linkerconfig/ld.config.txt
   linker doesn't search /system_ext/lib64 → launch needs LD_LIBRARY_PATH=/system_ext/lib64:... (or
   generate ld.config.txt). Also SF needs env from vine-rootless.rc: XDG_RUNTIME_DIR=/run/user/1000,
   WAYLAND_DISPLAY=wayland-0, VIRTGPU_KUMQUAT=1, VIRTGPU_KUMQUAT_GPU_SOCKET=/run/user/1000/kumquat-gpu-0
   (else ANGLE Vulkan error -3).

Remaining blocker: init is stuck after `class_start hal` — `class_start core` never completes (kmsg:
only "Command 'class_start hal' ... succeeded"; no class_start core log; pending control-message queue
full of ctl.interface_start aidl/SurfaceFlingerAIDL from servicemanager → "Too many pending control
messages"). So SF is never started by init; system_server loops "Waited one second for
SurfaceFlingerAIDL". Manual SF with env runs and lives ~10 s then disappears (no tombstone/log).
System_server (14507) healthy, 56 threads, waiting for SF AIDL. Vold spin-loop (netlink socket EACCES,
193% CPU, log flood) still open.

## OneUI 9.5 MILESTONE (build-171, commit a8be75f): sys.boot_completed=1, SecSetupWizard focused

Blockers fixed after the above notes (all in prep now):
- **init stalled after `class_start hal`** = init's keychord watcher (only exists when a service has `keycodes`;
  OneUI's `system/etc/init/dumpstate.rc` `keycodes 114 115 116`) opens every FIFO in /dev/input with blocking
  open(O_RDONLY); the hwcomposer creates `/dev/input/wl_touch_events`, `wl_keyboard_events` → init main thread
  sleeps in wait_for_partner (syscall 56 on `/dev/input/wl_keyboard_events`), never runs class_start core.
  Fix: `drop_keychords()` strips `keycodes` lines from rc files. (The earlier `interface aidl SurfaceFlingerAIDL`
  rc edit was unrelated and removed.)
- **SurfaceFlinger hang in GraphicBufferAllocator** (watchdog SIGSEGV on null Scheduler): manifest still declared
  `@4.0::IAllocator/default` while no such service exists (we disable minigbm allocator@4.0). Fix: allocator
  install block now calls `drop_manifest_hal_fqnames(manifest, "android.hardware.graphics.allocator", {"@3.0::","@4.0::"})`.
- **hwcomposer null-handle patch**: earlier commit had the branch computed from cave+8 but written at cave+4;
  fixed in a8be75f (expected md5 of patched so: dec449e633b4304217c91ec3a2eb86e4 for this vendor build).
- **Samsung fs netlink** (proto 28, vold FsHandlerThread): stubbed in socket() fallback for init sessions;
  unconnected stubs accept sendto/sendmsg and return the byte count instead of ENOTCONN.

Remaining after boot:
- Bluetooth (`com.android.bluetooth`) aborts: `Alarm: cannot create timerfd: Operation not permitted`
  (CLOCK_BOOTTIME_ALARM/REALTIME_ALARM needs CAP_WAKE_ALARM). Fix added to tawcroot
  (`handle_timerfd_create`: retry with non-alarm clock on EPERM) — built, pending CI build.
- NetworkStack (`com.google.android.networkstack.process`) dies with
  `JNI_ERR returned from JNI_OnLoad in libnetworkstackutilsjni.so` → system_server "Lost network stack" crash
  loop at setup (ConnectivityModuleConnector). Needs investigation.
- vold FsHandlerThread may still loop if the sec-fs netlink setsockopt/bind path fails (verify after next boot).

## OneUI Bring-Up Additions (2026-12-24)

Current OneUI `disable_packages` additions (see also `docs/bringup-rigor.md`):
- `com.google.android.gms`: GMS crashes `'No apex package name found'` from flattened APEX.
- `com.android.bluetooth`: Crashed `'Could not open Gatt server'` after timerfd fix.
- `com.samsung.android.svcagent`: `StringIndexOutOfBoundsException`.

Display-resolution note:
- OneUI must **not** use `wm size` override; native `1200x2670` works.
- Seed resolution in the `vm_instances` DB to `NATIVE` or `HIGH` because `568x1280` `BALANCED` triggers the broken override path.

## Golden status (2026-12-25)

- Golden One UI build: build-215, tag `golden-oneui95-215`, commit 886e5c0. Copy of the APK in `dist/` (not in git).
- Candidate: build-219, commit bc05864. Passes `tools/golden_gate.sh` except camera frames, which could not be
  tested because the phone was locked (Android refuses the camera to an app that is not on screen).
- Next: unlock the phone, open the guest, run
  `DEV=<ip:port> ID=11111111-2222-4333-8444-555555555555 tools/golden_gate.sh 30` and read `cameras_stream`.
- Opt-in, never run on a device: `debug/apex_packages` (Play services; needs a fresh instance because the old one
  deleted the original APEX files) and `debug/linkerconfig`.
- OriginOS: BPF map sizes and patch-pack match are fixed in the candidate, not boot-tested.
- Samsung apps: see `notes/oneui-full-image.md`.
