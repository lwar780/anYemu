# Guest Browser (FOSS Browser)

Minimal OEM GSIs (OneUI 9.5 Android 17, ColorOS 17, NothingOS 16) do not ship
with Chrome or a default web browser. anYemu rootless supports pre-installing
**FOSS Browser** (`de.baumann.browser`) as a small, open-source, WebView-based
system app.

## Pinned Artifact

| Field | Value |
| --- | --- |
| App | FOSS Browser (`de.baumann.browser`) |
| Version | `25.2` (`versionCode: 162`) |
| License | `GPL-3.0-or-later` |
| Source | https://github.com/scoute-dich/browser |
| F-Droid page | https://f-droid.org/packages/de.baumann.browser/ |
| APK URL | `https://f-droid.org/repo/de.baumann.browser_162.apk` |
| Size | ~3.5 MiB |
| SHA-256 | `d21708690e2e3ccea584e64b628b8f0d162843089eba77b5980f4f1f289a9293` |

Manifest permission inspection of `de.baumann.browser_162.apk` shows:
`ACCESS_COARSE_LOCATION`, `ACCESS_FINE_LOCATION`, `CAMERA`, `DUMP`, `INTERNET`,
`MODIFY_AUDIO_SETTINGS`, `POST_NOTIFICATIONS`, `RECORD_AUDIO`.

## Why `app/` instead of `priv-app/`

`rootless_prep.cpp` installs the APK into:

- `<rootfs>/product/app/FossBrowser/FossBrowser.apk` when `<rootfs>/product` is a real directory
- `<rootfs>/system/app/FossBrowser/FossBrowser.apk` otherwise

It intentionally uses `app/` instead of `priv-app/` because:

1. WebView browsing requires no `signature|privileged` permissions.
2. On Android 16/17 with `ro.control_privapp_permissions=enforce`, placing a
   third-party APK in `priv-app/` risks aborting `system_server` if any
   privileged permission (e.g., `DUMP` from AndroidX/manifest references or a
   future update) is missing from a `privapp-permissions` allowlist.
3. PackageManager automatically scans `/product/app/` and `/system/app/` on boot.

## Fetch / CI Script

Use `scripts/rootless/fetch-browser.sh` (verifies SHA-256 and writes atomically):

```bash
# Default: bundles as APK asset under strategies/ (already in app assets.srcDir)
scripts/rootless/fetch-browser.sh

# Zero-Kotlin-change CI option: places APK in jniLibs so Android extracts it to o.lib_dir
scripts/rootless/fetch-browser.sh --lib-so

# Custom destination / verify only / force re-download
scripts/rootless/fetch-browser.sh --out /path/to/FossBrowser.apk
scripts/rootless/fetch-browser.sh --verify-only --out /path/to/FossBrowser.apk
scripts/rootless/fetch-browser.sh --force
```

## Runtime Discovery (`rootless_prep.cpp`)

During `prepare_rootfs()`, prep checks these candidate paths in order and
copies the first regular file it finds (skipping the copy when destination file
size already matches):

1. `<instance>/debug/FossBrowser.apk` — ADB side-load override for quick testing
2. `<lib_dir>/libvine_browser.so` — packaged via `jniLibs/arm64-v8a/` (`--lib-so`)
3. `<dir(rom_profiles_path)>/browser/FossBrowser.apk` — e.g. `files/browser/FossBrowser.apk`

If none of these files exist, prep silently continues with no error.

## Optional Integrator Wiring

No changes outside the owned files were made. To enable automatic bundling in CI:

- **Option A (zero Kotlin change, recommended):** add a step to
  `.github/workflows/build-wayondroid.yml` before Gradle build:
  ```yaml
  - name: Fetch guest browser APK
    run: scripts/rootless/fetch-browser.sh --lib-so
  ```
- **Option B (APK assets):** run `scripts/rootless/fetch-browser.sh` in CI and
  copy `assets.open("browser/FossBrowser.apk")` to
  `File(filesDir, "browser/FossBrowser.apk")` in `VineApplication.kt`
  (same pattern as `syncProfilesAsset()`).

## Default Browser Role

Android 14–17 stores the default browser role (`android.app.role.BROWSER`) in
versioned/ABX `roles.xml`. Rather than writing fragile synthetic `roles.xml`
files offline in `prep`, set the role after boot completes when needed:

```bash
adb shell cmd role add-role-holder android.app.role.BROWSER de.baumann.browser
```

## Dependencies & Caveats

- FOSS Browser relies on the guest's installed WebView provider
  (`com.google.android.webview` or `com.android.webview`). If a stripped GSI
  has no WebView provider, WebView rendering will require installing one.
- Because the APK is fetched rather than checked into git, CI and local builds
  must run `scripts/rootless/fetch-browser.sh` for the browser to be bundled.
