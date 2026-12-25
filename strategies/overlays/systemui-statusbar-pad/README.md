# SystemUI Status-Bar Padding Overlay (`com.anymeu.overlay.sbpad`)

Opt-in Runtime Resource Overlay (RRO) that pads guest `com.android.systemui` status-bar start/end content inward so the clock and right-side icons clear host rounded corners (e.g. 134 px corners on a 1200×2670 Xiaomi 15 panel) without inset-shrinking the whole guest display.

## Overridden Resources

Target package: `com.android.systemui` (resource type: `dimen`)

| Resource | Default (AOSP / DerpFest) | Overlay value |
| --- | --- | --- |
| `status_bar_clock_starting_padding` | `4dp` | `18dp` |
| `status_bar_left_clock_starting_padding` | `0dp` | `18dp` |
| `status_bar_icons_padding_end` | `4dp` | `18dp` |

ROMs whose SystemUI does not define these dimen names simply ignore the missing entries.

## Why `/tmp/sbp/sbp.apk` Failed to Install

The earlier APK failed `pm install` with:

```
INSTALL_FAILED_INTERNAL_ERROR: Scanning Failed.: Overla...
```

Causes and fixes:

1. **Install location (`pm install` vs pre-installed product overlay):** On Android 10+, installing an RRO via `pm install` (into `/data/app/`) that targets a platform-signed package (`com.android.systemui`) with a different signing key fails PackageManager scanning unless the target declares an `<overlayable policy="public">` block and the overlay specifies `android:targetName`. Pre-installing it into `/product/overlay/SystemUIStatusBarPad/SystemUIStatusBarPad.apk` (or `/system/product/overlay/...`) makes PackageManager scan it as a product system overlay.
2. **Manifest metadata:** Added explicit `android:versionCode="1"`, `android:versionName="1.0"`, and `<uses-sdk android:minSdkVersion="29" android:targetSdkVersion="35" />` (the earlier manifest omitted version attributes and passed `--min-sdk-version 35`, which rejected Android 14 / API 34 guests).
3. **Stable SDK link target & signing:** Link against stable `android-36` or `android-34` instead of preview `android-37.0`, keep `resources.arsc` uncompressed and 4-byte aligned (`zipalign -p 4`), and sign with v1+v2+v3 schemes using a throwaway keystore.
4. **Mutable overlay config:** Kept `android:isStatic="false"` and dropped the ignored `android:priority="1"` attribute so the overlay can be toggled via `cmd overlay enable/disable --user 0 com.anymeu.overlay.sbpad`.

## Build & Sign

```sh
./scripts/rootless/build-systemui-pad-overlay.sh
# Default output: strategies/overlays/systemui-statusbar-pad/SystemUIStatusBarPad.apk
# Or specify a custom output path:
./scripts/rootless/build-systemui-pad-overlay.sh /tmp/SystemUIStatusBarPad.apk
```

The script automatically:
- locates `aapt2`, `zipalign`, and `apksigner` under `ANDROID_HOME` (or `/opt/homebrew/share/android-commandlinetools/build-tools/36.0.0`),
- chooses `android-36`, `android-34`, or the latest installed platform `android.jar`,
- generates a fresh throwaway PKCS12 keystore in a temporary directory (never committed),
- compiles `res/values/dimens.xml`, links with `--auto-add-overlay`, aligns (`zipalign -p 4`), signs (v1+v2+v3), and verifies the APK with `aapt2 dump badging`, `aapt2 dump resources`, `zipalign -c 4`, and `apksigner verify --verbose`.

## Enable on Device (Opt-In)

1. Build the APK and stage it in the instance (or alongside `rom-profiles.json`):
   ```sh
   ./scripts/rootless/build-systemui-pad-overlay.sh
   adb push strategies/overlays/systemui-statusbar-pad/SystemUIStatusBarPad.apk \
     <instance>/debug/SystemUIStatusBarPad.apk
   ```
2. Create the opt-in marker file for the instance:
   ```sh
   adb shell touch <instance>/debug/systemui_pad
   ```
3. Reboot the guest. `rootless_prep` copies the APK into `<rootfs>/product/overlay/SystemUIStatusBarPad/SystemUIStatusBarPad.apk` (or `<rootfs>/system/product/overlay/...`) and appends a `oneshot` `vine_systemui_pad` service in `vine-rootless.rc` triggered on `sys.boot_completed=1` to run:
   ```sh
   cmd overlay enable --user 0 com.anymeu.overlay.sbpad
   ```
4. To toggle manually inside a booted guest:
   ```sh
   cmd overlay list com.android.systemui
   cmd overlay enable --user 0 com.anymeu.overlay.sbpad
   cmd overlay disable --user 0 com.anymeu.overlay.sbpad
   ```
5. To disable persistently on next boot, delete `<instance>/debug/systemui_pad`; `rootless_prep` removes the staged APK and omits the init service.

> **Optional lead follow-up for `rootless_instance.cpp`:** If host-corner detection should gate enabling dynamically at runtime (instead of the per-instance `<instance>/debug/systemui_pad` marker + init `.rc` service), the post-boot hook can run:
> `cmd overlay enable --user 0 com.anymeu.overlay.sbpad`
