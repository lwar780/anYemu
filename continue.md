# Continue — anYemu: ColorOS 17 gralloc4 bring-up (2026-12-24)

## Last action

- Pushed `73973ce` to `main` (everything together): mapper4 HIDL passthrough shim (`f6e7827` + `ddf3860` symbol stubs), AIDL `IAllocator@V2` allocator service (`app/src/main/cpp/allocator_hal/`, CMake target `vine_allocator_hal` → guest `/vendor/bin/hw/vendor.vine.graphics.allocator-service`, prep wiring), profile-driven "coherent device" quirks, and this `continue.md`.
- CI run for `73973ce` (`Build Wayondroid APK`, publishes next `build-*`) was pending at handoff; check with `gh run list --repo lwar780/anYemu --limit 3` (`gh run watch <id> --repo lwar780/anYemu --exit-status`).
- Local verification at handoff: `mapper4_shim.cpp` compiles with `-static-libstdc++` and exports `HIDL_FETCH_IMapper` with **no** undefined `IBase`/`IMapper`/`NSt6__ndk1` symbols; `allocator_hal_main.cpp` passes NDK `-fsyntax-only`; `rootless_profile.cpp`/`rootless_instance.cpp` pass NDK `-fsyntax-only`; `strategies/rom-profiles.json` is valid JSON.
- Working tree is clean at `73973ce`.

## Next action

1. `gh run watch <id> --repo lwar780/anYemu --exit-status` for the latest `Build Wayondroid APK` run (or `gh release list -L 3 --repo lwar780/anYemu`) → download `Wayondroid-debug-arm64.apk`.
2. Install on the Xiaomi 15 (`adb connect 192.168.1.50:40797` — port rotates, ask the user if refused), start ColorOS 17 via the helper debug socket (recipe below — `input tap` does NOT work on this phone), then verify in guest logcat: **`gralloc-mapper is missing` gone**, `Gralloc4` loaded, `init.svc.surfaceflinger=running`, `sys.boot_completed=1`.
3. If SF still aborts: read `rootless/data/vine_live_logcat.log` (and `rootless/rootfs/dev/kmsg`) for the next blocker; likely candidates: allocator service not registered (`Failed to load matching allocator for mapper version 4`), pass-through shim dlopen failure (symbol/log lines from `VineMapper4` log tag), or vendor VINTF/AIDL declaration issues. Then OneUI 9.5 / OriginOS 16.

## Why

ColorOS 17 (Android 17 GSI + matched LineageOS 23.2 Waydroid vendor) boots to `zygote` + `system_server` then **SurfaceFlinger SIGABRTs with `gralloc-mapper is missing`**:
- ColorOS `libui` `GraphicBufferMapper` ctor: Gralloc5 → Gralloc4 → if `android_get_device_api_level() > 35` `LOG_ALWAYS_FATAL("gralloc-mapper is missing")` (ColorOS skips Gralloc3/2 on API 36/37); `Gralloc4Mapper::getService()` must return a **passthrough** `IMapper`.
- Vendor only ships `android.hardware.graphics.mapper@4.0-impl.minigbm*.so` (CrosGralloc4Mapper, needs `/dev/dri` → `HIDL_FETCH_IMapper` returns null).
- With Gralloc4Mapper loaded, `GraphicBufferAllocator` builds **`Gralloc4Allocator`** which needs HIDL `android.hardware.graphics.allocator@4.0::IAllocator/default` **or** AIDL `android.hardware.graphics.allocator.IAllocator/default` (AIDL preferred in `allocate()`), else aborts `Failed to load matching allocator for mapper version 4`. Vendor `allocator@4.0-service.minigbm*` fails (no `/dev/dri`); vendor `allocator@2.0-service` is the wrong interface.
- Nothing OS 16 worked only because vendor api level 33 let libui fall back to Gralloc2.

## Verified facts / artifacts

- Repo: `/Users/aaykumar/Documents/Self/code/oss/anYemu`; remote `github-lwar:lwar780/anYemu`; public identity `lwar780` only (no `aaykumar`).
- `main` commits: `695d12a` (= build-129, installed on phone), `f6e7827` (mapper4 shim), `ddf3860` (pushed, CI 51509561266).
- `app/src/main/cpp/rootless/mapper4_shim.cpp`: hand-written HIDL `android.hardware.graphics.mapper@4.0` passthrough shim (`HIDL_FETCH_IMapper`), wraps gralloc0 (`gralloc.vine.so`); CMake target `vine_mapper4` → packaged as `libvine_mapper4.so`; `rootless_prep.cpp` copies it to guest `/vendor/lib64/hw/android.hardware.graphics.mapper@4.0-impl.so` and renames the minigbm mapper4 libs to `.disabled` (HIDL passthrough finds impls by prefix `android.hardware.graphics.mapper@4.0-impl`). Verified locally: compiles with `-static-libstdc++`, exports `HIDL_FETCH_IMapper`, **no** undefined `IBase`/`IMapper`/`NSt6__ndk1` symbols (guest libhidlbase exports `std::__1`-mangled versions so those would never resolve).
- `strategies/rom-profiles.json` + `rootless_profile.{h,cpp}` + `rootless_instance.cpp`: package disables and wm size/density scaling now profile-driven (default/nothing/coloros/oneui/originos).
- Guest rootfs of ColorOS id `ed608d26-e2ed-4cd7-a515-2a1db9700216`: `/data/user/0/com.hexadecinull.vineos.debug/files/instances/<id>/rootless/rootfs` (`/vendor`, `/system`); guest `/data` at `…/rootless/data` (`vine_live_logcat.log`, `boot_logcat.log`); guest kmsg `…/rootless/rootfs/dev/kmsg` (NUL-separated).
- Host copies that may still exist: `/tmp/guest_libui.so`, `/tmp/libhidlbase.so`, `/tmp/mapper4_minigbm.so`, `/tmp/coloros_live.log`, `/tmp/boxes/OneUI95-m3q-waydroid-arm64.vrom`, `/tmp/boxes/OriginOS16-V2505A-waydroid-arm64.vrom` (re-fetch if gone).
- Guest has `libhidlbase.so`, `libutils.so`, `libcutils.so` in `/system/lib64`; vendor VINTF (`/vendor/etc/vintf/manifest.xml`) already declares HIDL `@4.0::IMapper/default` and `@4.0::IAllocator/default` passthrough.

## Helper recipe (the app's UI cannot be tapped on this phone)

`input tap` fails with `SecurityException: INJECT_EVENTS` (wireless debugging without "USB debugging (Security settings)"). Drive the engine through the rootless helper's debug socket instead:

```bash
ADB=/opt/homebrew/share/android-commandlinetools/platform-tools/adb
DEV=192.168.1.50:40797        # rotates — ask user for current ip:port
PKG=com.hexadecinull.vineos.debug
LIB=$(ls -d /data/app/*/com.hexadecinull.vineos.debug*/lib/arm64)/libvine_helper.so   # or resolve via `dumpsys package` codePath
ID=ed608d26-e2ed-4cd7-a515-2a1db9700216

# start helper detached (needs stdin kept open — fifo trick; plain nohup dies on EOF)
$ADB -s $DEV shell "run-as $PKG sh -c 'cd /data/user/0/$PKG/files; rm -f hin rootless.sock; mkfifo hin;
  (setsid sh -c \"exec sleep 1000000 > hin\" >/dev/null 2>&1 &); sleep 0.3;
  (setsid $LIB --rootless --base /data/user/0/$PKG/files/instances --debug-socket /data/user/0/$PKG/files/rootless.sock < hin > helper.log 2>&1 &); sleep 1; echo ok'"

# commands
$ADB -s $DEV shell "run-as $PKG sh -c '$LIB --send files/rootless.sock status $ID'"
$ADB -s $DEV shell "run-as $PKG sh -c '$LIB --send files/rootless.sock start $ID /data/user/0/$PKG/files/instances/$ID ram_mb=1024 width=568 height=1280 dpi=220 refresh=60 graphics=gfxstream'"
$ADB -s $DEV shell "run-as $PKG sh -c '$LIB --send files/rootless.sock stop $ID'"
# guest shell while booting/running (pass script base64 to avoid quoting bugs):
$ADB -s $DEV shell "run-as $PKG sh -c 'B=<b64>; $LIB --send files/rootless.sock exec $ID 15000 sh -c \"\$(echo \$B | base64 -d)\"'"
```

Note: the helper must be restarted after the app process dies / phone reconnects.

## Open threads

- **gpuservice SIGSEGV** (independent of SF): `/system/bin/gpuservice` (init service `gpu`, uid 1072) crashes every ~5 s with a null-mutex deref in ColorOS `system_ext/lib64/libgpuserviceextimpl.so` → `PreCacheService::getAppInfo`; `E/GraphicsEnv: Failed to get gpu service` is SF observing it. Not the SF blocker.
- **Audio**: `vine_hal_service` registers `android.hardware.audio@7.1::IDevicesFactory/default` + `audio.effect@7.0` and `audioserver` stays alive since `695d12a`; audible-output check still pending a booted UI (no playable media in stripped guest image).
- **Other ROMs**: OneUI 9.5 (`m3q_oneui9.5_17.img`, 6.37 GB) and OriginOS 16 boxes already built locally; ColorOS is the reference target.
- `com_android_graphics_libui_flags_require_gralloc4_or_newer` is an aconfig flag string in ColorOS libui — do **not** use it.

## Do not

- Do NOT patch `system/lib64/libui.so`, do NOT fake `ro.build.version.sdk` / `android_get_device_api_level()`, do NOT flip the aconfig flag — the user rejected all three; the fix is the real mapper4/allocator4 shim.
- Do NOT use `input tap` on the host phone (see above).
- Do NOT leave the ColorOS instance running in a crash loop (SF SIGABRT loop eats CPU) — `stop` it.
- Do NOT run `git` in `/Users/aaykumar/Documents/Self/code/oss` (not a repo); the repo root is `…/oss/anYemu` (needed for isolated worktree agents — launch sessions from inside `anYemu`).
- CI builds only on GitHub Actions (workflow `Build Wayondroid APK` in `.github/workflows/build-wayondroid.yml`); GPU libs come from cached release `gpu-libs-*` so APK runs take ~2.5 min.

## Progress 2026-12-24 (after handoff)

Commits on main since `8c0e3ea` (all CI-built as build-133..build-137, installed on phone):
- `4c5a73d`/`4dd9306` mapper4 shim NEEDED libutils.so/libcutils.so (stub soname libs, `OUTPUT_NAME utils/cutils`). Verified: `VineMapper4` now loads gralloc.vine and SF gets IMapper4.
- `7aaf1f1`/`0b2c062` apex_service: apex-info-list.xml now emits `partition=` per APEX inferred from its `etc/vintf/*.xml` type (device→VENDOR, framework→SYSTEM) and ApexInfo parcelable partition. Fixes `VINTF parse error: Cannot add a device manifest fragment to a framework manifest` → authgraph/secretkeeper nonsecure register OK.
- `7f40bfc` rootless_prep: ship + start `vendor.waydroid.task@1.0-service` (rc `task-hal-1-0`) for modern vendors too (previously `!modern_vendor` only). Fixes Waydroid composer 2.1 blocking on `IWaydroidTask/default` → `Waydroid hwcomposer services are ready.`

Current ColorOS 17 state (build-137, 13:14 boot log): SF boots to "SurfaceFlinger's main thread ready to run", gets IMapper4 + allocator, bootanimation layer exists, then **HWC 2.1 service (vendor hwcomposer.waydroid.so) SIGSEGVs in `create_android_wl_buffer` (null `layer->handle`)** → SF restarts → loop. Vendor binary lacks the null-handle/`metadata.format==0` guards that waydroid `dev/lineage-23.2` source has (see `hwcomposer/hwcomposer.cpp` get_wl_buffer). Next: build/patch a guarded hwcomposer (or composer3 AIDL path) rather than continue with stock SF+unpatched HWC.
Also seen: netd loops "Failed to initialize iptables rules" (iptables-restore unable to initialize table 'mangle') — second-order, boot blocked earlier.
