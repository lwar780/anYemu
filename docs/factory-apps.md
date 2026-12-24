# OEM Factory Apps (`<instance>/debug/apks/`)

Minimal OEM GSIs often omit first-party apps (Camera, Gallery, Weather, Clock).
You can drop user-supplied APKs into `<instance>/debug/apks/` and anYemu's
rootless engine will install them into the guest as user apps after boot.

## Input Layout

Each entry directly inside `<instance>/debug/apks/` is treated as one app:

- **Single APK**: `<instance>/debug/apks/<name>.apk`
- **Split APK bundle**: `<instance>/debug/apks/<name>/` containing one or more
  `*.apk` files (e.g. `base.apk`, `split_config.arm64_v8a.apk`,
  `split_config.en.apk`). Non-`.apk` files in the subfolder are ignored; empty
  subfolders are skipped.

App names must not contain `/`, `..`, or newlines.

## Staging, Fingerprinting, and Cleanup

During `prepare_rootfs()` (`app/src/main/cpp/rootless/rootless_prep.cpp`):

1. **Legacy cleanup**: any `<rootfs>/system/app/VineFactory_*` directory left
   by older builds is removed.
2. **Fingerprinting**: each app is fingerprinted as
   `<apk_count>-<total_bytes>-<fnv1a64_hex>` over its sorted list of
   `(filename, size, mtime_sec, mtime_nsec)` tuples.
   - If `<data>/misc/vine_factory/state/<name>.installed` already matches the
     fingerprint, nothing is copied.
   - If the staged `<data>/misc/vine_factory/apps/<name>/.fingerprint` already
     matches, nothing is re-copied.
   - Otherwise the staged folder is replaced atomically with the new `.apk`(s)
     and `.fingerprint` file (mode `0644`).
3. **Stale pruning**: if an app is removed from `<instance>/debug/apks/`, its
   staged folder under `/data/misc/vine_factory/apps/<name>/` and its state
   files (`<name>.installed`, `<name>.fail_fp`, `<name>.retries`) are deleted.

## Post-Boot Installation

Once the guest boots (`app/src/main/cpp/rootless/rootless_instance.cpp`), a
detached `sh` script walks `/data/misc/vine_factory/apps/*`:

- **Single APK** (`count == 1`): copies to a per-PID temp directory under
  `/data/local/tmp/vine_factory_$$/base.apk` and runs `pm install -r`.
- **Split APKs** (`count > 1`): creates a session with `pm install-create -r`,
  copies and writes each split via `pm install-write -S <bytes> <sid> split_<i>.apk <path>`,
  commits with `pm install-commit <sid>`, and abandons the session with
  `pm install-abandon <sid>` on any error.
- **Success**: records the fingerprint in
  `/data/misc/vine_factory/state/<name>.installed`, clears retry counters, and
  removes the staged `*.apk` copies to reclaim disk space.
- **Failure**: appends the full `pm` output and exit code to
  `/data/misc/vine_factory/logs/<name>.log`, records the failing fingerprint in
  `<name>.fail_fp`, and increments `<name>.retries`. Retries continue across
  subsequent boots up to **5 attempts per unique fingerprint**. Replacing the
  APK changes its fingerprint and resets the retry counter automatically.

Temp directories under `/data/local/tmp/vine_factory_$$` are always removed.

### Why `pm install` and not `/system/app/`?

Earlier builds copied APKs to `<rootfs>/system/app/VineFactory_<name>/` and
still ran `pm install -r` post-boot. That was removed because:

1. **One UI allow list**: One UI's `PackageManager` skips system apps outside
   its allow list (`"Package is not in allowed list"`, see `docs/browser.md`
   and `notes/rom-all-fixes.md`).
2. **Wasted space**: on ROMs that do scan `/system/app/`, the post-boot
   `pm install -r` still writes a copy into `/data/app/`, doubling storage.
3. **No privilege gain**: `/system/app/` is not `/system/priv-app/` and grants
   no `privileged` permissions.
4. **Safer DCL**: `tawcroot` (`tawcroot/src/syscalls_fs.c`) already reports
   `EROFS` on `access(..., W_OK)` under `/data/app/`, so ART accepts user apps
   installed by `pm`.

## Privileged Samsung Apps (Camera, Gallery) as User Apps

When a Samsung-signed app such as Camera or Gallery is installed as a user app
via `pm install` on a matching Samsung-signed image:

- **Note on source inspection**: Android framework Java source
  (`PackageManagerService` / `PermissionManagerService`) is not part of this
  repository. The summary below describes standard AOSP permission semantics
  together with the One UI observations documented in `docs/browser.md` and
  `notes/rom-all-fixes.md`.
- **`signature` permissions**: granted based on **signing certificate match**
  against the platform/defining package, not partition path. A Samsung-signed
  APK installed via `pm install` on an image signed with the same Samsung key
  receives its `signature` permissions.
- **`signature|privileged` permissions**: granted if *either* the signing
  certificate matches *or* the app is in `priv-app/` and allowlisted. On a
  matching Samsung-signed image, these are therefore satisfied by the signature
  match even when installed as a user app.
- **Pure `privileged` permissions (without `signature`)**: **not** granted to
  user apps. They require placement under `/system/priv-app/` (or
  `/system_ext/priv-app/`, `/product/priv-app/`) *and* an entry in a
  `privapp-permissions-*.xml` allowlist; otherwise
  `ro.control_privapp_permissions=enforce` aborts `system_server` on boot.
- **`sharedUserId="android.uid.system"`**: allowed only if the APK's signing
  certificate matches the platform certificate.
- **Signing mismatch / re-signed APKs**: if the APK comes from a different
  signing key (or is patched/re-signed), `pm install` fails with
  `INSTALL_PARSE_FAILED_INCONSISTENT_CERTIFICATES` (if replacing an existing
  package) or installs without `signature`/`signature|privileged` permissions
  (leading to `SecurityException` at runtime).
- **Other gaps vs. true system/priv-app installs**:
  - Code checking `ApplicationInfo.FLAG_SYSTEM` or `FLAG_PRIVILEGED` directly
    will see `false`.
  - Hidden-API exemptions and OEM-specific allowlists may reject a user app
    unless it matches the ROM's expected package/signature rules.
  - Missing `<uses-library>` entries or unavailable vendor HALs (e.g.
    Samsung-proprietary camera extensions) can still cause install-time
    (`INSTALL_FAILED_MISSING_SHARED_LIBRARY`) or runtime failures; inspect
    `/data/misc/vine_factory/logs/<name>.log` and `logcat`.
