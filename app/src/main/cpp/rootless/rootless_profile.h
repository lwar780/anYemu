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
    int logical_width = 1080;
    int logical_height = 2400;
    int logical_density = 440;
    int logical_override_below_width = 720;
    // Per-ROM vendor / HAL selection metadata.
    std::string vendor_profile;
    int target_sdk = 0; // 0 = unspecified/auto
    std::vector<std::string> hal_adapters;
    std::string notes;
    std::vector<std::string> disable_packages;
    std::vector<std::string> init_strip_waits;
    std::vector<std::string> init_props;
};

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
