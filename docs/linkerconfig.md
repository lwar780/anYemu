# Rootless `/linkerconfig/ld.config.txt` Design

## Symptom

Every guest process emits:

```text
linker: Warning: failed to find generated linker configuration from "/linkerconfig/ld.config.txt"
```

Without a linker configuration file, bionic falls back to a bare default namespace without `/system_ext` or APEX search paths:

- `monkey` fails with `CANNOT LINK EXECUTABLE app_process: library libnativeloader.so not found`.
- `screencap` and manual `surfaceflinger` launches required `LD_LIBRARY_PATH` workarounds (for example `/system_ext/lib64/libdisplayconfig.system.qti.so`, noted in `continue.md:209–211`).
- `android_load_sphal_library("vulkan.gfxstream.so")` had no `sphal` namespace and fell back to searching `/vendor/lib64` instead of `/vendor/lib64/hw`, requiring a duplicate copy of `libvine_vk_gfxstream.so` at `/vendor/lib64/vulkan.gfxstream.so` (`app/src/main/cpp/rootless/rootless_prep.cpp:2295–2303`).
- `libcryptfs_hw.so` stub had to be duplicated to `/system/lib64/` in addition to `/system_ext/lib64/` (`app/src/main/cpp/rootless/rootless_prep.cpp:1564–1568`).

## Root Cause (Proven from Source)

### What `rootless_prep.cpp` actually does

`rootless_prep.cpp` does **not** strip, stub, or invoke `linkerconfig`. The only two references to `linkerconfig` in `app/src/main/cpp/rootless/rootless_prep.cpp` are comments acknowledging its absence (lines `1565` and `2298`). In addition:

1. **First-stage init is skipped**: `rootless_instance.cpp:509` executes `{"/system/bin/init", "second_stage"}` directly, bypassing first-stage init (which normally mounts `tmpfs` on `/linkerconfig`).
2. **`/linkerconfig` is never created or bound**:
   - `rootless_prep.cpp:2400` creates `{"/dev/socket", "/dev/pts", "/dev/input", "/mnt/vendor", "/mnt/product", "/run/user/1000"}` — not `/linkerconfig`.
   - `rootless_instance.cpp:467–476` (`binds()`) binds `/dev/binderfs`, `/data`, `/proc`, `/sys`, `/dev/null`, `/dev/zero`, `/dev/random`, `/dev/urandom`, `/dev/ptmx`, `/dev/pts`, and `/run/user/1000` — not `/linkerconfig`.
   - Host `/linkerconfig` is deliberately excluded (`docs/tawcroot/bootstrap-and-modules.md:33`).
3. **Flattened APEXes break stock `apexd-bootstrap` and `perform_apex_config` preconditions**:
   - `apex_flatten.cpp:258,280,286–291` extracts all `*.apex`/`*.capex` from `/system/apex`, `/system_ext/apex`, `/product/apex`, `/vendor/apex`, and `/odm/apex` into `/apex/<package>` and unlinks the original `.apex` files.
   - `rootless_prep.cpp:2403–2408` drops an empty `/dev/loop-control` placeholder so `apexd-bootstrap` exits early with 0 packages activated.
   - `rootless_prep.cpp:237–245` overrides `service apexd` with `/system/bin/vine_apex_service` (marked `disabled`, `oneshot`, `override`).
   - `apex_service_main.cpp:83–102,157–162` only writes `/apex/apex-info-list.xml` when `vine_apex_service` runs, and writes `preinstalledModulePath="/system/apex/<name>"` uniformly regardless of source partition.
4. **How Android 16/17 `init` runs `linkerconfig`**:
   - In stock Android 16/17, `init` invokes `/system/bin/linkerconfig --target /linkerconfig/bootstrap` (or `/apex/com.android.runtime/bin/linkerconfig`) during `on init` to generate bootstrap linker config, and then `perform_apex_config` runs `/apex/com.android.runtime/bin/linkerconfig --target /linkerconfig` after `apexd-bootstrap` writes `/apex/apex-info-list.xml`.
   - Note that `tawcroot` already binds host `/dev/ptmx` and `/dev/pts` (`rootless_instance.cpp:471–472`), which `logwrapper` needs (`docs/rootless-boot.md:68–69`), and already intercepts `openat("/proc/self/exe")` (`tawcroot/src/syscalls_fs.c:293–308`) specifically so bionic's `get_executable_info()` resolves real guest executable paths instead of falling back to literal `"/proc/self/exe"` (which would match no `dir.*` entry in `ld.config.txt`).
   - However, because `/linkerconfig` is not prepared, `apexd-bootstrap` activates zero APEXes, and `vine_apex_service` runs late/disabled with synthetic `apex-info-list.xml`, `linkerconfig` never produces a valid `/linkerconfig/ld.config.txt`.
5. **Important `tawcroot` mount interaction**:
   - In `tawcroot/src/mounts.c:517–520`, `api[]` protects `{"/proc", "/sys", "/dev", "/dev/shm", "/dev/pts", "/run", "/sys/fs/cgroup", "/apex"}` from being shadowed by guest `mount()` calls. `/linkerconfig` is **not** in `api[]`.
   - At `tawcroot/src/mounts.c:529–539`, if guest `init` calls `mount("tmpfs", "/linkerconfig", "tmpfs", ...)`, `tawcroot` creates an **empty backing directory** and mounts it over `/linkerconfig` — hiding any pre-generated `/linkerconfig/ld.config.txt`.

## Why Not Run Real `linkerconfig` (Strict Namespace Isolation Risk)

Running stock Android 16/17 `linkerconfig` requires both fixing early-boot ordering (`apex-info-list.xml` before `perform_apex_config`, preserving `linker.config.pb` and matching `preinstalledModulePath` entries) **and** accepting strict namespace isolation (`isolated = true` with narrow `link.*.shared_libs` allowlists).

Today every guest process shares a single flat namespace. Turning on strict isolation risks breaking components that already work:

| Component | Cross-partition dependency | Risk under strict namespaces |
| --- | --- | --- |
| Mesa / gfxstream Vulkan ICD (`libvine_vk_gfxstream.so`) | Placed in `/vendor/lib64/hw/vulkan.gfxstream.so` and `/vendor/lib64/vulkan.gfxstream.so` (`rootless_prep.cpp:2295–2303`); loaded via `android_load_sphal_library` | Fails if ICD or its transitive deps sit outside `sphal`/`vndk` allowlists |
| ANGLE (`libEGL_angle.so`, `libGLESv2_angle.so`) | Runs inside SurfaceFlinger and apps, opens `vulkan.gfxstream.so` through `libvulkan` | Fails if `sphal` is not `visible = true` or lacks vendor/system search paths |
| Audio HAL (`vine_hal_service` in `/vendor/bin/hw/`) | Wraps passthrough `android.hardware.audio@4.0/7.1-impl.so` and links PulseAudio client (`rootless_prep.cpp:330–356`) | Blocked if vendor binary cannot resolve system/vendor libs |
| Custom HALs in `/vendor/bin/hw/` | `vendor.waydroid.task@1.0-service`, `vendor.waydroid.power-service` (`rootless_prep.cpp:362–378`) | May load non-VNDK system libs |
| SurfaceFlinger | Needs `/system_ext/lib64/libdisplayconfig.system.qti.so` plus patched `hwcomposer.waydroid.so` and `gralloc.default.so` | Fails to load `system_ext` or vendor HAL libs if `isolated = true` |
| `vold` | `setenv LD_PRELOAD /system/lib64/libvine_vold_shim.so` (`rootless_prep.cpp:1576`) | Preload visibility across namespaces can break if strict |
| `app_process` / `monkey` | Needs `libnativeloader.so`, `libart.so`, `libandroidicu.so`, bionic libs from `/apex/*` | Fails today without APEX search paths |

## Chosen Fix: Permissive Generated `/linkerconfig/ld.config.txt`

Add a small, deterministic C++17 generator in `app/src/main/cpp/rootless/linkerconfig_gen.{h,cpp}` that runs during rootfs prep immediately after `flatten_apex_files()`:

- Creates `<rootfs>/linkerconfig` (`0755`) and writes `<rootfs>/linkerconfig/ld.config.txt` (`0644`) atomically via temp file + `rename()`.
- Dynamically scans `<rootfs>/apex/<name>/` (sorted for reproducible output) and includes `/apex/<name>/${LIB}` when `lib64/` or `lib/` exists, plus `/apex/<name>/${LIB}/bionic` when `bionic/` exists (e.g. `com.android.runtime`).
- Maps `dir.default = /` to a single `[default]` section with `additional.namespaces = sphal,vndk,rs`.
- Sets `isolated = false` and `permitted.paths = /system:/system_ext:/product:/vendor:/odm:/apex:/data` on `default`, `sphal`, `vndk`, and `rs`.
- Links `default` to `sphal,vndk,rs` with `allow_all_shared_libs = true`, and marks `sphal`, `vndk`, and `rs` `visible = true` so `android_load_sphal_library("vulkan.gfxstream.so")` finds `/vendor/lib64/hw/vulkan.gfxstream.so` directly.
- Uses `${LIB}` so bionic resolves `lib64` for 64-bit processes and `lib` for 32-bit processes from one file.
- Search order:
  - `default`: `/system/${LIB}:/system_ext/${LIB}:/product/${LIB}:/vendor/${LIB}:/odm/${LIB}:/vendor/${LIB}/hw:/odm/${LIB}/hw:<sorted /apex/*>`
  - `sphal`/`vndk`/`rs`: `/vendor/${LIB}:/vendor/${LIB}/hw:/odm/${LIB}:/odm/${LIB}/hw:/system/${LIB}:/system_ext/${LIB}:/product/${LIB}:<sorted /apex/*>`

This fixes `monkey` / `app_process` / `screencap` / `surfaceflinger` / `libvulkan` `sphal` lookups, silences the linker warning, requires zero changes to `apexd` or `init`, and avoids strict-isolation regressions across OEM GSIs (ColorOS 17, OneUI 9.5, OriginOS, LineageOS 20–23).

### Alternatives Rejected

- **Stock `linkerconfig` binary**: High risk of strict-isolation breakage and version drift across A16/17 OEM GSIs; requires ordering `apex-info-list.xml` before `perform_apex_config`.
- **Global `LD_LIBRARY_PATH`**: Does not silence the linker warning, does not create the `sphal` namespace, and is ignored for `AT_SECURE` transitions.

## Integration (Not Edited Here)

Because `rootless_prep.cpp`, `CMakeLists.txt`, and `tawcroot/src/mounts.c` are outside this task's owned files, apply these minimal edits to wire the generator in:

1. **`app/src/main/cpp/CMakeLists.txt`** (inside `add_library(vine_core STATIC ...)`, right after line `64`):
   ```cmake
       rootless/apex_flatten.cpp
       rootless/linkerconfig_gen.cpp
   ```
2. **`app/src/main/cpp/rootless/rootless_prep.cpp`**:
   - Add `#include "linkerconfig_gen.h"` next to `#include "apex_flatten.h"` (line `3`).
   - Right after `flatten_apex_files(...)` (line `1373`):
     ```cpp
     if (!generate_linkerconfig(R, error)) return false;
     ```
3. **`tawcroot/src/mounts.c`** (recommended if `data/mount-debug.log` shows `init` mounting `tmpfs` over `/linkerconfig`):
   - Add `"/linkerconfig"` to `api[]` at lines `517–520` (same pattern as `"/apex"` on line `519`).

## Risks and Mitigations

| Risk | Mitigation |
| --- | --- |
| Guest `init` executes `mount tmpfs /linkerconfig`, shadowing the generated file (`tawcroot/src/mounts.c:529–539`). | Check `data/mount-debug.log` on first boot (already written by `mounts.c:479–497`). If `/linkerconfig` appears, add `"/linkerconfig"` to `api[]` in `tawcroot/src/mounts.c:517–520`. |
| Duplicate SONAME across partitions (e.g. a stub or older lib in `/vendor/lib64` vs `/system/lib64`). | `default` searches `/system`, `/system_ext`, `/product` before `/vendor`, `/odm`, `/apex`; vendor-facing `sphal`/`vndk`/`rs` search `/vendor`, `/odm` first. |
| Large `search.paths` line when many APEXes are flattened. | Only directories that actually contain `lib64/` or `lib/` (or `bionic/`) are emitted; entries are deduplicated and sorted. |
| Syntax mismatch on a specific Android version's bionic linker parser. | Verify on-device with a trivial binary (`true`/`id`) and check that the warning disappears with no `dlopen` or `CANNOT LINK` errors. |

## On-Device Test Plan

1. **Check file creation & mount shadowing**:
   - Confirm `<rootfs>/linkerconfig/ld.config.txt` exists (`0644`) after prep.
   - After boot, check guest `/data/mount-debug.log` for any `mount target=/linkerconfig`.
2. **Confirm linker warning is gone**:
   - Run `/system/bin/id` or `/system/bin/sh -c true` inside the guest; verify `linker: Warning: failed to find generated linker configuration` is absent.
3. **Verify previously broken commands without `LD_LIBRARY_PATH`**:
   - `monkey --help` (previously failed with `CANNOT LINK EXECUTABLE app_process: library libnativeloader.so not found`).
   - `screencap -p /data/local/tmp/lc_test.png` (without `LD_LIBRARY_PATH`).
4. **Verify graphics, audio, and HAL regressions**:
   - Confirm SurfaceFlinger starts and reaches `sys.boot_completed=1` with display rendering (ANGLE + `vulkan.gfxstream.so` via `sphal`).
   - Confirm `vine_hal_service` (audio), `task-hal-1-0`, `vendor.power-hal-aidl` (when present), and `vold` (with `LD_PRELOAD`) stay running without new `CANNOT LINK` or `dlopen` errors in `logcat`.

## Rollback

- **Immediate on-device rollback**: remove or rename `<rootfs>/linkerconfig/ld.config.txt` and restart the instance (reverts immediately to the prior flat default-namespace fallback).
- **Code rollback**: remove the `generate_linkerconfig(R, error)` call in `rootless_prep.cpp` and `rootless/linkerconfig_gen.cpp` from `CMakeLists.txt`.
