# Upstream Issues — ColorOS 17 Bring-Up

Issues and workarounds discovered while bringing up ColorOS 17 GSI on the anYemu rootless engine (Xiaomi 15, `waydroid_arm64` lineage-23.2-20260313 vendor). Each entry is structured with **Where**, **Symptom / Evidence**, **Workaround in this repo**, and **Suggested upstream action / patch**, and declares an `Upstream target:` for routing.

ROM-specific binary patch offsets (including the ColorOS 17 and OneUI 9.5 tethering APEX patches) are declared in `strategies/patch-packs/*.json`; format, matching, reports, and backups are documented in [`docs/patch-packs.md`](patch-packs.md).

## Overview

| # | Issue | Upstream target |
|---|---|---|
| 1 | Waydroid vendor `hwcomposer.waydroid.so` shrinks started binder threadpool | upstream/waydroid |
| 2 | ColorOS 17 GSI omits `dalvik.vm.heapsize` while setting `heapgrowthlimit` | ROM-specific (no upstream exists — track locally) |
| 3 | AOSP `netd` iptables fails under fake-root syscall emulation | upstream/aosp |
| 4 | `tawcroot` netlink stub missing `writev` interception | upstream/tawcroot |
| 5 | ColorOS `libgpuserviceextimpl.so` startup null-dereference race | ROM-specific (no upstream exists — track locally) |
| 6 | ColorOS `libui` Gralloc4 standard metadata (`mapper4` shim) | upstream/aosp |
| 7 | MediaTek `gralloc_extra` / `ged` log noise | ROM-specific (no upstream exists — track locally) |

---

## Upstream target: upstream/waydroid

### 1. Waydroid vendor `hwcomposer.waydroid.so` shrinks started binder threadpool

Upstream target: upstream/waydroid

#### Where
- **Project:** Waydroid (`waydroid_arm64` vendor image, `lineage-23.2-20260313`)
- **Binary / function:** `vendor/lib64/hw/hwcomposer.waydroid.so`, `hwc_binder_thread`
- **Caller interaction:** `android.hardware.graphics.composer@2.1-service` (AOSP `service.cpp`) and vendor `libhidlbase.so` (`ProcessState::setThreadPoolConfiguration`)

#### Symptom / Evidence
- `composer@2.1-service` `main()` calls `configureRpcThreadpool(4, true)` and then `joinRpcThreadpool()`.
- On startup, `hwc_binder_thread` inside `hwcomposer.waydroid.so` calls `android::hardware::configureRpcThreadpool(1, true)`.
- Once `mThreadPoolStarted` is set, vendor `libhidlbase.so` `ProcessState::setThreadPoolConfiguration` aborts with `LOG_ALWAYS_FATAL`: `"Binder threadpool cannot be shrunk after starting"` whenever `maxThreads < mMaxThreads`.
- `composer@2.1-service` hits `SIGABRT` (~2s uptime, racing display creation), causing `SurfaceFlinger` to die and `system_server` to stall waiting for `SurfaceFlingerAIDL`.

#### Workaround in this repo
- Fast validation workaround: pattern-patch the `mov w0, #1` instruction immediately before the `BL` to `configureRpcThreadpool` inside `hwc_binder_thread` from `1` to `0x10`, preserving `callerWillJoin`.
  - Vendor build offset (`lineage-23.2-20260313`): `0x3d5f4`
  - Instruction bytes: `20 00 80 52` → `00 02 80 52`
- Target integration file: `app/src/main/cpp/rootless/rootless_prep.cpp`.

#### Suggested upstream action / patch
- In Waydroid `hwcomposer`, do not shrink the HIDL RPC threadpool inside `hwc_binder_thread`.
- Either remove/skip the redundant `configureRpcThreadpool(1, true)` call when running inside `composer@2.1-service`, reorder it before `joinRpcThreadpool()`, or pass a `maxThreads` value greater than or equal to `main()`'s configuration (`>= 4`).

---

## Upstream target: upstream/aosp

### 3. AOSP `netd` iptables fails under fake-root syscall emulation

Upstream target: upstream/aosp

#### Where
- **Project:** AOSP `netd` (running under `tawcroot` fake-root runtime)
- **Component:** `netd` `IptablesRestoreController::drainAndWaitForAck`, invoking `/system/bin/iptables-restore --noflush -w -v`

#### Symptom / Evidence
- `netd` spawns `/system/bin/iptables-restore --noflush -w -v` as a persistent child process and uses `#PING\n` comment echo as an ACK signal.
- Real legacy `iptables` requires `CAP_NET_ADMIN` and access to `/proc/net/ip_tables*`, which return `EPERM` under `tawcroot`'s emulated/fake capabilities.
- `netd` initialization fails with `"Failed to initialize iptables rules"` and exits, stalling `system_server` in `StartNetworkManagementService`.

#### Workaround in this repo
- Guest-side `iptables` shim (`app/src/main/cpp/rootless/iptables_shim.c`, wired up in `app/src/main/cpp/rootless/rootless_prep.cpp`, commit `dddff9f`) replacing `/system/bin/iptables` (with multi-call symlinks).
- The shim parses `iptables-restore` stdin, echoes `#` comment lines when `-v` is passed (satisfying `#PING\n` ACK), stays alive as a persistent child, and emits plausible output for `-L` / `-S` listings.

#### Suggested upstream action / patch
- **AOSP / Waydroid:** Document that `netd` cannot initialize with legacy iptables in unprivileged containers lacking `CAP_NET_ADMIN` / netfilter access, and note the persistent `iptables-restore` protocol (`#PING` ACK) that any guest-side shim must satisfy.
- The `tawcroot` fake-cap netfilter gap is tracked under `upstream/tawcroot` below.

---

### 6. ColorOS `libui` Gralloc4 standard metadata (`mapper4` shim)

Upstream target: upstream/aosp

#### Where
- **Project:** anYemu `mapper4` shim (`app/src/main/cpp/rootless/mapper4_shim.cpp`), ColorOS `libui`

#### Symptom / Evidence
- `get(StandardMetadataType, 17 /* DATASPACE */)` failed with status `7` (`UNSUPPORTED`) from the initial `mapper4` shim.

#### Workaround in this repo
- Improved in commit `124abb6` (`app/src/main/cpp/rootless/mapper4_shim.cpp`): returns `DATASPACE = UNKNOWN` and standard buffer descriptor metadata.

#### Suggested upstream action / patch
- Support `StandardMetadataType` 17 (`DATASPACE`) in Gralloc4/mapper shims so ColorOS `libui` metadata queries succeed without fallback.
- Remaining MediaTek `gralloc_extra` / `ged` log noise is tracked under the ROM-specific section below.

---

## Upstream target: upstream/tawcroot

### 4. `tawcroot` netlink stub missing `writev` interception

Upstream target: upstream/tawcroot

#### Where
- **Project:** `tawcroot` (vendored under `tawcroot/`)
- **Files:** `tawcroot/src/netemu.c`, `tawcroot/include/netemu.h`, `tawcroot/include/sysnr.h`, `tawcroot/src/syscalls_socket.c`
- **Affected callers:** AOSP `netd` `NetlinkCommands::sendNetlinkRequest`, `SockDiag`, `XfrmController`

#### Symptom / Evidence
- `tawcroot_netemu_call` intercepted `write`, `sendto`, and `sendmsg` on netlink stubs, but did not intercept `writev`.
- `netd` uses `writev()` on `NETLINK_ROUTE` sockets, which bypassed the stub and returned `ENOTCONN` (`"netlink socket connect/writev failed"`).
- `netd` exited during `RouteController::Init`.

#### Workaround in this repo
- Fixed in commit `ad6c7d1`: added `TAWC_SYS_writev` syscall numbering, gather/`nl_write` handling in `tawcroot/src/netemu.c`, and lazy dispatch in `tawcroot/src/syscalls_socket.c`.

#### Suggested upstream action / patch
- If `tawcroot` is split out or synced with an upstream repository, ensure both `writev` and `readv` are handled on netlink stub sockets.

#### Related tawcroot gap: fake-cap netfilter emulation

Upstream target: upstream/tawcroot

- **Evidence:** Under emulated/fake capabilities, `CAP_NET_ADMIN` and `/proc/net/ip_tables*` access fail with `EPERM`, preventing real legacy iptables from working (the tawcroot-side cause of issue 3).
- **Workaround in this repo:** Guest-side iptables shim (issue 3, commit `dddff9f`).
- **Suggested upstream action / patch:** Emulate `libiptc`/netfilter interfaces, or explicitly document that `netd` requires real netfilter capabilities or a guest-side shim.

---

## ROM-specific / no upstream

These issues come from the ColorOS / MediaTek image itself; no suitable upstream tracker exists, so they are tracked locally.

### 2. ColorOS 17 GSI omits `dalvik.vm.heapsize` while setting `heapgrowthlimit`

Upstream target: ROM-specific (no upstream exists — track locally)

#### Where
- **Project:** AxisGSI / ColorOS 17 GSI
- **File:** `my_product/build.prop`

#### Symptom / Evidence
- `my_product/build.prop` sets `dalvik.vm.heapgrowthlimit=384m` while leaving `#dalvik.vm.heapsize=512m` commented out.
- Without an explicit `dalvik.vm.heapsize`, ART falls back to its default 16 MB max heap and clamps `heapgrowthlimit`.
- `system_server` hits OOM inside `SettingsProvider.loadAconfigDefaultValuesLocked` (reading 790 KB via `readAllBytes`) and enters a restart loop.

#### Workaround in this repo
- Added `dalvik.vm.heapsize=512m` to the `coloros` profile's `init_props` in `strategies/rom-profiles.json` (commit `f28baa5`).

#### Suggested upstream action / patch
- In AxisGSI / the ColorOS 17 GSI build, uncomment `dalvik.vm.heapsize=512m` in `my_product/build.prop` so it is consistent with `dalvik.vm.heapgrowthlimit=384m`.

---

### 5. ColorOS `libgpuserviceextimpl.so` startup null-dereference race

Upstream target: ROM-specific (no upstream exists — track locally)

#### Where
- **Project:** Oplus / ColorOS system image
- **Binary / class:** `/system/bin/gpuservice` loading `libgpuserviceextimpl.so` (`GpuServiceExtImpl::initialize()`, `GpuServiceExtImpl::onTransact()`, `PreCacheService`)

#### Symptom / Evidence
- `/system/bin/gpuservice` spawns an init thread (`GpuMem` / `GpuMemTracer`) before calling `GpuServiceExtImpl::initialize()`, which allocates `PreCacheService` at offset `+0x68`.
- `onTransact()` performs a null check for `GpuWorkeBPF` (offset `+0x78`), but omits a null check for `PreCacheService` (offset `+0x68`) on binder transaction codes `3001`, `3002`, `3003`, `3013`, `3014`, and `3015`.
- When `colorx` / HWC invokes transaction `3002` (`PreCacheService::getAppInfo`) before initialization completes, it dereferences `this == nullptr` to lock the mutex at `+0x10`, causing `SIGSEGV` and `E/GraphicsEnv: No GPU service`.
- The crash is racy: observed 24 crashes in one boot and zero in another.

#### Workaround in this repo
- No shim is currently committed; boots frequently win the race.
- Candidate workaround if it becomes disruptive: ship a drop-in shim/wrapper for `libgpuserviceextimpl.so` (or binary patch) adding a null check for `this + 0x68` before dispatching transaction codes `3001`/`3002`/`3003`/`3013`/`3014`/`3015`.

#### Suggested upstream action / patch
- No public upstream; track locally. If a ColorOS/Oplus tracker becomes available, report that `GpuServiceExtImpl::onTransact()` needs a null check on the `PreCacheService` pointer (`+0x68`) matching the existing check for `GpuWorkeBPF` (`+0x78`), or that `PreCacheService` should be initialized before spawning binder/init threads.

---

### 7. MediaTek `gralloc_extra` / `ged` log noise (minor)

Upstream target: ROM-specific (no upstream exists — track locally)

#### Where
- **Project:** ColorOS system image, MediaTek `gralloc_extra` / `ged` under the Waydroid vendor environment

#### Symptom / Evidence
- Logcat showed `hasGrallocDataSpace: get_sf_info fail`, `Fence sync_file_info NULL`, and MediaTek `gralloc_extra` / `ged` errors.
- Purely benign in terms of rendering: frames continued to be delivered at ~60 Hz.

#### Workaround in this repo
- No dedicated fix; the related `mapper4` metadata improvement in commit `124abb6` (`app/src/main/cpp/rootless/mapper4_shim.cpp`) reduces preceding Gralloc4 metadata failures.

#### Suggested upstream action / patch
- No upstream; track locally as benign MediaTek-specific emulation noise in the Waydroid vendor environment.
