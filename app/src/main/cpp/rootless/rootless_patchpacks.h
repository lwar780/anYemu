#pragma once

#include <string>

// Declarative, byte-guarded binary patch packs (strategies/patch-packs/*.json
// packaged as APK assets, plus an optional user-updatable dir). See
// docs/patch-packs.md.
namespace vine::rootless {

struct PatchPackOptions {
    std::string rootfs;       // extracted guest rootfs root
    std::string bundled_dir;  // files/bundled-patch-packs (may be missing/empty)
    std::string user_dir;     // files/patch-packs, overrides bundled by pack id (optional)
    std::string report_path;  // <instance>/debug/patch-report.json
    std::string backup_dir;   // <instance>/rootless/patch-backups (optional)
};

struct PatchPackSummary {
    int packs_loaded = 0;
    int packs_matched = 0;
    int applied = 0;
    int already_applied = 0;
    int skipped = 0;
    int errors = 0;
};

// Loads packs from bundled_dir then user_dir (user wins on duplicate ids),
// matches them against guest_build_prop, applies guarded patches with
// idempotency, and writes report_path. Missing directories, invalid JSON and
// per-patch failures are recorded in the report and never fail prep.
// Backup files preserve pre-patch originals under backup_dir.
PatchPackSummary apply_patch_packs(const PatchPackOptions& options,
                                   const std::string& guest_build_prop);

} // namespace vine::rootless
