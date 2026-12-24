# Release APK Build

CI now builds and publishes a signed, R8-minified **release** APK (`Wayondroid-release-arm64.apk`) instead of only the ~33 MB debug APK.

## What Changed

### `app/build.gradle.kts`
- **`buildTypes.release`**: Keeps `isMinifyEnabled = true`, `isShrinkResources = true`, and `proguard-android-optimize.txt` + `app/proguard-rules.pro`. Explicitly sets `isDebuggable = false`.
- **Locale stripping**: Added `androidResources { localeFilters += listOf("en") }` (the AGP 9 non-deprecated equivalent of `defaultConfig.resourceConfigurations += listOf("en")`). Only `values/` and `values-v27/` exist in `app/src/main/res`, so restricting to `en` safely strips unused locale strings pulled in from AndroidX, Material, Compose, and Shizuku AARs.
- **ABI filtering**: Confirmed `defaultConfig.ndk.abiFilters += listOf("arm64-v8a")`, which filters both CMake outputs and native libraries bundled in AAR dependencies.
- **Native library packaging (`useLegacyPackaging = true` preserved)**: Intentionally kept `useLegacyPackaging = true` (which causes AGP to set `android:extractNativeLibs="true"` in the merged manifest). `app/src/main/AndroidManifest.xml` does not override `android:extractNativeLibs`. Switching to `useLegacyPackaging = false` would break runtime execution of `libvine_helper.so`, `libtawcroot.so`, `libbinderd.so`, and `libvine_browser.so`, which are staged as `.so` files and must be extracted to disk so `su`/runtime can execute them directly rather than `dlopen`-ing them from the APK.
- **Metadata exclusions**: Added `/META-INF/DEPENDENCIES` and `DebugProbesKt.bin` (unused in release) alongside `/META-INF/{AL2.0,LGPL2.1}`.
- **Debug-only dependency cleanup**: Moved `libs.compose.ui.tooling.preview` from `implementation` to `debugImplementation` (no `@Preview` references currently exist in `app/src/`). `libs.compose.ui.tooling` and `libs.compose.ui.test.manifest` were already `debugImplementation`. If `@Preview` annotations are added to `src/main` in the future, move `libs.compose.ui.tooling.preview` back to `implementation` so release compilation succeeds.

### `.github/workflows/build-wayondroid.yml`
- Renamed job to `Release APK (arm64-v8a)`.
- Added **Configure release signing**:
  - When repository secret `RELEASE_KEYSTORE_BASE64` is set, decodes it to `$GITHUB_WORKSPACE/release.keystore` and writes `keystore.properties` using `RELEASE_KEYSTORE_BASE64`, `RELEASE_KEYSTORE_PASSWORD`, `RELEASE_KEY_ALIAS`, and `RELEASE_KEY_PASSWORD`.
  - When `RELEASE_KEYSTORE_BASE64` is not yet configured, falls back to `ci/test-debug.keystore` so the CI-published release APK remains signed and installable rather than unsigned.
- Runs `./gradlew :app:assembleRelease`.
- Cleans up `release.keystore` and `keystore.properties` with `if: always()`.
- Added **Verify release APK and enforce size budget**: prints APK size in bytes and MB plus SHA-256, and fails the build if the APK exceeds **20 MB** (`20 * 1024 * 1024` bytes).
- Publishes `Wayondroid-release-arm64.apk` as both the workflow artifact (`Wayondroid-release-arm64`) and the prerelease asset.

### `app/proguard-rules.pro`
No changes required. Existing rules already keep JNI native methods, `VineRuntime`, `kotlinx.serialization` serializers, Room entities/converters, and data model enums, and suppress optional-dependency warnings for OkHttp/Okio and Coil.

## Expected Sizes

| Artifact | Typical Size | Notes |
| --- | --- | --- |
| Previous debug APK | ~33 MB | Unminified DEX, all AAR locales, debug tooling & probes, unstripped symbols |
| Release APK (arm64-v8a) | ~12–18 MB | R8 minify + resource shrinking, `en`-only resources, arm64-v8a only (depends on optional prebuilt GPU libs and `libvine_browser.so` size) |
| CI hard limit | 20 MB | Build fails if `Wayondroid-release-arm64.apk` exceeds `20971520` bytes |

## Release Signing Secrets

To sign CI releases with a dedicated release keystore, add these GitHub repository secrets:
- `RELEASE_KEYSTORE_BASE64` — base64-encoded keystore file (`base64 -w0 release.keystore`)
- `RELEASE_KEYSTORE_PASSWORD`
- `RELEASE_KEY_ALIAS`
- `RELEASE_KEY_PASSWORD`

## Verifying Locally

1. (Optional) Create `keystore.properties` at the repo root:
   ```properties
   storeFile=/absolute/path/to/release.keystore
   storePassword=...
   keyAlias=...
   keyPassword=...
   ```
   Without `keystore.properties`, Gradle produces an unsigned release APK at `app/build/outputs/apk/release/app-release-unsigned.apk`.
2. Build the release APK:
   ```bash
   ./gradlew :app:assembleRelease
   ```
3. Check size, SHA-256, and signature:
   ```bash
   APK=app/build/outputs/apk/release/app-release.apk
   ls -lh "$APK"
   sha256sum "$APK"
   keytool -printcert -jarfile "$APK"
   ```
4. Inspect APK contents (e.g. `unzip -l "$APK"` or Android Studio's **Build → Analyze APK...**) to confirm only `arm64-v8a` native libraries are present and `lib/*.so` entries remain extracted (`android:extractNativeLibs="true"` in the merged manifest).
