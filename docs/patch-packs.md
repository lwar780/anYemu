# Declarative patch packs

ROM-specific binary patches live as JSON manifests under `strategies/patch-packs/`
(packaged into APK assets as `patch-packs/*.json`). The rootless prep runner
(`app/src/main/cpp/rootless/rootless_patchpacks.cpp`) loads them, matches them
against the guest's build properties, and applies guarded byte replacements
before the guest boots — after APEX flattening, so the tethering libraries are
available at their `/apex/...` paths.

Engine-only or cross-ROM legacy patches stay in C++ (`rootless_prep.cpp`):
composer 2.4 rc disable, hwcomposer threadpool patch, iptables shim, boot
monitor reset, and the legacy tethering offsets used by older GSIs.

## Lookup order and packaged paths

1. **Bundled:** assets `patch-packs/*.json` are extracted by the app to
   `<files_dir>/bundled-patch-packs/` on startup (`VineApplication.kt`).
   `strategies/` is already an `assets.srcDir` in `app/build.gradle.kts`, so
   the manifests need no extra Gradle wiring.
2. **User override:** `<files_dir>/patch-packs/*.json` (for example
   `/data/user/0/com.hexadecinull.vineos/files/patch-packs/`, or
   `.../files/patch-packs/` on debug builds). Files here are never overwritten
   by the app and can be pushed with adb without rebuilding the APK.

Packs are loaded from bundled first, then the user dir. A user pack with the
same `id` replaces the bundled pack; new ids add patches. Within one directory
files are read in sorted filename order, and duplicate pack ids are rejected.
Missing directories or malformed packs are reported but never fail prep.

## Schema

Every `*.json` file is one pack:

```json
{
  "schema": 1,
  "id": "coloros17",
  "name": "ColorOS 17 (Android 17) tethering BPF guards",
  "description": "human-readable summary",
  "version": 1,
  "match": {
    "any": [
      { "prop": "ro.build.fingerprint", "prefix": "OPPO/PLG110/" },
      { "prop": "ro.build.display.id", "contains": "CP2A.260605.016" }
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

Fields (parsing is strict: unknown keys, wrong types, missing required fields,
duplicate patch ids, odd-length hex, mismatched `expect`/`replace` lengths, and
non-absolute or `..`-containing paths reject the whole pack):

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
  Properties are parsed from the collected guest `build.prop` files
  (`/system/build.prop`, `/vendor/build.prop`, `/vendor/odm/etc/build.prop`);
  a missing property does not match.
- `patches` — required non-empty array of objects:
  - `id` — unique within the pack.
  - `description` — required string.
  - `file` — guest-absolute path (`/apex/...`); resolved under the extracted
    rootfs.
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
   `<instance>/rootless/patch-backups/<guest-path>` (`patch-backups` is
   reusable to revert a file manually).
3. Else the patch is **`skipped`** with `expect-mismatch`; a missing file,
   out-of-range offset, or write failure is likewise skipped with a reason.
   Skip outcomes never fail prep, and a patch on a different ROM build cannot
   corrupt a binary by accident because of the `expect` guard.

## Report and log

Each prep writes `<instance>/debug/patch-report.json`:

```json
{
  "schema": 1,
  "matched_packs": ["coloros17"],
  "packs": [
    {
      "id": "coloros17",
      "version": 1,
      "source": ".../bundled-patch-packs/coloros17.json",
      "matched": true,
      "match_reason": "any: ro.build.fingerprint contains \"CP2A.260605.016\"",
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
    "loaded": 2,
    "matched": 1,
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
[patch-packs] loaded=2 matched=coloros17 applied=6 already-applied=0 skipped=0 errors=0
```

## Current bundled packs

- `coloros17`: matches `OPPO/PLG110/...` fingerprints or the
  `CP2A.260605.016` build id (ColorOS 17, Android 17); patches
  `libnetd_updatable.so`, `libservice-connectivity.so`, and the BpfMap JNI
  library.
- `oneui95`: matches the `CP4A.261205.008` build id (Samsung OneUI 9.5,
  Android 17); patches `libservice-connectivity.so` and
  `libnet_utils_device_common_bpfjni.so`.

## Signing and legal note

Packs contain only file paths, offsets, and short byte sequences (expected and
replacement instructions) — never ROM images, whole binaries, or proprietary
code. `signature` is reserved for future detached signing of pack JSON; the
loader currently records it without enforcing verification. All changes are
guarded by `expect`, atomic, idempotent, and reversible from the per-instance
backup directory, and a clean rootfs re-extraction removes them entirely.
