#pragma once

#include <string>
#include <vector>

namespace vine::rootless {

// Per-ROM quirks loaded from strategies/rom-profiles.json (packaged as an
// asset and copied beside the instance dir). Keeps rootless_instance and
// rootless_prep free of ROM-specific hardcoding.
struct RomProfile {
    std::string name = "default";
    bool sync_timezone = true;
    // Display overrides (mirrors nested "display" object or legacy flat keys).
    int logical_width = 1080;
    int logical_height = 2400;
    int logical_density = 440;
    int logical_override_below_width = 720;
    int display_refresh_hz = 0; // 0 = unspecified (keep host/configured refresh)
    // Coherent virtual device identity / vendor / HAL metadata.
    std::string identity_manufacturer;
    std::string identity_brand;
    std::string identity_model;
    std::string identity_device;
    std::vector<std::string> identity_props;
    // Per-ROM vendor / HAL selection metadata.
    std::string vendor_profile;
    int target_sdk = 0; // 0 = unspecified/auto
    std::vector<std::string> hal_adapters;
    // Declarative graphics/audio strategy metadata (not yet acted on by HAL code).
    std::string strategy_gralloc;
    std::string strategy_allocator;
    std::string strategy_audio;
    std::string notes;
    std::vector<std::string> disable_packages;
    std::vector<std::string> init_strip_waits;
    std::vector<std::string> init_disable_services;
    int keyguard_dismiss_attempts = 6;
    int keyguard_dismiss_interval_ms = 3000;
    std::vector<std::string> init_props;
    // System features (android.hardware.*) to remove from the guest's
    // permission XMLs. Used for hardware the guest cannot drive, such as a
    // vendor Bluetooth HAL that aborts under this runtime.
    std::vector<std::string> remove_features;
};

// True when logical display scaling should be applied for a surface width.
inline bool should_override_logical_display(const RomProfile& p, int width) {
    return p.logical_override_below_width > 0 && width < p.logical_override_below_width &&
           p.logical_width > 0 && p.logical_height > 0 && p.logical_density > 0;
}

// Selects the best profile for the guest's build.prop text. `profiles_path`
// is the copied rom-profiles.json; `debug_override_path` (optional) can
// contain a single profile object overriding fields for ADB-driven tests.
RomProfile load_rom_profile(const std::string& profiles_path,
                            const std::string& guest_build_prop,
                            const std::string& debug_override_path = std::string());

// Comments out `wait_for_prop <prop>` lines in a guest init.rc for each
// property in profile.init_strip_waits. Returns true if the file was read
// and rewritten (or no change needed).
bool apply_init_wait_strips(const std::string& init_rc_path,
                            const RomProfile& profile,
                            std::string* error);

// Recursively applies the wait strips to every .rc under the guest's init
// directories so OEM/APEX rc waits (netbpfload, vendor_init_as_system, ...)
// are neutralized too, not just /system/etc/init/hw/init.rc.
bool apply_init_wait_strips_rootfs(const std::string& rootfs,
                                   const RomProfile& profile,
                                   std::string* error);

} // namespace vine::rootless
