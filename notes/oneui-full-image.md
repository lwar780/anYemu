# One UI 17 Full-Image Evaluation (AxisGSI)

Date: 2026-12-25  
Current baseline image: `boxes/oneui95.box.json` (`m3q_oneui9.5_17.img`, ShortGSI, **6,835,404,800 B / 6.84 GB**, ext4, One UI 9.5 / Android 17 `CP4A.261205.008`, sha256 `1cd493bd43fedaa7932c7d9b6825e90b28752049c9040d1a494f3687c1661a39`).

## Summary & Recommendation

**Do not replace `boxes/oneui95.box.json` yet, and do not create `boxes/oneui17-s942b.box.json` yet.**

1. **`OneUI-17-SM-S942B-S942BXXU2ZZEQ-19062026-AxisGSI.zip` (target)** could **not** be downloaded in a reasonable session: SourceForge routes every `?use_mirror=` value to `master.dl.sourceforge.net`, which measured **0.03 MB/s sustained** over 10 MB (379.63 s) and **0.13–0.16 MB/s** on 1 MB bursts (~9–48 hours for 5.13 GB). A 512-byte zip64 tail `Range` peek confirmed its uncompressed `system.img` is **9,070,534,656 B (9.07 GB)** — **2.24 GB larger** than ShortGSI `m3q_oneui9.5_17.img` and **2.41 GB larger** than `SM-S911B`, making it the strongest candidate to include the full stock Samsung apps once mirrored or downloaded overnight.
2. **`OneUI-17-SM-S911B-S911BXXUAZZHL-08092026-AxisGSI.zip` (newer Android 17 AxisGSI fallback)** *is* mirrored on `excellmedia.dl.sourceforge.net` (~4.5–5.5 MB/s). It was downloaded, extracted, and inspected completely:
   - Adds **Samsung Gallery**, **Samsung Messages**, **Google Messages**, **OpenCamera**, **Theme Store**, **Digital Wellbeing**, **Routines**, **SmartThingsKit**, **Link to Windows**, **Smart Manager**, etc. (**256** unique app entries vs **209** in ShortGSI).
   - **Still missing** Samsung Camera (`SamsungCamera`), Weather, Galaxy Store, Clock, Calculator, Notes, Calendar UI, and Samsung Internet (plus `Chrome64` — only `TrichromeLibrary` is present).
   - **Zero** `oneui95.json` byte guards match (different build `CP2A.260605.016`, One UI 9.0, compressed Google tethering APEX instead of Samsung's uncompressed APEX). All patches skip safely via `rootless_patchpacks.cpp`.
   - **Deleted `/tmp/oneui_s942b/system.img`** per acceptance criteria because `SM-S911B` is not recommended as a replacement.

## AxisGSI `/oneui` RSS Inventory (sizes via HTTP Range on zip64 central directory)

| File | Zip Size | Uncompressed `system.img` | Mirror Host | Published |
| --- | ---: | ---: | --- | --- |
| `OneUI7-15-a14-A145FXXSGDZK1-08122026-AxisGSI.zip` | 1.91 GB | 4.33 GB | `master.dl.sourceforge.net` | Tue, 08 Dec 2026 |
| **`OneUI-17-SM-S911B-S911BXXUAZZHL-08092026-AxisGSI.zip`** | **3.20 GB** | **6.66 GB** | **`excellmedia.dl.sourceforge.net`** | **Tue, 08 Sep 2026** |
| `OneUI8-16-a17-A175FXXS5BZE6-30072026-AxisGSI.zip` | 2.41 GB | 5.37 GB | `excellmedia.dl.sourceforge.net` | Thu, 30 Jul 2026 |
| `OneUI8-16-r0s-S901BXXSNGZD7-30062026-AxisGSI.zip` | 3.03 GB | 6.13 GB | `altushost-swe.dl.sourceforge.net` | Mon, 29 Jun 2026 |
| `OneUI7-15-a15-A155FXXS7CYH1-26062026-AxisGSI.zip` | 2.37 GB | 5.29 GB | `excellmedia.dl.sourceforge.net` | Fri, 26 Jun 2026 |
| **`OneUI-17-SM-S942B-S942BXXU2ZZEQ-19062026-AxisGSI.zip`** | **5.13 GB** | **9.07 GB** | `master.dl.sourceforge.net` | Fri, 19 Jun 2026 |
| `OneUI-17-essi-S942BXXU2ZZEQ-18062026-AxisGSI.zip` | 5.13 GB | 9.07 GB | `master.dl.sourceforge.net` | Thu, 18 Jun 2026 |
| `OneUI7-15-a05s-A057FXXSADYH1-15062026-AxisGSI.zip` | 2.18 GB | 4.69 GB | `excellmedia.dl.sourceforge.net` | Mon, 15 Jun 2026 |
| `oneui-15-S901U1UES8FYI2-14.06.2026-AxisGSI.zip` | 3.34 GB | 6.39 GB | `master.dl.sourceforge.net` | Sun, 14 Jun 2026 |
| `OneUI-16-m55xq-M556EXXU5DZE3-09062026-AxisGSI.zip` | 3.16 GB | 6.71 GB | `master.dl.sourceforge.net` | Tue, 09 Jun 2026 |
| `oneui-15-A055FXXSFDZD1-25.05.2026-AxisGSI.zip` | 2.48 GB | 5.39 GB | `excellmedia.dl.sourceforge.net` | Mon, 25 May 2026 |
| `oneui-15-S901U1UES8FYI2-24.05.2026-AxisGSI.zip` | 3.22 GB | 6.31 GB | `master.dl.sourceforge.net` | Sun, 24 May 2026 |

All 12 entries contain only `system.img`. Note that `SM-S942B` and `essi-S942B` are by far the largest (**9.07 GB** uncompressed).

## Download & Image Metadata (`SM-S911B` inspected)

- **Source URL:** `https://sourceforge.net/projects/axisgsiupdates/files/oneui/OneUI-17-SM-S911B-S911BXXUAZZHL-08092026-AxisGSI.zip/download`
- **User-Agent:** `anYemu-gsi-factory/1.0 (+https://github.com/lwar780/anYemu)` (same as `tools/gsi_factory.py`)
- **Zip size:** `3,199,824,594` bytes (3.20 GB) — deleted after extraction
- **Extracted `system.img` size:** `6,660,833,280` bytes (6.66 GB / 6.2 GiB)
- **Filesystem:** ext4 (`extents`, `64bit`, `large_files`, `huge_files`), UUID `1e9b80be-ebce-4d2e-970e-0b3a5e0600ec`
- **`system.img` sha256:** `2a944750d136b4e5a3d2ff33ca33524a89780c727959c820edb49941213b60bf`
- **App directory counts (deduplicated `/system/product` → `/product`, `/system/system_ext` → `/system_ext`):**
  - ShortGSI `m3q_oneui9.5_17.img`: **209** unique entries
  - AxisGSI `SM-S911B`: **256** unique entries (`105` only in `SM-S911B`, `58` only in `m3q_oneui9.5_17.img`)
- **`/system/preload` and `/system/hidden`:** empty in `SM-S911B`.

## Requested App Comparison Table

| App | ShortGSI `m3q_oneui9.5_17.img` | AxisGSI `SM-S911B` (One UI 9.0) |
| --- | --- | --- |
| **Gallery** | Absent | **Present** — `/system/priv-app/SamsungGallery2018`, `/system/priv-app/GalleryWidget` |
| **Camera** | Absent (only `MotionPhoto`, `SingleTakeService`) | **3rd-party only** — `/system/priv-app/OpenCamera` (plus `/system/app/CameraExtensionsProxy`, `/system/priv-app/SCameraSDKService`, `/system/priv-app/sec_camerax_service`; no `SamsungCamera`) |
| **Weather** | Absent | Absent |
| **Galaxy Store** | Absent | Absent (only `/system/priv-app/ThemeStore`, `/system/priv-app/MyGalaxyService`, `/system/app/GalaxyResourceUpdater`, `/product/priv-app/Phonesky`) |
| **Clock** | Absent | Absent (only `DynamicLockscreen`) |
| **Calculator** | Absent | Absent |
| **Notes** | Absent | Absent |
| **Calendar** | Provider only (`/system/priv-app/SamsungCalendarProvider`) | Provider/sync only (`/system/priv-app/SamsungCalendarProvider`, `/product/app/GoogleCalendarSyncAdapter`) |
| **Messages** | Service only (`/system/priv-app/MmsService`) | **Present** — `/system/priv-app/SamsungMessages`, `/product/priv-app/Messages` (plus `MmsService`) |
| **Internet** | Chrome only (`/product/app/Chrome64`, `/product/app/TrichromeLibrary64`) | Absent (no `SBrowser` and no `Chrome64`; only `/product/app/TrichromeLibrary`) |

Notable additional stock/utility apps in `SM-S911B` not in ShortGSI: `ThemeStore`, `DigitalWellbeing`, `Routines`, `SamsungCloudClient`, `SmartManager_v5`, `SmartManager_v6_DeviceSecurity`, `SamsungSmartSuggestions`, `SmartThingsKit`, `LinkToWindowsService`, `BudsUniteManager`, `SamsungExperienceService`, `SamsungCoreServices`, `DeviceDiagnostics`, `DeviceQualityAgent38`.  
Shared Samsung basics in both: `SamsungContacts`, `SamsungContactsProvider`, `SamsungDialer`, `SamsungInCallUI`, `SecMyFiles2020`, `SecSettings`, `TouchWizHome_2017`, `HoneyBoard`, `SamsungAccount`.

## `build.prop` Identity vs `strategies/rom-profiles.json` (`oneui`)

| Property | ShortGSI `m3q_oneui9.5_17.img` | AxisGSI `SM-S911B` |
| --- | --- | --- |
| `ro.product.system.manufacturer` | `samsung` | `samsung` |
| `ro.product.system.model` | `SM-S948B` | `SM-S911B` |
| `ro.product.system.name` | `m3qxxx` | `dm1qxxx` |
| `ro.product.system.device` | `qssi_64` | `qssi` |
| `ro.system.build.fingerprint` | `samsung/m3qxxx/qssi_64:17/CP4A.261205.008/S948BXXU6ZZKN:user/release-keys` | `samsung/dm1qxxx/qssi:17/CP2A.260605.016/S911BXXUAZZHL:user/release-keys` |
| `ro.build.id` | `CP4A.261205.008` | `CP2A.260605.016` |
| `ro.build.display.id` | `CP4A.261205.008.S948BXXU6ZZKN.XGSI` | `Ported.by.AxisGSI` |
| `ro.build.version.incremental` | `S948BXXU6ZZKN` | `S911BXXUAZZHL` |
| `ro.build.version.release` / `sdk` | `17` / `37` (`37.2`) | `17` / `37` (`37.0`) |
| `ro.build.version.oneui` | `90500` (One UI 9.5) | `90000` (One UI 9.0) |
| `ro.build.version.sep` / `sem` | `180500` / `3702` | `180000` / `3701` |
| `ro.build.version.security_patch` | `2026-11-05` | `2026-08-05` |
| `ro.build.date` | `Tue Nov 17 08:09:01 UTC 2026` | `Fri Aug 28 11:36:43 KST 2026` |

- **`strategies/rom-profiles.json` (`oneui`) match:** matches via `"samsung"` (does **not** match `"m3q"`, `"OneUI"`, `"One UI"`, or `"com.samsung."` in `/system/build.prop`). Note that the profile hardcodes `identity.model=m3q` and `identity.device=m3q`, which differs from `SM-S911B` (`dm1qxxx`).
- **Tethering APEX difference:** ShortGSI uses an uncompressed `/system/apex/com.android.tethering.apex` (37.6 MB, ext4 `apex_payload.img`); `SM-S911B` uses a **compressed** `/system/apex/com.google.android.tethering_compressed.apex` (17.4 MB, containing `original_apex` → ext4 `apex_payload.img` 36.5 MB).

## Patch-Pack Match & Byte-Guard Results

`app/src/main/cpp/rootless/rootless_patchpacks.cpp` (`apply_one`) safely skips any patch on `file-missing`, `not-regular-file`, `unreadable`, `out-of-range`, or `expect-mismatch`.

### Pack-level match evaluation against `SM-S911B` `/system/build.prop`

- **`oneui95.json`:** **NO MATCH** (`CP4A.261205.008` absent).
- **`coloros17.json`:** **NO MATCH** directly against `/system/build.prop` (checks `ro.build.fingerprint`, while `/system/build.prop` sets `ro.system.build.fingerprint`). *Caution:* if runtime prop synthesis copies `ro.system.build.fingerprint` into `ro.build.fingerprint`, `:17/CP2A.260605.016` **would** match `coloros17.json`!
- **`originos16.json`:** **FALSE-POSITIVE MATCH** via `{ "prop": "ro.build.display.id", "contains": "Ported.by.AxisGSI" }`.

### Byte-guard checks on `SM-S911B`

1. **`oneui95.json` (10 patches — all 4 `netd` verified MATCH on baseline `m3q_oneui9.5_17.img`):**
   - `/system/bin/netd` (1,110,176 B):
     - `oneui95-netd-controllers-init-1` @ `0xb5cbc`: **MISMATCH** (expect `60 40 00 35`, got `e1 03 16 aa`)
     - `oneui95-netd-controllers-init-2` @ `0xb5cd0`: **MISMATCH** (expect `a0 40 00 35`, got `f4 4f 45 a9`)
     - `oneui95-netd-controllers-init-3` @ `0xb5d18`: **MISMATCH** (expect `a0 3f 00 35`, got `2a fd 41 d3`)
     - `oneui95-netd-controllers-init-return` @ `0xb5c94`: **MISMATCH** (expect `3f 23 03 d5 ff 43 06 d1`, got `08 89 36 91 3f 01 00 71`)
   - `/apex/com.android.tethering/lib64/libservice-connectivity.so` (119,600 B, inside `com.google.android.tethering_compressed.apex` → `original_apex` → `apex_payload.img`):
     - `oneui95-service-connectivity-clat-jni-onload` @ `0xbd2c`: **MISMATCH** (expect `00 0a 00 54`, got `84 48 2a 91`)
     - `oneui95-service-connectivity-localnet-ringbuf` @ `0xf340`: **MISMATCH** (expect `e8 01 00 35`, got `00 5d c2 3d`)
     - `oneui95-service-connectivity-loopback-poll` @ `0x11ea0`: **MISMATCH** (expect `88 0a 00 35`, got `00 0b 00 94`)
   - `/apex/com.android.tethering/lib64/libnet_utils_device_common_bpfjni.so`: **FILE MISSING** inside the Google tethering APEX.
2. **`originos16.json` (1 patch, false-positive pack match):**
   - `originos16-libnetd-updatable-init` @ `0xa410`: **MISMATCH** (skips safely).
3. **`coloros17.json` (6 patches, latent match risk if `ro.build.fingerprint` mirrors `ro.system.build.fingerprint`):**
   - All 6 patches **MISMATCH** (skip safely).

## Next Steps

1. Download `OneUI-17-SM-S942B-S942BXXU2ZZEQ-19062026-AxisGSI.zip` (9.07 GB uncompressed `system.img`) when it is mirrored off `master.dl.sourceforge.net` or via a background overnight download on a machine with plenty of disk space.
2. Tighten `strategies/patch-packs/originos16.json` (remove or gate the overly broad `Ported.by.AxisGSI` match clause) and `strategies/patch-packs/coloros17.json` (require OPPO/OPlus fingerprint instead of bare `CP2A.260605.016`) before testing any AxisGSI Android 17 One UI image.
