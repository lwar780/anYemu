# Declarative patch packs (swarm model)

ROM and subsystem binary patches live as small, independent JSON manifests
under `strategies/patch-packs/` (packaged into APK assets as
`patch-packs/*.json`). The rootless prep runner
(`app/src/main/cpp/rootless/rootless_patchpacks.cpp`) loads every `*.json`
file, matches it against the guest's build properties, and applies guarded byte
replacements before the guest boots — after APEX flattening, so tethering
libraries are available at their `/apex/...` paths.

## Core design rule: one patch = one fact + one guard

Like Morphe/Vanced patch bundles, patch packs are structured as a **swarm** of
small, independent, single-purpose files rather than monolithic per-ROM blobs:

- **One fact:** each `*.json` file makes one narrow, reviewable byte change at
  one offset in one file (for example, skipping one `abort()` branch or
  returning `0` from one BPF init stub).
- **One guard:** each file carries its own `match` rule and `expect` byte
  guard. If the ROM doesn't match the `match` rule, the pack doesn't run. If
  the file is missing, the offset is out of range, or the bytes at `offset`
  don't match `expect`, the patch is **skipped** — never an error, never a
  corrupted binary.
- **Cross-ROM reuse:** generic patches (`generic-tethering-*.json`) match any
  Android 11–17+ build and rely on their exact `expect` bytes to activate only
  on matching binaries. OEM-specific patches carry tighter fingerprint/build-id
  guards to avoid false-positive matches across ROMs that share an AOSP base
  build id (for example, ColorOS 17 and OneUI 9.0 both report
  `CP2A.260605.016`).

Because the current schema-1 loader puts `match` at the pack level, **one JSON
file per patch** gives every patch its own independent matcher, version, and
override identity with zero C++ changes.

## How a user reads, overrides, or applies a pack

No LLM session or APK rebuild is needed to inspect or customize patches:

1. **Read a patch:** open any file in `strategies/patch-packs/<id>.json`. Every
   file is ~20 lines containing its `description`, `match` property guard,
   target `file`, `offset`, `expect` bytes, and `replace` bytes.
2. **Validate before pushing:**
   ```sh
   python3 tools/patchpack_validate.py strategies/patch-packs
   # Optional: verify target files and byte guards against an extracted rootfs
   python3 tools/patchpack_validate.py strategies/patch-packs --rootfs /path/to/rootfs
   ```
3. **Apply or override without rebuilding the APK:** push any `*.json` file to
   the app's user patch directory:
   ```sh
   adb push my-patch.json /data/user/0/com.hexadecinull.vineos/files/patch-packs/
   ```
   A user pack with the same `id` completely replaces the bundled pack; a new
   `id` adds a new patch. Files here are never overwritten by the app.
4. **Revert a patched binary:** pre-patch originals are saved under
   `<instance>/rootless/patch-backups/<guest-path>`. Deleting the extracted
   rootfs and re-running prep also restores everything cleanly.

## Lookup order and packaged paths

1. **Bundled:** assets `patch-packs/*.json` are extracted by the app to
   `<files_dir>/bundled-patch-packs/` on startup (`VineApplication.kt`).
   `strategies/` is already an `assets.srcDir` in `app/build.gradle.kts`, so
   manifests need no extra Gradle wiring. Note that extraction is flat
   (non-recursive): all packs live directly in `strategies/patch-packs/`.
2. **User override:** `<files_dir>/patch-packs/*.json`.

Packs are loaded from bundled first, then the user dir. A user pack with the
same `id` replaces the bundled pack; new ids add patches. Within one directory
files are read in sorted filename order, and duplicate pack ids are rejected.
Missing directories or malformed packs are reported but never fail prep.

## Schema (v1)

Every `*.json` file is one pack:

```json
{
  "schema": 1,
  "id": "coloros17-service-connectivity-clat-jni-onload",
  "name": "ColorOS 17 ClatCoordinator JNI_OnLoad BPF guard",
  "description": "libservice-connectivity ClatCoordinator JNI_OnLoad: skip b.eq -> abort@plt on /sys/fs/bpf/apex ownership check.",
  "version": 1,
  "match": {
    "any": [
      { "prop": "ro.build.fingerprint", "prefix": "OPPO/PLG110/" },
      { "prop": "ro.system.build.fingerprint", "prefix": "OPPO/PLG110/" }
    ]
  },
  "patches": [
    {
      "id": "coloros17-service-connectivity-clat-jni-onload",
      "description": "what this changes and why",
      "file": "/apex/com.android.tethering/lib64/libservice-connectivity.so",
      "offset": "0xbf40",
      "expect": "00 0a 00 54",
      "replace": "1f 20 03 d5"
    }
  ]
}
```

Parsing is strict (`rootless_patchpacks.cpp`): unknown keys, wrong types,
missing required fields, duplicate patch ids, odd-length hex, mismatched
`expect`/`replace` lengths, and non-absolute or `..`-containing paths reject
the whole pack.

- `schema` — must be `1`.
- `id` — required, 1–64 chars of `[A-Za-z0-9._-]`, unique per lookup priority.
- `name`, `description` — optional strings.
- `version` — required positive integer; bump when patch offsets/bytes change.
- `signature` — optional string reserved for future pack signing/verification.
- `match` — required object with `any` (OR) and/or `all` (AND) arrays of
  clauses; at least one array must be non-empty. Each clause has `prop` and
  exactly one of:
  - `equals`: build.prop value equals the string;
  - `prefix`: value starts with the string;
  - `contains`: value contains the string.
  Comparison values must be non-empty strings. Properties are parsed from the
  collected guest `build.prop` files (`/system/build.prop`,
  `/vendor/build.prop`, `/vendor/odm/etc/build.prop`); a missing property does
  not match.
- `patches` — required non-empty array of objects (by swarm convention, length
  `1` per file):
  - `id` — unique across all packs.
  - `description` — required string.
  - `file` — guest-absolute path (`/apex/...`, `/system/...`); resolved under
    the extracted rootfs.
  - `offset` — non-negative integer, or a `0x`-prefixed hex string.
  - `expect` — hex bytes currently expected at `offset` (spaces optional, an
    optional leading `0x` is allowed).
  - `replace` — hex bytes to write; must be the same length as `expect`.

## Guard, idempotency, and backups

For each patch in a matched pack, against the file's current bytes:

1. If the bytes at `offset` already equal `replace`, the patch is
   **`already-applied`** and nothing is written (idempotent across repeated
   preps).
2. Else if the bytes equal `expect`, the file is rewritten atomically with
   `replace` (preserving mode) and marked **`applied`**. Before the first
   modification, the pre-patch file is saved to
   `<instance>/rootless/patch-backups/<guest-path>`.
3. Else the patch is **`skipped`** with `expect-mismatch`; a missing file,
   out-of-range offset, or write failure is likewise skipped with a reason.
   Skip outcomes never fail prep, and a patch on a different ROM build cannot
   corrupt a binary by accident because of the `expect` guard.

## Report and log

Each prep writes `<instance>/debug/patch-report.json`:

```json
{
  "schema": 1,
  "matched_packs": ["coloros17-service-connectivity-clat-jni-onload"],
  "packs": [
    {
      "id": "coloros17-service-connectivity-clat-jni-onload",
      "version": 1,
      "source": ".../bundled-patch-packs/coloros17-service-connectivity-clat-jni-onload.json",
      "matched": true,
      "match_reason": "any: ro.build.fingerprint prefix \"OPPO/PLG110/\"",
      "patches": [
        {
          "id": "coloros17-service-connectivity-clat-jni-onload",
          "file": "/apex/com.android.tethering/lib64/libservice-connectivity.so",
          "offset": "0xbf40",
          "status": "applied",
          "reason": "expect matched",
          "backup": ".../rootless/patch-backups/apex/.../libservice-connectivity.so"
        }
      ]
    }
  ],
  "errors": [],
  "summary": {
    "loaded": 38,
    "matched": 6,
    "applied": 6,
    "already_applied": 0,
    "skipped": 0,
    "errors": 0
  }
}
```

`status` is one of `applied`, `already-applied`, or `skipped`; `skipped`
entries include a `reason` (`file-missing`, `out-of-range`, `expect-mismatch`,
`write-failed`, ...) and, for mismatches, the resulting `actual` bytes. Load
failures (invalid JSON, validation errors) appear in `errors`. A concise
summary is also logged to `prepare.log`:

```
[patch-packs] loaded=38 matched=... applied=... already-applied=... skipped=... errors=0
```

## Current bundled swarm (38 atomic patches)

| Group | Count | Match guard | Targets |
| --- | ---: | --- | --- |
| `coloros17-*.json` | 6 | `ro.build.fingerprint` or `ro.system.build.fingerprint` prefix `OPPO/PLG110/` | `libnetd_updatable.so`, `libservice-connectivity.so`, `libandroid_net_connectivity_com_android_net_module_util_jni.so` |
| `oneui95-*.json` | 10 | `ro.build.fingerprint` / `ro.build.display.id` / `ro.build.version.incremental` contains `CP4A.261205.008` | `libservice-connectivity.so`, `libnet_utils_device_common_bpfjni.so`, `/system/bin/netd` |
| `originos16-*.json` | 7 | `OriginOS 6` display id, `PD2505` release name, or `compiler260720222102` incremental | `libnetd_updatable.so`, `libservice-connectivity.so`, `libvivo_servers.so`, `libbinder.so` |
| `generic-tethering-*.json` | 15 | `ro.build.version.sdk` prefix `3` or `ro.build.version.release` prefix `1` (byte-guarded) | `libnetd_updatable.so`, `/system/bin/netd`, `libnetd_resolv.so`, `libservice-connectivity.so`, `libnetworkstats.so`, `libandroid_net_connectivity_com_android_net_module_util_jni.so` |

Tightening note: `coloros17-*` intentionally requires `OPPO/PLG110/` instead of
bare `CP2A.260605.016`, because Android 17 OneUI 9.0 images share that base
build id.

RisingOS 17 / DerpFest 17 note: no verified build fingerprints, property
signatures, or binary offsets for RisingOS 17 or DerpFest 17 exist in this
repository yet, so no fabricated OEM packs were added. The
`generic-tethering-*.json` swarm patches already attempt to match any A11–A17+
GSI whose tethering binaries share those exact bytes, and skip cleanly if they
do not.

## Data-driven vs hardcoded gaps

### Already data-driven
- **Binary byte-guarded patches** (`strategies/patch-packs/*.json`): all 38
  patches above (ColorOS 17, OneUI 9.5, OriginOS 16 including Vivo
  `libbinder.so`, `libvivo_servers.so`, and `libservice-connectivity.so`, plus
  the 15 generic legacy tethering BPF stubs).
- **Per-ROM runtime profile** (`strategies/rom-profiles.json`): `init_props`,
  `init_strip_waits`, `init_disable_services` (OneUI), `disable_packages`,
  `logical_size` / `logical_density`, `vendor_profile`, `hal_adapters`.

### Still hardcoded in C++ / `tawcroot` (schema v1 cannot express them yet)
- **Display density & baseline props (`rootless_prep.cpp:waydroid_prop`):**
  `ro.sf.lcd_density`, `ro.sf.init.lcd_density`, `debug.angle.*`,
  `debug.stagefright.c2-poolmask`, `ro.hardware.*`.
- **64-bit-only ABI / zygote rewrite (`rootless_prep.cpp:props_64bit_only`,
  lines 1505–1550):** `ro.product.cpu.abilist`, zygote `--abi-list=` patching,
  and 32-bit service pruning.
- **Audio effects XML (`rootless_prep.cpp:provide_samsung_audio_effects_config`,
  `sanitize_audio_effects_config`):** copying `audio_effects_sec.xml` and
  stripping missing `<library>` XML entries.
- **Pattern-scanned `hwcomposer` patches (`patch_hwcomposer_threadpool`,
  `patch_hwcomposer_null_handle`):** scan for unique ARM64 instruction
  sequences and NOP code caves rather than fixed offsets.
- **VINTF & gralloc mapper restoration (`restore_modern_gralloc_mappers`,
  `drop_vendor_hals`):** XML manifest editing and APEX/vendor file staging.
- **`linkerconfig` tweaks & APEX flattening:** structural filesystem
  transforms.
- **ColorOS `boot_monitor_service` reset (`reset_coloros_boot_monitor_mode`):**
  protobuf field editing in persistent properties.
- **BPF map typing (`tawcroot/src/syscalls_control.c`):** per-map kernel
  syscall emulation (e.g. `ape_uid_dest6_map`, `oem_uid_owner_map`, `l4s_*`,
  `semSmartHS_mbb_*`).
- **Dual-`expect` migration guard on `libbinder.so@0x96258`:** `rootless_prep.cpp`
  keeps a second `patch_at` call for an already-NOP'd rootfs; schema v1 allows
  only one `expect` string per patch.
- **Duplicate `patch_at` calls in `rootless_prep.cpp`:** the OriginOS 16 and
  generic tethering `patch_at` blocks still exist in C++ until a follow-up C++
  change removes them (patch packs run earlier and are idempotent, so there is
  no conflict).

### Proposed schema v2 extensions (for future C++ loader work)
To pull the remaining hardcoded fixes into the swarm without C++ changes per
ROM, schema v2 could add:
- **New matchers:** `file_exists`, `sha256` (file hash), `symbol` (ELF symbol
  lookup), and `pattern` (unique byte-sequence scan with optional wildcard
  mask).
- **Multiple `expect` candidates** (fallback list for upgrading previously
  patched rootfs images).
- **Structured actions** beyond raw byte replace: `prop_set`, `xml_strip_tag`,
  and `rc_disable_service`.

## Validator

`tools/patchpack_validate.py` checks every pack against the exact
`rootless_patchpacks.cpp` rules plus swarm hygiene:

- JSON validity, allowed/required keys, `schema == 1`, `version >= 1`, `id`
  format, and `<id>.json` filename match;
- `match` clause structure and duplicate-clause warnings;
- valid guest-absolute `file` paths, `offset` parsing, even-length hex
  `expect`/`replace` of equal length, and non-no-op check;
- cross-pack duplicate pack ids, duplicate patch ids, and overlapping
  `(file, [offset, offset + len))` ranges;
- optional `--rootfs <dir>` mode to confirm every referenced file exists and
  classify each site as `[match]`, `[applied]`, or `[skip]`.

## Signing and legal note

Packs contain only file paths, offsets, and short byte sequences (expected and
replacement instructions) — never ROM images, whole binaries, or proprietary
code. `signature` is reserved for future detached signing of pack JSON; the
loader currently records it without enforcing verification. All changes are
guarded by `expect`, atomic, idempotent, and reversible from the per-instance
backup directory, and a clean rootfs re-extraction removes them entirely.
