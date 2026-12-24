# OriginOS 16 (V2505A) first boot on device — 2026-12-24

## Setup
- Image: SourceForge axisgsiupdates `OriginOS-16-V2505A-compiler260720222102-05122026-AxisGSI.zip`
  (3.93 GB zip → `system.img` 7,263,309,824 bytes). Downloaded on host, pushed to the phone
  in resumable 128 MB chunks (`/tmp/originos/push.sh`). No local copy kept after push.
- Instance `22222222-3333-4444-8555-666666666666` under `files/instances/`; `vendor.img` copied
  from the OneUI instance (same lineage-23.2 arm64 Waydroid vendor, sha256 a2a35854…).
- Registered by hand in `vineos.db` (`resolution=NATIVE`, ram 4096). App build-201 installed.

## Result: boots to SurfaceFlinger, system_server and netd crash-loop

Instance stays `state=booting`, `surfaceflinger` runs, `zygote` + `zygote_secondary` running,
`system_server` not up. Prep completes (`patch-packs loaded=2 matched=- applied=0`), no patch pack
matched OriginOS yet.

### system_server abort (repeats ~every 20 s)
```
Abort message: 'JNI FatalError called: (system_server) Unable to get socket name'
  #05 android::zygote::ZygoteFailure (libandroid_runtime)
  #06 FileDescriptorInfo::CreateFromFd
  #07 FileDescriptorTable::Create
  #08 android::zygote::ForkCommon
  #09 com_android_internal_os_Zygote_nativeForkSystemServer
```
→ During `forkSystemServer` the zygote's file-descriptor table cannot name one of its inherited
fds (socket name lookup fails). Likely a tawcroot syscall emulation gap (getsockname / /proc/self/fd
handling) or an fd inherited into zygote with an empty abstract socket name. Needs inspection in
`tawcroot` (sockets/proc emulation) or to find which fd the zygote inherits.

### netd abort (repeats)
```
FORTIFY: FD_SET: file descriptor 1045 >= FD_SETSIZE 1024
```
→ netd's fd number exceeds FD_SETSIZE (too many open fds in the emulated environment). Same class
of problem as OneUI's wpa_supplicant abort.

### SurfaceFlinger log noise
`ashmem: Unable to open ashmem device`, `FMQ: mmap failed`, `HwcComposer: failed to prepare a new
message queue`, `getDeviceCompositionChanges ... NO_RESOURCES` — HWC cannot get an FMQ/ashmem-backed
buffer, so composition fails even though SF starts.

## Does the OriginOS profile match?
`patch-packs ... matched=-` — no patch pack or profile matched; `notes` / profile match V2505A needs
verification (build.prop in the image may not contain the expected marker; check the extracted
rootfs `vendor/waydroid.prop` / profile match fields).

## Next
1. Find the fd/name that `FileDescriptorInfo::CreateFromFd` fails on (test `getsockname` in the
   guest over tawcroot; list zygote fds via `/proc/<zygote>/fd`).
2. netd FD_SETSIZE: reduce inherited/open fds or use a higher-numbered fd clamp (same fix likely as
   OneUI wpa_supplicant).
3. HWC ashmem/FMQ — OriginOS uses an older HWC (AIDL?) path; check `hwc` vendor version requirements.

## Status after CI build-205 (2026-12-25 00:59 IST, installed from release, installed libs)

Installed the build-205 APK (from `f8f4e0a`; sha256 `93355ab4…`). Installed `libtawcroot.so` md5
`c077608d7f565b1177cc2697e6d3ebce` = the tested `files/libtest` copy. Helper restarted from the
installed helper lib (socket `files/rootless.sock`), instance started with
`ram_mb=4096 width=568 height=1280 dpi=220 refresh=60 graphics=gfxstream boot_timeout=1800`.

Fixed & confirmed gone by the earlier rounds (commits `02ba437`, `0ddd2ad`, `8b79cca`, `f8f4e0a`):
zygote fork `Unable to get socket name`; emulated fds above `FD_SETSIZE`; ashmem
(`sys.use_memfd`); same-process binder reopen; Vivo vibrator HAL wait; `IPCThreadState` uid after
fork; `libservice-connectivity` ClatCoordinator abort.

Still blocking (observed on the build-205 boot, ~44 s in):
- system_server SIGABRT: `BpfMapRO<unsigned int, IfaceStatsValue>::abortOnMismatch` via
  `parseBpfNetworkStatsDev` ← `readNetworkStatsDev` (libnetworkstats.so) — iface_stats map key/value
  size mismatch.
- `nativeBpfFdGet KeySize/ValueSize failed: errno 77 (EBADFD)` still logged by
  VivoNetworkStatsService, ClatCoordinator (`ingress6`/`egress4` maps) and
  ConnectivityServiceInitializer (`blocked ports map`) — the OFD-lock fake-success / emulated-band
  path is not applying to these fds.
- Then still queued: SF/HWC ashmem/FMQ, OriginOS profile/patch-pack match (`matched=-`),
  `sys.boot_completed=1` + SystemUI/launcher focus.

## Profile & patch-pack match verification (2026-12-25)

### How matching works in code
- `rootless_prep.cpp` (lines 1797, 1996) and `rootless_instance.cpp` (line 647) concatenate only
  `/system/build.prop`, `/vendor/build.prop`, and `/vendor/odm/etc/build.prop` (without an
  intervening newline between files).
- `rootless_profile.cpp` (`load_rom_profile` / `has_match`) does plain substring search across the
  concatenated text in JSON file order.
- `rootless_patchpacks.cpp` (`parse_props` / `clause_matches` / `pack_matches`) parses `key=value`
  lines and evaluates `equals` / `prefix` / `contains` clauses (`all` and `any`).

### Findings on device
- The earlier `patch-packs loaded=2 matched=- applied=0` log came from build-205 before
  `originos16.json` was bundled (`loaded=2` = only `oneui95` and `coloros17`). On the current device
  state (`files/instances/22222222-3333-4444-8555-666666666666/debug/`):
  - `applied-props.json` confirms `profileName: "originos"`.
  - `patch-report.json` shows `loaded=3`, `matched=1` (`originos16`), `already_applied=1`.
- **Cross-ROM false positive found and fixed:** `strategies/patch-packs/originos16.json` contained
  `{ "prop": "ro.build.display.id", "contains": "Ported.by.AxisGSI" }`. NothingOS (`b60697da`) and
  ColorOS (`ed608d26`) also have `ro.build.display.id=Ported.by.AxisGSI`, so their real device
  `debug/patch-report.json` files both reported `"matched_packs": ["originos16"]` (`status: skipped`).
  That clause has been removed; the remaining three clauses (`ro.vivo.os.build.display.id`,
  `ro.vivo.product.release.name=PD2505`, `ro.build.version.incremental=compiler260720222102`) match
  only OriginOS.
- `strategies/rom-profiles.json`: `originos` match tokens (`com.vivo.`, `OriginOS`, `vivo`,
  `V2505A`) already match only OriginOS and none of the other three ROMs. `oneui` and `coloros`
  entries were left untouched. Updated only `originos.notes`.

### 4-ROM match matrix (after fix, against real device build.prop files)
| ROM | Instance | Profile | Patch pack |
|-----|----------|---------|------------|
| One UI 9.5 | `11111111-2222-4333-8444-555555555555` | `oneui` | `oneui95` |
| OriginOS 16 | `22222222-3333-4444-8555-666666666666` | `originos` | `originos16` |
| NothingOS 16 | `b60697da-f43a-4a46-921f-a5e59ab66846` | `nothing` | (none) |
| ColorOS 17 | `ed608d26-e2ed-4cd7-a515-2a1db9700216` | `coloros` | (none — `coloros17` untouched) |

### Patch byte check
- `originos16-libnetd-updatable-init` (`/apex/com.android.tethering/lib64/libnetd_updatable.so` @ `0xa410`):
  - **status: already patched** on live rootfs (`5f 24 03 d5 00 00 80 52 c0 03 5f d6` == `replace`).
  - Backup at `rootless/patch-backups/apex/com.android.tethering/lib64/libnetd_updatable.so` @ `0xa410`
    matches `expect` verbatim (`3f 23 03 d5 ff c3 02 d1 fd 7b 08 a9`).

### Next likely boot blockers (after BPF fix `4a793e4`)
1. **`nativeBpfFdGet KeySize/ValueSize failed: errno 77 (EBADFD)`** (build-205 log): still emitted by
   `VivoNetworkStatsService`, `ClatCoordinator` (`ingress6`/`egress4`), and
   `ConnectivityServiceInitializer` (`blocked ports map`). Verify after testing `4a793e4`.
2. **Unrecorded on-device patch on `libservice-connectivity.so`**: mtime is `2026-12-25 00:23` (after
   `rootfs.stamp` `2026-12-24 23:11`) and it is not in `originos16.json` or `patch-backups/`. A fresh
   OriginOS instance will hit the ClatCoordinator abort again unless that patch is declared in
   `originos16.json` or eliminated in `tawcroot`.
3. **HWC / SurfaceFlinger**: `prepare.log` reports `hwcomposer threadpool patch did not apply` and
   `hwcomposer null-handle patch not applicable`. `vine_wl.log` shows SF connects and presents
   (`frame 0 shm 1x1 stride=4 fmt=0x0 ...`, `stopped after 6969 frames`), so verify non-blank output
   once `system_server` stays up.
4. **Vulkan / gfxstream**: `vendor/build.prop` sets `ro.hardware.vulkan=gfxstream` and
   `ro.hardware.egl=angle`, while `vine_kumquat.log` logs `VK_VERSION_1_0 check failed` for
   `vkCreateInstance`, `vkEnumerateInstanceExtensionProperties`, and
   `vkEnumerateInstanceLayerProperties`.
5. **Non-blocker init waits checked**: the only 4 `wait ` lines in `init*.rc` / `system/etc/init/`
   not covered by `originos.init_strip_waits` are in `system/etc/init/hw/init.rc:1747-1756` under
   `on charger_logging` / `on charger_logdata` (not expected on normal boot).
