#pragma once

#include <string>
#include <utility>
#include <vector>

// Rootfs preparation for a rootless (Waydroid) guest: what Waydroid's
// host and first-stage init would have done, see docs/rootless-boot.md.
namespace vine::rootless {

// Where one instance keeps its rootless state, all under the instance dir
// (except the shared read-only content-addressed base rootfs).
struct Layout {
    std::string instance;   // <instance>: system.img, vendor.img, shared/
    std::string work;       // <instance>/rootless
    std::string rootfs;     // shared read-only base rootfs (<base_root>/<base_key>/rootfs)
    std::string overlay;    // work/overlay, per-instance writable CoW overlay
    std::string base_root;  // <files>/rootfs-base, parent of content-addressed bases
    std::string base_key;   // sha256 content-addressed key for this instance's base
    std::string store;      // work/tawcroot, tawcroot's store (<overlay>/../tawcroot)
    std::string binderfs;   // binderd's directory, /dev/binderfs in the guest
    std::string data;       // the guest's /data
    std::string run;        // /run/user/1000: wayland-0, pulse/native, boot_completed
    std::string input;      // vine_wl's input socket
    std::string logs;       // one log per process
    std::string vinefb;     // <instance>/shared/vinefb, what the app displays
};

Layout layout_for(const std::string& instance_path);

struct PrepOptions {
    std::string lib_dir;    // where libvine_lmkd.so and libvine_hal_service.so are
    std::string rom_profiles_path; // files/rom-profiles.json (may be empty)
    std::string patch_packs_bundled_path; // files/bundled-patch-packs (may be empty)
    std::string patch_packs_user_path;    // files/patch-packs (may be empty)
    int dpi = 320;
    bool host_has_32bit = false;
    bool gpu = false;       // render through vine_kumquat (gfxstream)
    int ram_mb = 0;         // vine_lmkd's budget for the guest's apps, 0: none
};

// Computes the content-addressed base key for an instance's ROM images and
// base-affecting prep options (excludes per-instance dpi, ram_mb, gpu, props.json).
std::string compute_base_key(const Layout& l, const PrepOptions& o);

// Points l.base_key and l.rootfs at <l.base_root>/<key>/rootfs.
void set_base_rootfs(Layout& l, const std::string& key);

// Returns <l.base_root>/<l.base_key> (or parent of l.rootfs if base_key is unset).
std::string base_dir_for(const Layout& l);

// Extracts system.img (and vendor.img into /vendor) into the base rootfs
// unless the base already holds these images.
bool extract_rootfs(const Layout& l, std::string* error);

// Readies a rootfs for a boot. Run before every boot: builds the shared
// content-addressed base once if missing/invalidated, then prepares the
// per-instance overlay, tawcroot store, /data, and runtime state.
bool prepare_rootfs(const Layout& l, const PrepOptions& o, std::string* error);

// `ro.<partition>.product.cpu.abilist*` set to 64-bit only and
// `ro.zygote=zygote64`; other lines unchanged.
std::string props_64bit_only(const std::string& build_prop);

// `export NAME VALUE` lines of an init.environ.rc
std::vector<std::pair<std::string, std::string>> parse_environ_rc(const std::string& text);

} // namespace vine::rootless
