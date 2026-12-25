# Android 11–17 AOSP Survey for Rootless OEM GSI Bring-Up (`tawcroot`)

> **Scope:** AOSP-source-grounded survey of changes across Android **11 (R, API 30)**, **12/12L (S/Sv2, API 31–32)**, **13 (T, API 33)**, **14 (U, API 34)**, **15 (V, API 35)**, **16 (Baklava, API 36)**, and **17 (Cinnamon Bun / CP4A, API 37)** that affect booting an OEM GSI inside an unrooted container with a fake root filesystem (`tawcroot`).
>
> **No guest image rule:** No new byte-patch JSON files were added to `strategies/patch-packs/` because no guest binary image is present in this workspace to derive verified `offset`/`expect` bytes. Concrete patch-pack entries below are **proposals** showing target file, prop/anchor, and `match` conditions, structured as a **Morphe/ReVanced-style swarm of single-purpose micro-patches** aligned with [`notes/patch-pack-taxonomy.md`](../patch-pack-taxonomy.md).

---

## Confidence Legend

Every claim in this document is tagged with its verification basis:

| Tag | Meaning |
|-----|---------|
| **[V-AOSP]** | Verified against `android.googlesource.com` / AOSP source URL returned during this survey |
| **[V-REPO]** | Verified directly against `anYemu` source code, `strategies/patch-packs/*.json`, or bring-up logs in `notes/` |
| **[I]** | Inferred from AOSP release conventions, OEM GSI behavior, or adjacent code; needs direct check on a target branch or guest binary |

---

## 1. Quick Timeline Matrix (Android 11 → 17)

| Area | A11 (API 30) | A12/12L (API 31–32) | A13 (API 33) | A14 (API 34) | A15 (API 35) | A16 (API 36) | A17 (API 37) |
|------|--------------|---------------------|--------------|--------------|--------------|--------------|--------------|
| **init** | `use_memfd`, `reboot_on_failure`, `interface aidl` documented/used | APEX `init.rc` expansion | Parallel service start / `ro.zygote` 64-bit trend | 64-bit-only `zygote64` common | OEM `init.rc` forces `sys.use_memfd=false` on older kernels | More AIDL HAL `interface aidl` triggers | Tighter APEX/service waits (`mdnsd_netbpfload`, etc.) |
| **apex / linkerconfig** | `linkerconfig` generates `/linkerconfig/ld.config.txt` | `/linkerconfig/apex.libraries.txt` consumed by `libnativeloader` | `ro.apex.updatable` flattening still common in containers | More modules migrated into APEX | 16 KB ELF alignment inside APEX | Static fallback breaks SPHAL lookup | `ld.config.txt` required for `vulkan.gfxstream.so` SPHAL |
| **netd / bpf** | Legacy `/sys/fs/bpf` + `netd` | `offload.o` (S) BPF slot | `offload@mainline.o` (T+) & mainline `netbpfload` | `netbpfload` enabled on U QPR2 (24Q1); `BpfMap`/`BpfMapRO` | `netbpfload` mainline API V/35+; KeySize/ValueSize/OFD checks | OEM/QTI BPF maps (`SemApeController`, `l4s_*`) abort on stub mismatch | LocalNet/Loopback ringbuf & poll checks in `service-connectivity` |
| **zygote** | `zygote64_32` / `zygote64`, `--abi-list=` | Secondary zygote optional | `ro.zygote=zygote64` on 64-bit-only | `forkSystemServer` hardened; 32-bit dropped on many SoCs | 64-bit-only default on flagship GSIs | `ro.zygote.disable_gl_preload=true` needed under GPU shim | Same + stricter binder/GL preload behavior |
| **graphics** | Gralloc HIDL 2/3/4 | HIDL 4.0 + early AIDL | AIDL Allocator/Mapper emerging | `IMapper5` / AIDL gralloc (minigbm) | **16 KB (16384 B) page size** (`PRODUCT_MAX_PAGE_SIZE_SUPPORTED := 16384`) | `ro.sf.init.lcd_density` read by SF | `ro.hardware.egl=angle` default, `ro.sf.init.lcd_density`, `libvulkan` SPHAL path |
| **memory / props** | `sys.use_memfd` (ashmem→memfd) | `heapsize` vs `heapgrowthlimit` | `low_ram` disables features/heaps | Same | 16 KB increases RSS/padding | Higher default OEM heap props | `dalvik.vm.heapsize` tuned per ROM profile |

---

## 2. Subsystem-by-Subsystem Survey

### 2.1 `init` (rc language, triggers, parallel start, `ro.zygote`)

| Change | First Landed / Window | AOSP Path / Reference | Tag | Observable Failure in `tawcroot` | Fix Class |
|--------|----------------------|-----------------------|-----|----------------------------------|-----------|
| `use_memfd` option / `sys.use_memfd` | A10–A11+ | `platform/system/core` — `rootdir/init.rc`, `init/README.md` (`https://android.googlesource.com/platform/system/core/+/refs/heads/master/rootdir/init.rc`) | **[V-AOSP]** / **[V-REPO]** (`rootless_prep.cpp:410,906,922`) | If `sys.use_memfd=false` (OEM `init.rc` overrides it), `libcutils` falls back to `/dev/ashmem`, which fails or mismatches boot_id inside an unrooted container | **(a)** ROM profile `init_props: ["sys.use_memfd=true"]` + **(b)** `generic-init-force-use-memfd` micro-patch / **(c)** `rootless_prep.cpp` rewrite (already present) |
| `reboot_on_failure` action modifier | A11+ | `platform/system/core` — `init/README.md` & `rootdir/init.rc` (e.g. `reboot_on_failure reboot,boringssl-self-check-failed`) | **[V-AOSP]** | Critical services (e.g. boringssl self-check, `apexd`, `netbpfload`) trigger reboot/abort loop when container lacks kernel feature | **(c)** `tawcroot` fake init must treat `reboot_on_failure` as log+continue (or strip via init rc transform) |
| `interface aidl <instance>` service declaration | A11+ (expanded A12–A17) | `platform/system/core` — `init/README.md` (`interface aidl <instance name>` registered with `servicemanager`) | **[V-AOSP]** | Init parser rejects unknown `interface aidl` syntax or blocks `wait_for_prop` / lazy HAL triggers waiting on a never-registered AIDL instance | **(a)** `init_strip_waits` / `init_disable_services` in `rom-profiles.json` + **(c)** init parser support for `interface aidl` |
| `exec_start` & property triggers (`on property:...`) | A11–A17 (growing use by APEXes) | `platform/system/core` — `rootdir/init.rc`, `init/README.md` | **[I]** (exact A11–A17 trigger additions not individually diffed here) | `exec_start bpfloader` / `exec_start netbpfload` / `wait_for_prop mainline.bpf.loaded 1` stalls boot indefinitely if stubbed service never sets the prop | **(a)** `init_strip_waits` + **(c)** `tawcroot` init property-trigger engine |
| Parallel service start / OEM `wait_for_prop` across APEX `.rc` files | A12–A17 | `platform/system/core` (`init`) + `/apex/*/etc/*.rc` | **[V-REPO]** (`rootless_profile.h:67-72` applies wait strips recursively across rootfs `.rc`) | OEM/APEX `.rc` waits (e.g. `netbpfload`, `vendor_init_as_system`, `mdnsd_netbpfload`) deadlock boot if only `/system/etc/init/hw/init.rc` is patched | **(c)** Recursive rootfs `.rc` strip (already in `apply_init_wait_strips_rootfs`) + **(a)** per-ROM `init_strip_waits` |
| `ro.zygote` (`zygote64_32` → `zygote64`) | A11 (dual) → A13–A15 (64-bit-only common) | `platform/frameworks/base` & `platform/system/core` `init.zygote*.rc` | **[V-REPO]** (`rootless_prep.cpp:765` rewrites `ro.zygote=zygote64`) / **[I]** (exact per-version deprecation commits not fetched) | Attempting to launch `zygote` (32-bit secondary) fails on 64-bit-only container runtime or mismatches ABI list | **(a)** `init_props: ["ro.zygote=zygote64"]` / **(c)** `rootless_prep.cpp` rewrite (already present) |

---

### 2.2 `apex` / `apexd` / `linkerconfig`

| Change | First Landed / Window | AOSP Path / Reference | Tag | Observable Failure in `tawcroot` | Fix Class |
|--------|----------------------|-----------------------|-----|----------------------------------|-----------|
| Dynamic `/linkerconfig/ld.config.txt` generated at boot instead of static `/system/etc/ld.config.txt` | A11 (API 30) | `platform/system/linkerconfig` (replaces static ld.config generation) | **[V-AOSP]** / **[V-REPO]** (`linkerconfig_gen.cpp:110,169-173`) | Without `/linkerconfig/ld.config.txt`, `android_load_sphal_library(...)` falls back to default namespace and fails to locate `/vendor/lib64/hw/*.so` (e.g. `vulkan.gfxstream.so`) or APEX libs | **(c)** `linkerconfig_gen.cpp` generates `<rootfs>/linkerconfig/ld.config.txt` atomically |
| `/linkerconfig/apex.libraries.txt` consumed by `libnativeloader` | A12+ (API 31+) | `platform/system/linkerconfig` (`### /linkerconfig/apex.libraries.txt` — lists public libs provided by APEXes) | **[V-AOSP]** | Apps / `system_server` fail `dlopen` on APEX-exported native libraries when `apex.libraries.txt` is missing or stale | **(c)** Generate `/linkerconfig/apex.libraries.txt` alongside `ld.config.txt` (extension to `linkerconfig_gen.cpp`) |
| `ro.apex.updatable` (flattened vs mountable APEXes) | A11–A17 | `platform/system/apex` (`apexd`) | **[V-REPO]** (`strategies/rom-profiles.json:130`, `apex_flatten.cpp`) | Unrooted container cannot loop-mount `.apex` squashfs/ext4 images via `dm-verity`; boot hangs waiting on `apexd` | **(a)** `init_props: ["ro.apex.updatable=false"]` + **(c)** `apex_flatten.cpp` pre-flattens APEX payloads |
| `ro.linkername` / custom linker namespace lookups | A12–A17 | `platform/system/linkerconfig` | **[I]** (no explicit `ro.linkername` match found on `android.googlesource.com/platform/system/linkerconfig` in this survey; verify on target OEM branch) | OEM-specific linker namespace config can reject unregistered vendor/SPHAL libraries | **(c)** Ensure `linkerconfig_gen.cpp` covers `sphal`, `vndk`, `default`, and `com_android_*` APEX namespaces |

---

### 2.3 `netd` / `bpf`

| Change | First Landed / Window | AOSP Path / Reference | Tag | Observable Failure in `tawcroot` | Fix Class |
|--------|----------------------|-----------------------|-----|----------------------------------|-----------|
| Slot-based BPF program versioning (`offload.o` vs `offload@mainline.o`) | A12 (`offload.o`) → A13+ (`offload@mainline.o`) | `platform/packages/modules/Connectivity` & `platform/system/bpf` | **[V-AOSP]** | Mainline `netbpfload` expects `@mainline.o` pinned programs and versioned BPF paths; missing or wrong-slot pinned objects cause `netd` / `ConnectivityService` aborts | **(c)** `tawcroot` stub `/sys/fs/bpf` population matching version slot + **(b)** micro-patches for `libnetd_updatable_init` |
| `netbpfload` migration & mainline enablement | A14 QPR2 (24Q1) → A15 (API 35+ mainline) | `platform/packages/modules/Connectivity` (`netbpfload`) | **[V-AOSP]** / **[V-REPO]** (`notes/oneui95-bringup.md:17`) | `libnetd_resolv.so` aborts with `FATAL: init.svc.mdnsd_netbpfload=stopped, yet !mainlineNetBpfLoadDone` | **(a)** `init_strip_waits` + **(b)** `generic-tethering-libnetd-resolv-dns-init.json` / `libnetd_updatable` micro-patch |
| `BpfMap` / `BpfMapRO` metadata & KeySize/ValueSize/OFD checks | A12–A17 | `platform/system/bpf/libbpf/include/bpf/BpfMap.h` (`https://android.googlesource.com/platform/system/bpf/+/75b410bdf186263fa4e05e079bfba44578622c33/libbpf/include/bpf/BpfMap.h`) | **[V-AOSP]** (BpfMap.h URL; note: `abortOnMismatch` symbol was **not** found in the indexed upstream `BpfMap.h` revision) / **[V-REPO]** (`originos-first-boot.md:68,71`, `oneui95-bringup.md:114-115,131`, `rom-all-fixes.md:20`) | `system_server` or `netd` SIGABRT: `BpfMapRO<...>::abortOnMismatch` or `nativeBpfFdGet KeySize/ValueSize failed: errno 77 (EBADFD)` when stub BPF memfds return wrong/zero key/value sizes or reject `F_OFD_SETLK` | **(c)** Type stub maps in `tawcroot` (long-term highest leverage) + **(b)** per-build micro-patches (`*-bpfjni-keysize.json`, `*-bpfjni-valuesize.json`, `*-bpfjni-ofd-setlk.json`) |
| `libnetworkstats.so` & OEM/QTI BPF map init (`SemApeController`, `l4s_*`, `oem_uid_owner_map`) | A15–A17 (OEM GSIs) | OEM extensions on `platform/system/netd` & `Connectivity` | **[V-REPO]** (`rom-all-fixes.md:20`, `oneui95-netd-controllers-init-*.json`) | `netd` aborts/exits during `Controllers::init()` or `libnetworkstats` aborts on missing `map_netd_configuration_map` | **(c)** Map metadata table in `tawcroot` + **(b)** per-build micro-patches (`generic-tethering-libnetworkstats-abort-*.json`, `oneui95-netd-controllers-init-*.json`) |
| fd-based netlink & `RTM_NEWADDR` / `localnet` ringbuf / loopback poll | A13–A17 | `platform/packages/modules/Connectivity` (`NetlinkUtils`, `service-connectivity`) | **[V-AOSP]** (NetlinkUtils + `BPF_F_RDONLY` / `RTM_NEWADDR`) / **[V-REPO]** (`coloros17-service-connectivity-localnet-ringbuf.json`, `oneui95-service-connectivity-loopback-poll.json`) | `service-connectivity` aborts on BPF ringbuf or loopback poll syscall unsupported in unrooted container; `netd` `sendNetlink` fails | **(b)** Per-build micro-patches (`*-service-connectivity-localnet-ringbuf.json`, `*-service-connectivity-loopback-poll.json`, `generic-tethering-netd-route-sendnetlink.json`) + **(c)** `tawcroot` netlink emulation |

---

### 2.4 `zygote`

| Change | First Landed / Window | AOSP Path / Reference | Tag | Observable Failure in `tawcroot` | Fix Class |
|--------|----------------------|-----------------------|-----|----------------------------------|-----------|
| `--abi-list=` passed from `init.zygote*.rc` to `ZygoteInit.main()` → `forkSystemServer()` | A11–A17 | `platform/frameworks/base` — `core/java/com/android/internal/os/ZygoteInit.java` | **[V-AOSP]** (summary confirmed) | Mismatch between `ro.zygote`, `--abi-list`, and container arch (arm64-only vs arm64+arm32) causes `system_server` fork failure or missing native lib crashes | **(a)** `init_props` (`ro.zygote=zygote64`) + **(c)** `rootless_prep.cpp` `ro.zygote` rewrite |
| Secondary zygote (`zygote_secondary` / 32-bit) optional → dropped on 64-bit-only targets | A13–A15 | `platform/system/core` (`init.zygote64_32.rc` vs `init.zygote64.rc`) | **[I]** | Boot waits for or crashes launching 32-bit secondary zygote when container only ships 64-bit shims | **(a)** `init_disable_services` + `ro.zygote=zygote64` |
| `forkSystemServer` UID/GID/capabilities/runtime-flag checks | A11–A17 | `platform/frameworks/base` (`Zygote.forkSystemServer()`) | **[V-AOSP]** (mechanism) / **[I]** (exact A14–A17 tightening commits not fetched) | Unrooted container lacks real kernel `CAP_*` sets or `setgroups`/`setresuid` privilege; zygote aborts when dropping capabilities or checking `prctl` | **(c)** `tawcroot` syscall emulation (`capset`, `prctl`, uid/gid virtualization) |
| GL preload during zygote init | A15–A17 (under GPU shim) | `platform/frameworks/base` (`ZygoteInit.preloadClasses` / `ro.zygote.disable_gl_preload`) | **[V-REPO]** (`rootless_prep.cpp:409`) | Preloading EGL/GLES inside zygote crashes or hangs before `SurfaceFlinger` / host `gfxstream` bridge is ready | **(a)** `ro.zygote.disable_gl_preload=true` (already emitted when `gpu=true`) |

---

### 2.5 `graphics` (Gralloc/Mapper, minigbm, ANGLE, LCD density, 16 KB, Vulkan)

| Change | First Landed / Window | AOSP Path / Reference | Tag | Observable Failure in `tawcroot` | Fix Class |
|--------|----------------------|-----------------------|-----|----------------------------------|-----------|
| Gralloc / Mapper HIDL 4.0 → AIDL `IAllocator` / `IMapper5` (`minigbm`) | A14–A17 | `platform/external/minigbm` — `cros_gralloc/aidl/Allocator.h` (`https://android.googlesource.com/platform/external/minigbm/+/455b7456397dff01443584b09e2fd594079e905c/cros_gralloc/aidl/Allocator.h`) | **[V-AOSP]** | Guest `SurfaceFlinger` / HWUI expects AIDL `IMapper5` / `IAllocator`, while older container shims only expose HIDL `mapper@4.0` (`mapper4_shim.cpp`), leading to black screen or SF abort | **(c)** Add/extend AIDL allocator/mapper adapter in `rootless/` (metadata tracked in `rom-profiles.json` `strategy.gralloc` / `strategy.allocator`) |
| **16 KB (16384 B) page size** (`PRODUCT_MAX_PAGE_SIZE_SUPPORTED := 16384`) | A15+ (API 35+) | `platform/build` & `platform/external/minigbm` | **[V-AOSP]** (flag name confirmed) / **[I]** (exact minigbm alignment diff not inspected) | ELF binaries or gralloc buffers aligned to 4 KB fail `dlopen`/`mmap` or abort under 16 KB page-size expectation; conversely 16 KB OEM GSIs may waste memory or fail `mmap` alignment checks in host bridge | **(c)** `tawcroot` / host bridge page-alignment handling; check `ELF p_align` when preparing rootfs |
| `ro.sf.init.lcd_density` read by `SurfaceFlinger` | A16+ / A17 | `platform/frameworks/native` — `services/surfaceflinger/SurfaceFlinger.cpp` | **[V-AOSP]** (file referenced) / **[V-REPO]** (`rootless_prep.cpp:418-421`) | Only setting legacy `ro.sf.lcd_density` leaves A16+/A17 SurfaceFlinger logging missing `ro.sf.init.lcd_density` and falling back to wrong DPI / clipped QS tiles | **(a)** `display.logical_density` → emit both `ro.sf.lcd_density` and `ro.sf.init.lcd_density` (already emitted in `rootless_prep.cpp:418-421`) |
| `ro.hardware.egl=angle` default + Vulkan HWUI/RenderEngine | A16–A17 | Google vendor image evidence (`ro.hardware.egl=angle`, `ro.hwui.use_vulkan=true`, `debug.renderengine.vulkan=true`) | **[V-AOSP]** / **[V-REPO]** (`rootless_prep.cpp:402,409`, `originos-first-boot.md:133`) | `ro.hardware.egl=angle` requires a working Vulkan ICD (`VK_VERSION_1_0`+); if `gfxstream` check fails (`VK_VERSION_1_0 check failed`), SurfaceFlinger/HWUI fails to initialize | **(a)** ROM profile props (`ro.hardware.egl`, `ro.hardware.vulkan`, `ro.hwui.use_vulkan`) + **(c)** `gfxstream`/lvp fallback |
| Vulkan loader SPHAL path (`vulkan.gfxstream.so` in `/vendor/lib64/` vs `/vendor/lib64/hw/`) | A17 | `platform/frameworks/native` (`vulkan/libvulkan`) + `linkerconfig` | **[V-REPO]** (`rom-all-fixes.md:22`, `rootless_prep.cpp:2094`, `linkerconfig_gen.cpp:127`) | Without generated `/linkerconfig/ld.config.txt`, `android_load_sphal_library("vulkan.gfxstream.so")` searches `/vendor/lib64`, not `/vendor/lib64/hw` | **(c)** `linkerconfig_gen.cpp` SPHAL path **and** copy/symlink `vulkan.gfxstream.so` into both `/vendor/lib64/` and `/vendor/lib64/hw/` (already in `rootless_prep.cpp`) |

---

### 2.6 Memory & Runtime Props (`sys.use_memfd`, `ro.config.low_ram`, heap props)

| Change | First Landed / Window | AOSP Path / Reference | Tag | Observable Failure in `tawcroot` | Fix Class |
|--------|----------------------|-----------------------|-----|----------------------------------|-----------|
| `sys.use_memfd=true` (`ashmem_create_region` uses `memfd_create` instead of `/dev/ashmem`) | A10–A11+ (persistent OEM overrides in A14–A17) | `platform/system/core` (`libcutils/ashmem-dev.cpp`) | **[V-AOSP]** (behavior) / **[V-REPO]** (`rootless_prep.cpp:410,906,922`) | `/dev/ashmem` absent or restricted in unrooted container; if OEM `init.rc` sets `sys.use_memfd=false`, binder/surface/audio shared buffers fail | **(a)** `init_props: ["sys.use_memfd=true"]` + **(c)** override OEM `init.rc` `setprop sys.use_memfd false` |
| `ro.config.low_ram` | A11–A17 | `platform/frameworks/base` (ActivityManager / PackageManager / SystemUI) | **[I]** (exact A11–A17 deltas not diffed) | Setting `ro.config.low_ram=true` aggressively disables OEM animations, blurs, split-screen, or widget services; leaving it `false` under tight host RAM triggers `lmkd` kills | **(a)** Per-ROM `identity_props` / `init_props` tuning (paired with `vine_lmkd.c`) |
| `dalvik.vm.heapsize` vs `dalvik.vm.heapgrowthlimit` | A11–A17 | `platform/art` / `build/make/target/product/` | **[V-AOSP]** (semantics) / **[V-REPO]** (`TELEPHONY_BRIDGE_DESIGN.md:82`, `rom-profiles.json`) | Too-low `heapgrowthlimit` OOMs `system_server` / SystemUI during first boot DEX/icon load; too-high `heapsize` trips host memory guard (`HostMemoryGuard.kt`) | **(a)** Per-ROM `identity.props` in `rom-profiles.json` (`dalvik.vm.heapsize`, `dalvik.vm.heapgrowthlimit`) |

---

## 3. Top 10 Changes Ranked by Cross-Version Leverage

| Rank | Change | Versions Affected | Fix Class | Why It Has the Highest Leverage |
|------|--------|-------------------|-----------|---------------------------------|
| **1** | **BPF map metadata typing + `netbpfload` / `libnetd_updatable` stub semantics** | A12–A17 (peaks A14–A17) | **(c)** engine + **(b)** micro-patch swarm | Single largest source of `system_server` / `netd` / `Connectivity` SIGABRTs across *every* modern OEM GSI (`OneUI`, `ColorOS`, `OriginOS`). Fixing map metadata (`KeySize`/`ValueSize`/`OFD`) in `tawcroot` eliminates dozens of brittle per-build byte patches. |
| **2** | **Dynamic `/linkerconfig/ld.config.txt` + `apex.libraries.txt` generation** | A11–A17 | **(c)** engine (`linkerconfig_gen.cpp`) | Unblocks SPHAL (`vulkan.gfxstream.so`), VNDK, and APEX-exported native libraries for every A11+ GSI in one generator. |
| **3** | **Recursive APEX/OEM `.rc` `wait_for_prop` & `init_disable_services` handling** | A11–A17 | **(c)** engine + **(a)** `rom-profiles.json` | Eliminates indefinite boot hangs across all OEMs (`netbpfload`, `mdnsd_netbpfload`, `vendor_init_as_system`, vibrator/BT HAL waits) without shipping code. |
| **4** | **`sys.use_memfd=true` enforced over OEM `init.rc` overrides** | A11–A17 | **(a)** + **(c)** | Every unrooted container lacks `/dev/ashmem`; one rule unblocks binder/SurfaceFlinger/audio buffer sharing across 7 Android versions. |
| **5** | **`ro.apex.updatable=false` + APEX flattening (`apex_flatten.cpp`)** | A11–A17 | **(a)** + **(c)** | Unrooted containers cannot loop-mount `.apex` images; flattening makes every mainline module directly readable under `/apex/`. |
| **6** | **Gralloc/Mapper AIDL (`IMapper5` / `IAllocator`) support alongside HIDL 4.0** | A14–A17 | **(c)** engine + **(a)** metadata | Future-proofs graphics bring-up as Android 14–17 GSIs drop HIDL gralloc4 fallback. |
| **7** | **16 KB page-size alignment (`PRODUCT_MAX_PAGE_SIZE_SUPPORTED := 16384`)** | A15–A17+ | **(c)** engine | Silent/hard ELF and buffer alignment failures on every A15+ flagship GSI if not handled at rootfs/bridge layer. |
| **8** | **ANGLE + Vulkan loader path (`ro.hardware.egl=angle`, `vulkan.gfxstream.so` dual path)** | A16–A17 | **(a)** + **(c)** | Prevents black screen / `VK_VERSION_1_0 check failed` on A16/A17 GSIs where ANGLE is default. |
| **9** | **`ro.zygote=zygote64` + `--abi-list` coherence + `ro.zygote.disable_gl_preload=true`** | A11–A17 | **(a)** + **(c)** | Single coherent zygote setup avoids 32-bit secondary failures and early GL preload deadlocks. |
| **10** | **`ro.sf.init.lcd_density` + `dalvik.vm.heapsize` / `heapgrowthlimit` / `low_ram` profile props** | A11–A17 (`lcd_density`: A16+) | **(a)** `rom-profiles.json` | Pure data fix for UI clipping, `system_server` OOMs, and host memory pressure across all versions. |

---

## 4. Morphe / ReVanced-Style Micro-Patch Swarm Taxonomy (A11 → A17+)

Aligned directly with [`notes/patch-pack-taxonomy.md`](../patch-pack-taxonomy.md):

- **Design rule:** **One tiny, single-purpose change per pack** (one byte patch, one prop, one feature removal, or one init-service tweak). Never bundle unrelated fixes into a monolithic pack.
- **Tight `match`:** Scope generic AOSP patches by version window (`ro.build.version.sdk` `prefix`/`equals`) and OEM/binary byte patches by exact build fingerprint/display ID/incremental + byte-exact `expect`. A non-matching pack must record `skipped` and no-op.
- **Naming convention:** `<scope>-<subsystem>-<what>.json`
  - `<scope>`: `generic` (or versioned `android11`..`android17`) for platform-wide AOSP behavior; `<rom>` (`coloros17`, `oneui95`, `originos16`, `nothing16`, `derpfest17`, `risingos`) for OEM/build-specific patches.
  - `<subsystem>`: `init`, `zygote`, `apex`, `linker`, `netd`, `bpf`, `connectivity`, `graphics`, `memory`, `vold`, `camera`, `binder`.
  - `<what>`: short kebab-case description of the single change (e.g. `bpfjni-keysize`, `lcd-density`, `force-use-memfd`).
- **Engine vs Data boundary:**
  - Put in **`rom-profiles.json` (a)**: props, `init_strip_waits`, `init_disable_services`, `remove_features`, display density/size, heap limits.
  - Put in **`strategies/patch-packs/*.json` (b)**: byte-exact, build-matched micro-patches derived from a real artifact (ELF `.so`/binary), with backup + idempotency.
  - Put in **`tawcroot` / `rootless/` (c)**: syscall emulation, `/sys/fs/bpf` stub map metadata, `/linkerconfig` generation, APEX flattening, gralloc/Vulkan bridges, `init` language features (`reboot_on_failure`, `interface aidl`).

### Proposed Micro-Patch Pack Catalog (No fabricated offsets — proposals only)

| Proposed Pack ID | Match Scope | Target / Anchor | One-Line Purpose | AOSP Evidence Path |
|------------------|-------------|-----------------|------------------|--------------------|
| `android11-init-force-use-memfd.json` | `ro.build.version.sdk` prefix `"3"` | `init.rc` `setprop sys.use_memfd` | Ensure `libcutils` uses `memfd` instead of absent `/dev/ashmem` | `platform/system/core/rootdir/init.rc` |
| `android12-linker-apex-libraries.json` | `sdk >= 31` (note: prop/engine check) | `/linkerconfig/apex.libraries.txt` | Provide public APEX library manifest for `libnativeloader` | `platform/system/linkerconfig` |
| `android13-bpf-slot-mainline.json` | `sdk` prefix `"33"`..`"37"` | `/sys/fs/bpf` slot `@mainline.o` | Align pinned BPF object slot names with T+ mainline `netbpfload` | `platform/packages/modules/Connectivity` |
| `android14-netd-netbpfload-wait.json` | `sdk` prefix `"34"`..`"37"` | `*.rc` `wait_for_prop` on `mdnsd_netbpfload` | Prevent boot deadlock when `netbpfload` is stubbed | `platform/packages/modules/Connectivity` |
| `android15-graphics-16kb-align-check.json` | `sdk` prefix `"35"`..`"37"` | guest rootfs check / report | Flag 4 KB-aligned binaries or gralloc allocations under 16 KB GSIs | `platform/external/minigbm` (`PRODUCT_MAX_PAGE_SIZE_SUPPORTED`) |
| `android16-graphics-init-lcd-density.json` | `sdk` prefix `"36"`..`"37"` | prop `ro.sf.init.lcd_density` | Satisfy A16+/A17 SurfaceFlinger DPI property lookup | `platform/frameworks/native/services/surfaceflinger/SurfaceFlinger.cpp` |
| `android17-graphics-angle-egl.json` | `sdk` equals `"37"` | prop `ro.hardware.egl=angle` | Match A17 ANGLE default (requires working Vulkan ICD) | Google A17 vendor image evidence |
| `<rom>-bpf-keysize.json` | exact build fingerprint/id | `libnet_utils_device_common_bpfjni.so` | Skip `KeySize` check on stub BPF memfd (existing pattern: `oneui95-bpfjni-keysize.json`) | `platform/system/bpf/libbpf/include/bpf/BpfMap.h` |
| `<rom>-bpf-valuesize.json` | exact build fingerprint/id | `libnet_utils_device_common_bpfjni.so` | Skip `ValueSize` check on stub BPF memfd (existing pattern: `oneui95-bpfjni-valuesize.json`) | `platform/system/bpf/libbpf/include/bpf/BpfMap.h` |
| `<rom>-bpf-ofd-setlk.json` | exact build fingerprint/id | `libnet_utils_device_common_bpfjni.so` | Skip `F_OFD_SETLK` failure on stub BPF memfd (existing pattern: `oneui95-bpfjni-ofd-setlk.json`) | `platform/packages/modules/Connectivity` |

*(Existing repo packs already follow this exact swarm pattern — e.g. `generic-tethering-libnetd-updatable-init.json`, `oneui95-bpfjni-{keysize,valuesize,ofd-setlk}.json`, `coloros17-service-connectivity-{localnet-ringbuf,loopback-poll}.json`, `originos16-libbinder-*.json`.)*

---

## 5. Summary of Verified vs Inferred Items

- **Verified via AOSP URLs (`android.googlesource.com`):**
  - `init`: `rootdir/init.rc`, `reboot_on_failure`, `use_memfd`, `interface aidl <instance name>`
  - `linkerconfig`: `/linkerconfig/apex.libraries.txt` consumed by `libnativeloader`
  - `bpf`: `platform/system/bpf/+/75b410bdf186263fa4e05e079bfba44578622c33/libbpf/include/bpf/BpfMap.h`; slot versioning `offload.o` (S) vs `offload@mainline.o` (T+); `netbpfload` enabled U QPR2 (24Q1) and mainline V/35+
  - `zygote`: `ZygoteInit.main()` `--abi-list=` and `forkSystemServer()`
  - `graphics`: `platform/external/minigbm/+/455b7456397dff01443584b09e2fd594079e905c/cros_gralloc/aidl/Allocator.h`; `PRODUCT_MAX_PAGE_SIZE_SUPPORTED := 16384`; `SurfaceFlinger.cpp` reference; `ro.hardware.egl=angle` + `ro.hwui.use_vulkan=true` + `debug.renderengine.vulkan=true`
  - `memory`: `sys.use_memfd=true` causing `libcutils` `ashmem_create_region` to prefer memfd
- **Verified directly in `anYemu` repo:**
  - `rootless_prep.cpp`, `rootless_profile.h`, `linkerconfig_gen.cpp`, `rootless_patchpacks.h`, `strategies/rom-profiles.json`, `strategies/patch-packs/*.json`, `notes/patch-pack-taxonomy.md`, `notes/oneui95-bringup.md`, `notes/originos-first-boot.md`, `notes/rom-all-fixes.md`
  - Specifically: `BpfMapRO<...>::abortOnMismatch` observed in `originos-first-boot.md` (not found in the indexed upstream `BpfMap.h` revision)
- **Inferred / needs direct branch diff on a target AOSP checkout:**
  - Exact A11–A17 commit SHAs for `exec_start` trigger expansions, `ro.linkername`, secondary zygote deprecation commits, `forkSystemServer` capability checks per release, and `ro.config.low_ram` behavioral diffs.
