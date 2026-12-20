#pragma once

#include <string>

namespace vine::rootless {

// Flatten *.apex / *.capex files under <rootfs>/system/apex into
// <rootfs>/system/apex/<package>/ directories so the guest does not need
// loop devices or device-mapper (rootless app sandbox cannot use them).
// Returns false with an error message if an APEX package cannot be unpacked.
bool flatten_apex_files(const std::string& rootfs, const std::string& owners_path,
                        std::string* error);

}  // namespace vine::rootless
