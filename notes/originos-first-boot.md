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
