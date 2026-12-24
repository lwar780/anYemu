#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vine::rootless {

struct ApexManifestInfo {
    std::string name;
    int64_t version = 0;
    std::string version_name;
    bool provide_shared_apex_libs = false;
};

// Decode name (field 1), version (field 2), versionName (field 5), and
// provideSharedApexLibs (field 11) from a serialized apex_manifest.pb.
ApexManifestInfo parse_apex_manifest_pb(const std::vector<uint8_t>& data);

// Build a payload-free APEX zip containing all entries except apex_payload.img
// (preserving AndroidManifest.xml, apex_manifest.pb, etc. raw bytes verbatim)
// and preserving the original APK Signing Block verbatim immediately before
// the Central Directory. Sets *has_signing_block to true if an APK Signing
// Block was found and copied.
bool build_apex_stub_zip(const std::vector<uint8_t>& apex_zip,
                         std::vector<uint8_t>& out_stub,
                         bool* has_signing_block,
                         std::string* error);

// Format /apex/<pkg>/.vine_apex_meta key=value metadata content.
std::string format_apex_meta(const std::string& partition,
                             const std::string& preinstalled_path,
                             int64_t version_code,
                             const std::string& version_name,
                             bool has_classpath_jars,
                             bool provide_shared_apex_libs,
                             bool has_stub);

// Flatten *.apex / *.capex files under <rootfs>/{system,system_ext,product,vendor,odm}/apex
// into <rootfs>/apex/<package>/ directories so the guest does not need
// loop devices or device-mapper (rootless app sandbox cannot use them).
// Also persists <rootfs>/apex/<package>/.vine_apex_meta and a payload-free
// signed stub container at <rootfs>/apex/<package>/.vine_apex_stub.apex.
// Returns false with an error message if an APEX package cannot be unpacked.
bool flatten_apex_files(const std::string& rootfs, const std::string& owners_path,
                        std::string* error);

}  // namespace vine::rootless
