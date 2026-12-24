#pragma once

#include <string>

namespace vine::rootless {

// Build a permissive ld.config.txt string by scanning <rootfs>/apex for
// flattened APEX libraries (lib64/lib and bionic/). Exposed for testing.
std::string build_linkerconfig_text(const std::string& rootfs);

// Generate <rootfs>/linkerconfig/ld.config.txt atomically.
// Call after flatten_apex_files() so every flattened /apex/<name> is visible.
bool generate_linkerconfig(const std::string& rootfs, std::string* error);

} // namespace vine::rootless
