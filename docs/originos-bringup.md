# OriginOS 16 Bring-Up Notes

Status: **offline-validated only — live on-device boot NOT yet performed.**
In the workspace where this note was prepared, neither `adb`, a connected test device, nor a local OriginOS `.vrom` / `system.img` was available.

## 1. Where to Get the OriginOS Image

OriginOS is already configured in the repo's box manifest and CI factory:

- **Box manifest**: `boxes/originos.box.json`
  - **System GSI**: `https://sourceforge.net/projects/axisgsiupdates/files/originos/OriginOS-16-V2505A-compiler260720222102-05122026-AxisGSI.zip`
  - **RSS discovery**: `https://sourceforge.net/projects/axisgsiupdates/rss?path=/originos` (filter: `OriginOS-16`)
  - **Vendor**: `https://sourceforge.net/projects/waydroid-atv/files/images/vendor/waydroid_arm64/lineage-23.2-20260313-MAINLINE-waydroid_arm64-vendor.zip`
- **CI workflow**: `.github/workflows/gsi-factory.yml`
  - `originos` is included in the default `boxes` list (`nothingos16 crdroid938 coloros17 oneui originos`).
  - Trigger via `workflow_dispatch` with `boxes=originos` to download, verify, package into chunked `.vrom` parts, and publish a `factory-originos-<run>` GitHub Release.
- **Local build / discovery commands**:
  ```sh
  python3 tools/gsi_factory.py discover --names originos --output factory-plan.json
  python3 tools/gsi_factory.py prepare --box boxes/originos.box.json --plan factory-plan.json --out dist --chunk-mib 1700
  # Or from already-extracted system.img + vendor.img:
  python3 rom/build_box.py boxes/originos.box.json <images-dir> <out.vrom>
  ```

No new download script is required because `tools/gsi_factory.py` already handles discovery, download, packaging, and chunking for `boxes/originos.box.json`.

## 2. Offline Validation Performed

### Profile Schema & Parser Compatibility (`strategies/rom-profiles.json` ↔ `rootless_profile.cpp`)
- Validated JSON syntax and verified every top-level and nested key (`identity`, `display`, `waits`, `strategy`) across all five profiles is recognized by `app/src/main/cpp/rootless/rootless_profile.cpp` (0 unknown keys).
- Verified `has_match()` (`rootless_profile.cpp:315-324`) performs **case-sensitive** substring matching against guest `build.prop`.
  - Updated `originos.match` to `["com.vivo.", "OriginOS", "vivo", "V2505A"]` so AxisGSI builds advertising `V2505A` match even if `vivo`/`OriginOS` casing differs.
- Verified `apply_object()` applies `default` first, then the matched profile, with nested `display.override_below_width` overriding flat `logical_override_below_width` when present.

### Alignment with Verified Android 16/17 OEM GSI Fixes
Previously, `originos` was a minimal stub matching `nothing` (only 3 `init_strip_waits`, 1 `init_prop`, and legacy `kumquat-gralloc0`/`waydroid-ashmem`/`pulse-hal-auto` metadata). Updated `strategies/rom-profiles.json` (`originos` profile only) to include the A16/17 waits and props proven necessary on both `coloros` and `oneui`:

- **`init_strip_waits`** (flat + `waits.init_strip_waits`):
  - `ro.casefolding.adjusted`
  - `apexd.status`
  - `keystore.module_hash.sent`
  - `odsign.key.done`
  - `odsign.verification.done`
  - `bpf.progs_loaded`
  - `kcmdline.loaded`
  - `arm64.memtag.bootctl_loaded`
  - `init.svc.kcmdlinemodprobe`
- **`init_props`** (flat + `identity.props`):
  - `ro.casefolding.adjusted=1`
  - `ro.apex.updatable=false`
  - `dalvik.vm.heapsize=512m`
- **`strategy`** (declarative metadata per `rootless_profile.h:30`):
  - `gralloc`: `mapper4-passthrough`
  - `allocator`: `gralloc0-wrapped`
  - `audio`: `pulse-hal-7.1`
- **`disable_packages`**: intentionally kept conservative (`com.qti.phone`, `com.qualcomm.qti.telephonyservice`, `com.android.phone`). Per `docs/bringup-rigor.md`, do **not** add `com.google.android.gms` or `com.vivo.*` packages speculatively without a concrete crash signature from device logs.

### Generic Prep Fixes Already Active for OriginOS (`rootless_prep.cpp`)
No edits to `app/src/main/cpp/rootless/rootless_prep.cpp` were needed for offline validation; all verified generic fixes already run unconditionally for every ROM profile:

| Fix | Location in `rootless_prep.cpp` | Purpose |
| --- | --- | --- |
| Keychord FIFO stall | `drop_keychords()` (called ~line 1585) | Strips `keycodes` lines so `init` doesn't block opening input FIFOs after `class_start hal`. |
| Allocator VINTF fqname mismatch | `drop_manifest_hal_fqnames()` (~line 496, 1675) + rc disable (~line 1623-1630) | Removes undeclared `@3.0::`/`@4.0::` `graphics.allocator` entries and disables minigbm `allocator@4.0`. |
| Missing `audio_effects.xml` libs | `sanitize_audio_effects_config()` (called ~line 1452) | Strips missing effect libraries across `/vendor`, `/system`, `/odm`, `/product`, `/system_ext` to prevent `audioserver` abort. |
| Flattened APEX service | `vine_apex_service` (~line 231-236) | Replaces `apexd` for flattened APEXes (with `partition="SYSTEM"` in `apex-info-list.xml`). |
| `init_disable_services` / `init_props` / wait strips | ~line 1774-1779 | Applies profile-declared service disables, props, and recursive `.rc` wait strips (`apply_init_wait_strips_rootfs()`). |
| `wm size` / density override | Commit `9d27144` | Applies override only when profile requests it and resets stale overrides otherwise. |

## 3. Live Bring-Up Checklist (Once Image + Device Are Available)

1. Import the OriginOS `.vrom` and create a clean instance in anYemu.
2. Run the bounded probe script from `docs/bringup-rigor.md`:
   ```sh
   ADB=/path/to/adb tools/probe.sh [DEVICE_SERIAL] [INSTANCE_ID]
   ```
3. Check for OriginOS-specific blockers across all 5 Definition-of-Done stages:
   - `boot`: `init.svc.surfaceflinger=running`, `init.svc.zygote=running` (check kmsg/logcat for any Vivo-specific `wait_for_prop` or crashing vendor/OEM daemon to add to `init_disable_services`).
   - `boot_completed`: `sys.boot_completed=1`, `service.bootanim.exit=1`.
   - `launcher/SetupWizard focused`: verify `dumpsys window` `mCurrentFocus`. Check whether `display.override_below_width: 720` causes partial-draw scaling issues like OneUI 9.5 (if so, set `display.override_below_width: 0`).
   - `no new system_server crashes for 5 min`: inspect `rootless/data/system/dropbox` and `rootless/data/tombstones` for `com.google.android.gms` (`No apex package name found`), `com.android.bluetooth`, or `com.vivo.*` crashes; add only confirmed offenders to `disable_packages` with reason + date in `docs/bringup-rigor.md`.
   - `bridge smoke`: verify `gsm.*` props and `dumpsys battery`.
4. Note for `docs/bringup-rigor.md`: check `rootless_prep.cpp` for any Vivo-specific `init` netlink/SELinux/fs quirks only if observed in guest logs.
5. Also note the newer generic A17/rootless fixes already active in `rootless_prep.cpp` / `tawcroot` (`notes/rom-all-fixes.md` §1): rootfs symlink relativization (`dcbb0cc`), zygote `--abi-list` replacement (`79c278b`, `86961df`), Vulkan ICD copy to `/vendor/lib64/vulkan.gfxstream.so` (`79c278b`), ANGLE `bresenhamLineRasterization` override (`79c278b`), `hwcomposer` null-handle patch (`a8be75f`), and `NETLINK_GENERIC` stub (`3f95cf9`).
6. Cross-ROM open gaps still unverified/deferred on OriginOS as well: Location/GNSS, Sensors (experimental HAL gated behind `debug/experimental_hals`), Telephony, Camera (`85cc0f6`, gated behind `debug/experimental_hals`), and rootless snapshots/COW (`docs/rootless.md`).
7. Keep `display` facts explicit: current profile uses `logical_size: "1080x2400"`, `logical_density: 440`, `override_below_width: 720`, `refresh_hz: 0` (unverified on-device).
