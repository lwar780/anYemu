#include "rootless_prep.h"
#include "ext4_extract.h"
#include "apex_flatten.h"
#include "linkerconfig_gen.h"
#include "rootless_profile.h"
#include "rootless_patchpacks.h"
#include "../utils/vine_utils.h"
#include <algorithm>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace vine::rootless {

namespace {

const char* const kStampVersion = "vine-rootfs 3";

bool fail(std::string* error, const std::string& what) {
    if (error) *error = what;
    return false;
}

bool fail_errno(std::string* error, const std::string& what) {
    return fail(error, what + ": " + strerror(errno));
}

// What the stamp records about the images a rootfs came from
std::string image_stamp(const Layout& l) {
    std::string s = std::string(kStampVersion) + "\n";
    for (const char* name : {"system.img", "vendor.img", "product.img", "system_ext.img", "odm.img"}) {
        struct stat st{};
        if (stat((l.instance + "/" + name).c_str(), &st) != 0) continue;
        s += std::string(name) + " " + std::to_string((long long)st.st_size) + " " + std::to_string((long long)st.st_mtime) + "\n";
    }
    return s;
}

bool remove_if_exists(const std::string& path, std::string* error) {
    struct stat st{};
    if (lstat(path.c_str(), &st) != 0) return true;
    return remove_recursive(path) || fail(error, "could not remove " + path);
}

bool write_mode(const std::string& path, const std::string& text, mode_t mode, std::string* error) {
    if (!write_file_atomic(path, text, mode)) return fail(error, "could not write " + path);
    // init skips group/world-writable rc files whatever the umask did
    return chmod(path.c_str(), mode) == 0 || fail_errno(error, "chmod " + path);
}

bool copy_mode(const std::string& src, const std::string& dst, mode_t mode, std::string* error) {
    const std::string tmp = dst + ".tmp";
    if (!copy_file_sparse(src, tmp)) return fail(error, "could not copy " + src);
    if (chmod(tmp.c_str(), mode) != 0 || rename(tmp.c_str(), dst.c_str()) != 0) {
        unlink(tmp.c_str());
        return fail_errno(error, "install " + dst);
    }
    return true;
}

bool symlink_over(const std::string& target, const std::string& path, std::string* error) {
    unlink(path.c_str());
    return symlink(target.c_str(), path.c_str()) == 0 || fail_errno(error, "symlink " + path);
}

bool mkdirs_or_fail(const std::string& path, std::string* error) {
    return mkdirs(path) || fail(error, "could not create " + path);
}

// Idempotently ensure `spec` (format: "SRC:DST[:ro]", no leading "-b") is
// present in <instance>/debug/extra_binds without clobbering existing entries.
// Instance::launch_init reads this file line-by-line after binds(layout_) (which
// already mounts /sys:/sys) and passes "-b <line>" to libtawcroot.so.
bool ensure_extra_bind(const Layout& l, const std::string& spec, std::string* error) {
    const std::string debug_dir = l.instance + "/debug";
    if (!mkdirs_or_fail(debug_dir, error)) return false;
    const std::string path = debug_dir + "/extra_binds";
    const std::string existing = read_file(path).value_or("");
    size_t pos = 0;
    while (pos < existing.size()) {
        const size_t nl = existing.find('\n', pos);
        std::string line = (nl == std::string::npos)
                               ? existing.substr(pos)
                               : existing.substr(pos, nl - pos);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) {
            line.pop_back();
        }
        if (!line.empty() && line[0] != '#') {
            if (line == spec || line.compare(0, spec.size() + 1, spec + ":") == 0) {
                return true;
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    std::string out = existing;
    if (!out.empty() && out.back() != '\n') out.push_back('\n');
    out += spec;
    out.push_back('\n');
    return write_mode(path, out, 0644, error);
}

// `rc` with `option` added to `service`'s definition (after its
// backslash-continued first line); unchanged if it has no such service
std::string with_service_option(const std::string& rc, const std::string& service, const std::string& option) {
    const std::string head = "service " + service + " ";
    size_t at = rc.compare(0, head.size(), head) == 0 ? 0 : rc.find("\n" + head);
    if (at == std::string::npos) return rc;
    if (at) ++at;
    size_t end = rc.find('\n', at);
    while (end != std::string::npos && end > 0 && rc[end - 1] == '\\') end = rc.find('\n', end + 1);
    if (end == std::string::npos) return rc + "\n    " + option + "\n";
    return rc.substr(0, end + 1) + "    " + option + "\n" + rc.substr(end + 1);
}

// Whether `service`'s stanza in `rc` already contains an option line `option`.
bool service_has_option(const std::string& rc, const std::string& service, const std::string& option) {
    const std::string head = "service " + service + " ";
    size_t at = rc.compare(0, head.size(), head) == 0 ? 0 : rc.find("\n" + head);
    if (at == std::string::npos) return false;
    if (at) ++at;
    size_t end = rc.find('\n', at);
    while (end != std::string::npos && end > 0 && rc[end - 1] == '\\') end = rc.find('\n', end + 1);
    size_t pos = end == std::string::npos ? rc.size() : end + 1;
    while (pos < rc.size()) {
        size_t nl = rc.find('\n', pos);
        const size_t line_end = nl == std::string::npos ? rc.size() : nl;
        std::string line = rc.substr(pos, line_end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            if (first == 0 && line[0] != '#') break;
            if (line.compare(first, option.size(), option) == 0 &&
                (first + option.size() == line.size() ||
                 line[first + option.size()] == ' ' ||
                 line[first + option.size()] == '\t')) {
                return true;
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return false;
}

// The rc that adapts init's services to an app sandbox
void append_disabled_services(std::string* rc, const std::vector<std::string>& services) {
    if (!rc || services.empty()) return;
    std::unordered_set<std::string> seen;
    size_t pos = 0;
    while (pos < rc->size()) {
        size_t nl = rc->find('\n', pos);
        size_t end = (nl == std::string::npos) ? rc->size() : nl;
        size_t i = pos;
        while (i < end && ((*rc)[i] == ' ' || (*rc)[i] == '\t')) ++i;
        if (end - i > 8 && rc->compare(i, 8, "service ") == 0) {
            size_t name_start = i + 8;
            while (name_start < end && ((*rc)[name_start] == ' ' || (*rc)[name_start] == '\t')) ++name_start;
            size_t name_end = name_start;
            while (name_end < end && (*rc)[name_end] != ' ' && (*rc)[name_end] != '\t' && (*rc)[name_end] != '\r') ++name_end;
            if (name_end > name_start) seen.insert(rc->substr(name_start, name_end - name_start));
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    for (const auto& svc : services) {
        if (svc.empty() || svc.find_first_of(" \t\r\n") != std::string::npos) continue;
        if (!seen.insert(svc).second) continue;
        *rc += "\n"
               "# Disabled by ROM profile (init_disable_services)\n"
               "service " + svc + " /system/bin/sleep 864000\n"
               "    disabled\n"
               "    override\n";
    }
}

std::string rootless_rc(bool own_audio_hal, bool gpu, int ram_mb, bool modern_vendor) {
    std::string rc =
        // lmkd needs PSI or memcg, both closed to apps: vine_lmkd kills
        // by system_server's priorities, within the instance's RAM
        "service lmkd /system/bin/vine_lmkd" + (ram_mb > 0 ? " --budget-mb " + std::to_string(ram_mb) : std::string()) + "\n"
        "    class core\n"
        "    seclabel u:r:lmkd:s0\n"
        "    user lmkd\n"
        "    group lmkd system readproc\n"
        "    capabilities DAC_OVERRIDE KILL IPC_LOCK SYS_NICE SYS_RESOURCE\n"
        "    socket lmkd seqpacket+passcred 0660 system system\n"
        "    task_profiles ServiceCapacityLow\n"
        "    override\n"
        "\n"
        // Guest-side hardware bridge: mirrors host /run/user/1000/telephony.json
        // into gsm.* props, mirrors location.json into vine.location.* and injects
        // fixes via `cmd location` mock providers (VINE_LOCATION_INJECT=1),
        // publishes a guest-only Luhn-valid IMEI derived from ro.product.* identity
        // (persist.vine.imei), and writes dial.req via --dial.
        "service vine_host_bridge /system/bin/vine_host_bridge\n"
        "    class core\n"
        "    user root\n"
        "    group root system\n"
        "    socket vine_dial stream 0666 system system\n"
        "    setenv VINE_LOCATION_INJECT 1\n"
        "\n"
        // No keychords: init would open the input FIFOs and block until
        // the hwcomposer writes one
        "service bugreport /system/bin/dumpstate -d -p -z\n"
        "    seclabel u:r:dumpstate:s0\n"
        "    oneshot\n"
        "    disabled\n"
        "    override\n"
        "\n"
        // Waydroid's statsd can't find libstatssocket (APEX library
        // namespaces) and would restart every few seconds (init.rc
        // starts it by name, so `disabled` alone is not enough)
        "service statsd /apex/com.android.os.statsd/bin/statsd\n"
        "    class main\n"
        "    seclabel u:r:statsd:s0\n"
        "    disabled\n"
        "    oneshot\n"
        "    override\n"
        // Perfetto's traced tries to bind vsock://-1:2010 and exits 1 with
        // EACCES in the app sandbox (perfetto.rc starts it by name on
        // persist.traced.enable=1, so `disabled` alone is not enough).
        "service traced /system/bin/traced\n"
        "    class late_start\n"
        "    seclabel u:r:traced:s0\n"
        "    disabled\n"
        "    oneshot\n"
        "    override\n"
        // Flattened APEXes cannot be loop-mounted by stock apexd, so apexd
        // reports no active APEXes and PackageManager skips /apex/*/priv-app.
        // vine_apex_service serves android.apex.IApexService for /apex/*.
        "service apexd /system/bin/vine_apex_service\n"
        "    interface aidl apexservice\n"
        "    seclabel u:r:apexd:s0\n"
        "    class core\n"
        "    user root\n"
        "    group system\n"
        "    oneshot\n"
        "    disabled\n"
        "    override\n"
        // 32-bit zygote_secondary exits on 64-bit-only setups and has
        // "onrestart restart zygote", spawning duplicate system_servers.
        "service zygote_secondary /system/bin/sleep 864000\n"
        "    seclabel u:r:zygote:s0\n"
        "    disabled\n"
        "    override\n"
        // ColorOS boot_monitor_service escalates its reboot ladder on
        // rootless (every system_server restart -> pms_restore -> reboot).
        // Keep the socket/name so clients don't spam errors, but make the
        // service a harmless sleep.
        "service boot_monitor_service /system/bin/sleep 864000\n"
        "    user system\n"
        "    group system readproc\n"
        "    socket boot_monitor_service stream 0660 system system\n"
        "    disabled\n"
        "    override\n"
        "\n"
        // One-boot diagnostics: capture the logcat ring even when a boot
        // hangs or crashes; on shutdown capture again before exit.
        "service vine_logcat /system/bin/sh -c \"sleep 12; /system/bin/logcat -d -b all > /data/boot_logcat.log 2>&1; /system/bin/getprop > /data/boot_props.txt 2>&1; /system/bin/ps -A > /data/boot_ps.txt 2>&1\"\n"
        "    class core\n"
        "    oneshot\n"
        "    disabled\n"
        "    user root\n"
        "    group root\n"
        "\n"
        "on early-fs\n"
        "    start vine_logcat\n"
        "\n"
        "on shutdown\n"
        "    exec - root root -- /system/bin/sh -c \"/system/bin/logcat -d -b all > /data/last_logcat.log 2>&1\"\n"
        "\n"
        // Continuous logcat: the one-shot capture above runs too late for
        // boots that die within the first few seconds.
        "service vine_live_logcat /system/bin/sh -c \"/system/bin/logcat -b all -v time -r 8192 -n 1 -f /data/vine_live_logcat.log\"\n"
        "    class core\n"
        "    user root\n"
        "    group root\n"
        "\n"
        "on early-fs\n"
        "    start vine_live_logcat\n"
        "\n"
        // llvmpipe rasterizes in the drawing thread: with its own
        // rasterizer threads, now and then one runs a shader whose JIT
        // code was already released (SEGV_ACCERR in llvmpipe-N), which
        // takes SurfaceFlinger or an app down
        "on early-init\n"
        "    export LP_NUM_THREADS 0\n"
        // The audio HAL's libpulse takes PULSE_RUNTIME_PATH only when it
        // is its own and 0700, or it never connects to vine_pulse
        "    export PULSE_RUNTIME_PATH /run/user/1000/pulse\n"
        "    chown audioserver audio /run/user/1000/pulse\n"
        "    chmod 0700 /run/user/1000/pulse\n";
    if (gpu) {
        // gfxstream-vk talks to vine_kumquat over kumquat's socket
        rc += "    export VIRTGPU_KUMQUAT 1\n"
              "    export VIRTGPU_KUMQUAT_GPU_SOCKET /run/user/1000/kumquat-gpu-0\n";
    }
    if (!modern_vendor) {
        // Old Waydroid vendor exposes only audio@4.0: stock Android 16
        // audioserver SIGSEGVs, so vine_apex_service registers instant-return
        // audio stubs and this placeholder keeps the service slot quiet.
        rc += "\n"
              "service audioserver /system/bin/sleep 864000\n"
              "    seclabel u:r:audioserver:s0\n"
              "    disabled\n"
              "    override\n";
    }
    rc += "\n"
        // Emulated storage without FUSE (libvine_vold_shim fakes vold's
        // FUSE mount): /data/media where FUSE and its pass-through would
        // be, before zygote forks apps that bind /mnt/user/0 onto /storage
        "on post-fs-data\n"
        "    mkdir /mnt/user/0 0710 shell everybody\n"
        "    mkdir /mnt/user/0/emulated 0700 root root\n"
        "    mkdir /mnt/pass_through/0 0710 root media_rw\n"
        "    mkdir /mnt/pass_through/0/emulated 0710 root media_rw\n"
        "    mount none /data/media /mnt/user/0/emulated bind rec\n"
        "    mount none /data/media /mnt/pass_through/0/emulated bind rec\n"
        "    mount none /mnt/user/0 /storage bind rec\n"
        "\n"
        // The engine's boot signal, in its /run/user/1000
        "on property:sys.boot_completed=1\n"
        "    write /run/user/1000/boot_completed 1\n";
    if (own_audio_hal) {
        // The image's audio HAL service is 32-bit only; its 64-bit
        // implementations are served by our passthrough service. Newer
        // LineageOS 23.x vendors ship HIDL audio@7.1 + effect@7.0.
        rc += "\n"
              "service vendor.audio-hal /vendor/bin/hw/vine_hal_service ";
        if (modern_vendor) {
            rc += "android.hardware.audio@7.1::IDevicesFactory "
                  "android.hardware.audio.effect@7.0::IEffectsFactory\n"
                  "    interface android.hardware.audio@7.1::IDevicesFactory default\n"
                  "    interface android.hardware.audio.effect@7.0::IEffectsFactory default";
        } else {
            rc += "android.hardware.audio@4.0::IDevicesFactory "
                  "android.hardware.audio.effect@4.0::IEffectsFactory\n"
                  "    interface android.hardware.audio@4.0::IDevicesFactory default\n"
                  "    interface android.hardware.audio.effect@4.0::IEffectsFactory default";
        }
        rc += "\n"
              "    seclabel u:r:hal_audio_default:s0\n"
              "    setenv PULSE_RUNTIME_PATH /run/user/1000/pulse\n"
              "    class hal\n"
              "    user audioserver\n"
              "    group audio camera drmrpc inet media mediadrm net_bt net_bt_admin net_bw_acct wakelock context_hub system\n"
              "    capabilities BLOCK_SUSPEND SYS_NICE\n"
              "    onrestart restart audioserver\n"
              "    override\n";
    }
    // Waydroid's graphics.composer@2.1-service (shipped by both the old and
    // the modern Waydroid vendor) waits forever for
    // vendor.waydroid.task@1.0::IWaydroidTask/default before it registers
    // IComposer. Its implementation ships in the Waydroid *system* image,
    // which an OEM GSI replaces, so provide it for every vendor.
    rc += "\n"
          "service task-hal-1-0 /vendor/bin/hw/vendor.waydroid.task@1.0-service\n"
          "    interface vendor.waydroid.task@1.0::IWaydroidTask default\n"
          "    class hal\n"
          "    user system\n"
          "    group system\n";
    if (!modern_vendor) {
        // Android 16 GSIs' HintManagerService requires the AIDL power HAL
        // (android.hardware.power.IPower/default). The Waydroid arm64 vendor only
        // ships the HIDL power@1.0 service, so system_server's
        // IPower.Stub.asInterface() is null and HintManagerService.<init> NPEs.
        rc += "\n"
              "service vendor.power-hal-aidl /vendor/bin/hw/vendor.waydroid.power-service\n"
              "    class hal\n"
              "    user system\n"
              "    group system\n";
    }
    // NothingOS init.rc only starts class main/late_start in `on nonencrypted`,
    // which init queues from fs_mgr_mount_all's result; without a device fstab
    // mount_all fails and installd never starts. Start the classes at boot.
    rc += "\n"
          "on boot\n"
          "    class_start main\n"
          "    class_start late_start\n";
    return rc;
}

// What Waydroid's host writes with no GPU device: software GLES (ANGLE on
// lavapipe) over memfd-backed gralloc buffers. With the GPU, ANGLE runs
// on gfxstream-vk and gralloc hands out host ColorBuffers. gralloc "vine"
// (not "default") makes the hwcomposer pass buffers on by handle over
// android_wlegl, so frames stay on the GPU. zygote must not preload the
// driver, or its kumquat socket leaks into every fork and zygote's fd
// check aborts.
std::string waydroid_prop(int dpi, bool gpu) {
    return std::string(gpu ? "ro.hardware.gralloc=vine\n" : "ro.hardware.gralloc=default\n") +
           "ro.hardware.egl=angle\n" +
           // Android 17 ANGLE asks for VK_KHR_line_rasterization when the driver
           // advertises it; the Mesa gfxstream driver advertises the KHR alias
           // but rejects it at vkCreateDevice (VK_ERROR_EXTENSION_NOT_PRESENT),
           // which takes SurfaceFlinger down before it can draw. Disable that
           // single ANGLE feature so eglInitialize/chooseConfig succeed.
           "debug.angle.feature_overrides_disabled=bresenhamLineRasterization\n" +
           (gpu ? "ro.hardware.vulkan=gfxstream\nro.vendor.vine.gpu=1\nro.zygote.disable_gl_preload=true\n" : "ro.hardware.vulkan=lvp\n") +
           "sys.use_memfd=true\n"
           // Codec2 takes linear buffers from DMA-BUF heaps, which apps
           // can't open: gralloc blobs instead (ION | BUFFERQUEUE | BLOB)
           "debug.stagefright.c2-poolmask=851968\n"
           // The phone's own volume sets the loudness; a guest volume
           // below max only attenuates twice
           "ro.config.media_vol_default=15\n"
           "ro.opengles.version=196610\n"
           "ro.sf.lcd_density=" + std::to_string(dpi) + "\n"
           // Android 16+/17 SurfaceFlinger reads this one (logs "ro.sf.init.lcd_density
           // must be defined as a build property" and falls back to 213 dpi otherwise)
           "ro.sf.init.lcd_density=" + std::to_string(dpi) + "\n"
           "waydroid.background_start=false\n"
           "waydroid.stub_sensors_hal=1\n";
}

// True for a 32-bit ELF file
// java.io.DataOutputStream's writeUTF / writeInt
void put_utf(std::string& out, const std::string& s) {
    out += char(s.size() >> 8);
    out += char(s.size() & 0xff);
    out += s;
}

void put_int(std::string& out, uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) out += char((v >> shift) & 0xff);
}

} // namespace

// The fake eth0's static configuration, in IpConfigStore's format:
// EthernetTracker brings eth0 up with it, no DHCP needed.
std::string ethernet_ipconfig() {
    std::string out;
    put_int(out, 3);
    put_utf(out, "ipAssignment");
    put_utf(out, "STATIC");
    put_utf(out, "linkAddress");
    put_utf(out, "10.0.2.15");
    put_int(out, 24);
    put_utf(out, "gateway");
    put_int(out, 0); // default route
    put_int(out, 1);
    put_utf(out, "10.0.2.2");
    for (const char* dns : {"8.8.8.8", "1.1.1.1"}) {
        put_utf(out, "dns");
        put_utf(out, dns);
    }
    put_utf(out, "proxySettings");
    put_utf(out, "NONE");
    put_utf(out, "id");
    put_utf(out, "eth0");
    put_utf(out, "eos");
    return out;
}

namespace {

bool is_elf32(const std::string& path) {
    const auto head = read_file_prefix(path, 5);
    return head && head->size() == 5 && head->compare(0, 4, "\x7f" "ELF") == 0 && (*head)[4] == 1;
}

// The HAL a vendor service binary serves, from its name:
// android.hardware.media.omx@1.0-service -> android.hardware.media.omx
std::string hal_of_binary(const std::string& path) {
    std::string base = path.substr(path.rfind('/') + 1);
    const size_t at = base.find('@');
    if (at != std::string::npos) return base.substr(0, at);
    const size_t svc = base.find("-service");
    return svc == std::string::npos ? base : base.substr(0, svc);
}

// The manifest without the <hal> entries named `hal`
std::string drop_manifest_hal(const std::string& xml, const std::string& hal) {
    std::string out;
    size_t pos = 0;
    for (;;) {
        const size_t start = xml.find("<hal", pos);
        if (start == std::string::npos) break;
        const size_t end = xml.find("</hal>", start);
        if (end == std::string::npos) break;
        const size_t stop = end + 6;
        const std::string block = xml.substr(start, stop - start);
        const bool drop = block.find("<name>" + hal + "</name>") != std::string::npos;
        size_t line_start = start;
        while (line_start > pos && (xml[line_start - 1] == ' ' || xml[line_start - 1] == '\t')) --line_start;
        out += xml.substr(pos, (drop ? line_start : stop) - pos);
        pos = stop;
        if (drop && pos < xml.size() && xml[pos] == '\n') ++pos;
    }
    return out + xml.substr(pos);
}

// Removes matching <fqname> lines from the <hal> entries named `hal`,
// leaving the rest of the <hal> block (transport, name, other fqnames) intact.
std::string drop_manifest_hal_fqnames(const std::string& xml,
                                      const std::string& hal,
                                      const std::vector<std::string>& fqname_prefixes) {
    std::string out;
    size_t pos = 0;
    const std::string hal_tag = "<name>" + hal + "</name>";
    for (;;) {
        const size_t start = xml.find("<hal", pos);
        if (start == std::string::npos) break;
        const size_t end = xml.find("</hal>", start);
        if (end == std::string::npos) break;
        const size_t stop = end + 6;
        const std::string block = xml.substr(start, stop - start);
        if (block.find(hal_tag) == std::string::npos) {
            out += xml.substr(pos, stop - pos);
            pos = stop;
            continue;
        }
        out += xml.substr(pos, start - pos);
        size_t bpos = 0;
        while (bpos < block.size()) {
            const size_t nl = block.find('\n', bpos);
            const size_t line_end = (nl == std::string::npos) ? block.size() : nl + 1;
            const std::string line = block.substr(bpos, line_end - bpos);
            bool drop = false;
            if (line.find("<fqname>") != std::string::npos) {
                for (const auto& prefix : fqname_prefixes) {
                    if (line.find(prefix) != std::string::npos) {
                        drop = true;
                        break;
                    }
                }
            }
            if (!drop) out += line;
            bpos = line_end;
        }
        pos = stop;
    }
    return out + xml.substr(pos);
}

// Android 16/17 libui (ColorOS 17) requires Gralloc4 mapper@4.x. Earlier
// prep disabled the vendor mapper4 impls and stripped their VINTF entries,
// which made SurfaceFlinger abort with "gralloc-mapper is missing".
// Re-enable them idempotently (including already .disabled files).
bool restore_modern_gralloc_mappers(const std::string& R, std::string* error) {
    static const char* const kHwDirs[] = {
        "/vendor/lib64/hw",
        "/vendor/lib/hw",
        "/vendor/odm/lib64/hw",
        "/vendor/odm/lib/hw",
        "/odm/lib64/hw",
        "/odm/lib/hw",
    };
    static const char* const kMapperPrefixes[] = {
        "android.hardware.graphics.mapper@4.0-impl",
        "android.hardware.graphics.mapper@3.0-impl",
    };
    for (const char* rel : kHwDirs) {
        const std::string dir = R + rel;
        DIR* d = opendir(dir.c_str());
        if (!d) continue;
        std::vector<std::string> to_restore;
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            const std::string suffix = ".so.disabled";
            if (n.size() <= suffix.size() || n.compare(n.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
            bool match = false;
            for (const char* prefix : kMapperPrefixes) {
                const size_t plen = strlen(prefix);
                if (n.size() > plen && n.compare(0, plen, prefix) == 0) {
                    match = true;
                    break;
                }
            }
            if (!match) continue;
            struct stat st{};
            const std::string src = dir + "/" + n;
            if (lstat(src.c_str(), &st) == 0 && (S_ISREG(st.st_mode) || S_ISLNK(st.st_mode))) {
                to_restore.push_back(n);
            }
        }
        closedir(d);
        for (const auto& n : to_restore) {
            const std::string src = dir + "/" + n;
            const std::string dst = src.substr(0, src.size() - 9);
            if (rename(src.c_str(), dst.c_str()) != 0) {
                return fail_errno(error, "restore " + src);
            }
        }
    }

    const std::string vintf = R + "/vendor/etc/vintf";
    std::vector<std::string> manifests = {vintf + "/manifest.xml"};
    if (DIR* d = opendir((vintf + "/manifest").c_str())) {
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] != '.') manifests.push_back(vintf + "/manifest/" + e->d_name);
        }
        closedir(d);
    }
    for (const auto& m : manifests) {
        const auto xml = read_file(m);
        if (!xml) continue;
        std::string edited = *xml;
        if (edited.find("android.hardware.graphics.mapper") != std::string::npos &&
            edited.find("@4.0::IMapper/default") == std::string::npos) {
            const std::string fq = "<fqname>@2.0::IMapper/default</fqname>";
            const size_t p = edited.find(fq);
            if (p != std::string::npos) {
                edited.insert(p, "<fqname>@4.0::IMapper/default</fqname>\n        ");
            }
        }
        if (edited != *xml && !write_mode(m, edited, 0644, error)) return false;
    }
    return true;
}

bool drop_vendor_hals(const std::string& R, const std::vector<std::string>& hals, std::string* error);

// init's keychord watcher (started only when some service has `keycodes`)
// opens every node that appears in /dev/input with a blocking open(). The
// hwcomposer creates its wl_*_events FIFOs there during `class_start hal`,
// so init's main thread sleeps in wait_for_partner and never reaches
// `class_start core`: no surfaceflinger, no boot (OneUI's dumpstate.rc).
bool drop_keychords(const std::string& R, std::string* error) {
    for (const char* dir : {"/system/etc/init", "/system/etc/init/hw", "/system_ext/etc/init",
                            "/system/system_ext/etc/init", "/product/etc/init",
                            "/system/product/etc/init", "/vendor/etc/init",
                            "/vendor/etc/init/hw", "/odm/etc/init"}) {
        const std::string init_dir = R + dir;
        DIR* d = opendir(init_dir.c_str());
        if (!d) continue;
        std::vector<std::string> rcs;
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() > 3 && n.compare(n.size() - 3, 3, ".rc") == 0) rcs.push_back(init_dir + "/" + n);
        }
        closedir(d);
        for (const auto& rc : rcs) {
            const auto text = read_file(rc);
            if (!text || text->find("keycodes") == std::string::npos) continue;
            std::string out;
            bool changed = false;
            for (const auto& line : split_lines(*text)) {
                const size_t a = line.find_first_not_of(" \t");
                if (a != std::string::npos && line.compare(a, 8, "keycodes") == 0 &&
                    a + 8 < line.size() && (line[a + 8] == ' ' || line[a + 8] == '\t')) {
                    changed = true;
                    continue;
                }
                out += line + "\n";
            }
            if (changed && !write_mode(rc, out, 0644, error)) return false;
        }
    }
    return true;
}

// Services the host can't run (32-bit only binaries, e.g. mediaserver and
// the omx HAL): their rc files go, and for vendor HALs their VINTF entries
// too, so nothing waits for them (system_server waits forever for a
// declared IOmxStore) and init does not restart them over and over.
// `keep` is served by our own service instead.
bool drop_32bit_services(const std::string& R, const std::string& keep, std::string* error) {
    std::vector<std::string> hals;
    for (const char* dir : {"/system/etc/init", "/vendor/etc/init"}) {
    const bool vendor = dir[1] == 'v';
    const std::string init_dir = R + dir;
    if (DIR* d = opendir(init_dir.c_str())) {
        std::vector<std::string> rcs;
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() > 3 && n.compare(n.size() - 3, 3, ".rc") == 0) rcs.push_back(n);
        }
        closedir(d);
        for (const auto& n : rcs) {
            const std::string rc = init_dir + "/" + n;
            bool any = false, all32 = true;
            std::vector<std::string> rc_hals;
            for (const auto& line : split_lines(read_file(rc).value_or(""))) {
                char name[128], bin[256];
                if (sscanf(line.c_str(), " service %127s %255s", name, bin) != 2) continue;
                any = true;
                if (!is_elf32(R + bin)) {
                    all32 = false;
                    continue;
                }
                const std::string hal = hal_of_binary(bin);
                if (hal == keep) all32 = false;
                else rc_hals.push_back(hal);
            }
            if (!any || !all32) continue;
            if (unlink(rc.c_str()) != 0) return fail_errno(error, "remove " + rc);
            if (vendor) hals.insert(hals.end(), rc_hals.begin(), rc_hals.end());
        }
    }
    }
    return drop_vendor_hals(R, hals, error);
}

// Removes HALs from the vendor VINTF manifests
bool drop_vendor_hals(const std::string& R, const std::vector<std::string>& hals, std::string* error) {
    if (hals.empty()) return true;
    const std::string vintf = R + "/vendor/etc/vintf";
    std::vector<std::string> manifests = {vintf + "/manifest.xml"};
    if (DIR* d = opendir((vintf + "/manifest").c_str())) {
        while (dirent* e = readdir(d))
            if (e->d_name[0] != '.') manifests.push_back(vintf + "/manifest/" + e->d_name);
        closedir(d);
    }
    for (const auto& m : manifests) {
        const auto xml = read_file(m);
        if (!xml) continue;
        std::string edited = *xml;
        for (const auto& hal : hals) edited = drop_manifest_hal(edited, hal);
        if (edited != *xml && !write_mode(m, edited, 0644, error)) return false;
    }
    return true;
}

// 64-bit-only zygote: the 64_32 one without its 32-bit secondary
std::string zygote64_rc(const std::string& zygote64_32) {
    const size_t at = zygote64_32.find("\nservice zygote_secondary");
    return at == std::string::npos ? zygote64_32 : zygote64_32.substr(0, at + 1);
}

} // namespace

Layout layout_for(const std::string& instance_path) {
    Layout l;
    l.instance = instance_path;
    l.work = instance_path + "/rootless";
    l.rootfs = l.work + "/rootfs";
    l.store = l.work + "/tawcroot";
    l.binderfs = l.work + "/binderfs";
    l.data = l.work + "/data";
    l.run = l.work + "/run";
    l.input = l.work + "/input";
    l.logs = l.work + "/logs";
    l.vinefb = instance_path + "/shared/vinefb";
    return l;
}

std::string props_64bit_only(const std::string& build_prop) {
    std::string out;
    size_t pos = 0;
    while (pos < build_prop.size()) {
        size_t nl = build_prop.find('\n', pos);
        const bool has_nl = nl != std::string::npos;
        std::string line = build_prop.substr(pos, has_nl ? nl - pos : std::string::npos);
        pos = has_nl ? nl + 1 : build_prop.size();
        const size_t eq = line.find('=');
        const std::string key = eq == std::string::npos ? "" : line.substr(0, eq);
        // ro.<partition>.product.cpu.abilist[32], partition in [a-z]*
        size_t p = 3;
        while (key.rfind("ro.", 0) == 0 && p < key.size() && key[p] >= 'a' && key[p] <= 'z') ++p;
        const std::string rest = key.rfind("ro.", 0) == 0 ? key.substr(p) : "";
        if (rest == ".product.cpu.abilist" || rest == ".cpu.abilist") line = key + "=arm64-v8a";
        else if (rest == ".product.cpu.abilist32" || rest == ".cpu.abilist32") line = key + "=";
        else if (key == "ro.zygote") line = "ro.zygote=zygote64";
        out += line;
        if (has_nl) out += "\n";
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> parse_environ_rc(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> env;
    for (const auto& raw : split_lines(text)) {
        size_t a = raw.find_first_not_of(" \t");
        if (a == std::string::npos || raw.compare(a, 7, "export ") != 0) continue;
        a = raw.find_first_not_of(" \t", a + 7);
        if (a == std::string::npos) continue;
        const size_t b = raw.find_first_of(" \t", a);
        if (b == std::string::npos) continue;
        const size_t c = raw.find_first_not_of(" \t", b);
        if (c == std::string::npos) continue;
        const size_t d = raw.find_last_not_of(" \t");
        env.emplace_back(raw.substr(a, b - a), raw.substr(c, d + 1 - c));
    }
    return env;
}

// Rootfs images such as OneUI contain absolute rootdir symlinks (/bin ->
// /system/bin, /system_ext -> /system/system_ext, /system/vendor -> /vendor).
// Host-side prep runs outside the guest chroot, so following those links
// would escape into the host's read-only /system. Relativize top-level and
// /system symlinks whose targets exist inside the extracted rootfs.
bool relativize_rootfs_symlinks(const std::string& root, const std::string& rel_dir, std::string* error) {
    const std::string dir = rel_dir.empty() ? root : root + "/" + rel_dir;
    DIR* d = opendir(dir.c_str());
    if (!d) return true;
    bool ok = true;
    while (ok) {
        dirent* e = readdir(d);
        if (!e) break;
        const std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        const std::string p = dir + "/" + n;
        struct stat st{};
        if (lstat(p.c_str(), &st) != 0 || !S_ISLNK(st.st_mode)) continue;
        char buf[PATH_MAX];
        const ssize_t len = readlink(p.c_str(), buf, sizeof(buf) - 1);
        if (len <= 0) continue;
        buf[len] = '\0';
        if (buf[0] != '/') continue;
        const std::string target_rel = buf + 1;
        struct stat target_st{};
        if (stat((root + "/" + target_rel).c_str(), &target_st) != 0) continue;
        std::string rel;
        if (!rel_dir.empty()) {
            size_t depth = 1;
            for (char c : rel_dir)
                if (c == '/') ++depth;
            for (size_t i = 0; i < depth; ++i) rel += "../";
        }
        rel += target_rel;
        if (unlink(p.c_str()) != 0 || symlink(rel.c_str(), p.c_str()) != 0) {
            ok = fail_errno(error, "relativize symlink " + p);
        }
    }
    closedir(d);
    return ok;
}

bool extract_rootfs(const Layout& l, std::string* error) {
    const std::string stamp_path = l.work + "/rootfs.stamp";
    const std::string stamp = image_stamp(l);
    if (is_directory(l.rootfs) && read_file(stamp_path).value_or("") == stamp) return true;
    if (!is_regular_file(l.instance + "/system.img")) return fail(error, "this instance has no system.img");

    unlink(stamp_path.c_str());
    // The rootfs is rebuilt from the image, but /data is the guest's own user data
    // and must survive a re-extract (lazy rootfs reclaim, replaced images, ...).
    if (!remove_if_exists(l.rootfs, error) || !remove_if_exists(l.store, error)) return false;
    if (!mkdirs_or_fail(l.rootfs, error) || !mkdirs_or_fail(l.store, error)) return false;
    const std::string owners = l.store + "/owners";
    char err[512];
    if (vine_ext4_extract((l.instance + "/system.img").c_str(), l.rootfs.c_str(), owners.c_str(), err, sizeof err) != 0) {
        return fail(error, std::string("system.img: ") + err);
    }
    if (is_regular_file(l.instance + "/vendor.img")) {
        if (!mkdirs_or_fail(l.rootfs + "/vendor", error)) return false;
        if (vine_ext4_extract((l.instance + "/vendor.img").c_str(), (l.rootfs + "/vendor").c_str(), owners.c_str(), err, sizeof err) != 0) {
            return fail(error, std::string("vendor.img: ") + err);
        }
    }
    // Separate dynamic partitions (e.g. OxygenOS 11): mount points in system.img
    // are empty directories, the contents live in their own images.
    for (const auto& part : std::vector<std::pair<const char*, const char*>>{
             {"product.img", "product"}, {"system_ext.img", "system_ext"}, {"odm.img", "odm"}}) {
        if (!is_regular_file(l.instance + "/" + part.first)) continue;
        const std::string dest = l.rootfs + "/" + part.second;
        struct stat st{};
        if (lstat(dest.c_str(), &st) == 0) {
            // A system.img that already ships the tree (symlink) does not need the image.
            if (!S_ISDIR(st.st_mode)) continue;
            // On the device the partition is mounted over this directory, so its
            // contents replace whatever placeholders system.img carries there
            // (OxygenOS 11 ships /odm symlinks to /vendor/odm/*).
            if (!remove_if_exists(dest, error)) return false;
        }
        if (!mkdirs_or_fail(dest, error)) return false;
        if (vine_ext4_extract((l.instance + "/" + part.first).c_str(), dest.c_str(), owners.c_str(), err, sizeof err) != 0) {
            return fail(error, std::string(part.first) + ": " + err);
        }
    }
    if (!is_regular_file(l.rootfs + "/system/bin/init")) return fail(error, "system.img is not a system-as-root image (no /system/bin/init)");
    if (!relativize_rootfs_symlinks(l.rootfs, "", error)) return false;
    if (!relativize_rootfs_symlinks(l.rootfs, "system", error)) return false;
    return write_file_atomic(stamp_path, stamp) || fail(error, "could not write " + stamp_path);
}

// init turns a failed `reboot_on_failure` service into an immediate system
// power-off; under tawcroot reboot() is ENOSYS and init then loops on
// InitFatalReboot. Remove the option from every rc init parses so a
// service that cannot work here (bpfloader: no eBPF, exits 23) fails
// without killing the boot.
bool strip_reboot_on_failure_dir(const std::string& dir, std::string* error) {
    DIR* d = opendir(dir.c_str());
    if (!d) return true;
    bool ok = true;
    while (ok) {
        dirent* e = readdir(d);
        if (!e) break;
        const std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        const std::string p = dir + "/" + n;
        struct stat st{};
        if (lstat(p.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            ok = strip_reboot_on_failure_dir(p, error);
            continue;
        }
        // AOSP init's Parser::ParseConfigDir parses every regular file in
        // the directory, whatever its name (e.g. netbpfload.35rc).
        if (!S_ISREG(st.st_mode)) continue;
        const auto text = read_file(p);
        if (!text) continue;
        const bool has_reboot = text->find("reboot_on_failure") != std::string::npos;
        const bool has_memfd = text->find("use_memfd") != std::string::npos;
        const bool has_zygote_rst = text->find("onrestart restart") != std::string::npos &&
                                    text->find("zygote") != std::string::npos;
        if (!has_reboot && !has_memfd && !has_zygote_rst) continue;
        std::string out;
        out.reserve(text->size());
        size_t pos = 0;
        while (pos < text->size()) {
            const size_t nl = text->find('\n', pos);
            const size_t len = nl == std::string::npos ? text->size() - pos : nl - pos;
            const std::string line = text->substr(pos, len);
            const size_t first = line.find_first_not_of(" \t");
            bool drop = first != std::string::npos &&
                        line.compare(first, 17, "reboot_on_failure") == 0 &&
                        (line.size() == first + 17 || line[first + 17] == ' ' ||
                         line[first + 17] == '\t' || line[first + 17] == '\r');
            // OEM init.rc forces sys.use_memfd=false (its kernel lacks the
            // ashmem ioctls on memfd; we do have them). Without memfd
            // libcutils opens /dev/ashmem, which does not exist here, and
            // system_server dies in ApplicationSharedMemory ("Failed to
            // create ashmem"). Drop the override so the waydroid.prop
            // value sys.use_memfd=true stands.
            if (first != std::string::npos && line.compare(first, 22, "setprop sys.use_memfd ") == 0)
                drop = true;
            if (first != std::string::npos &&
                line.compare(first, 17, "onrestart restart") == 0 &&
                line.find("zygote", first + 17) != std::string::npos)
                drop = true;
            if (!drop) {
                out += line;
                if (nl != std::string::npos) out += '\n';
            }
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
        const mode_t mode = st.st_mode & 0777;
        if (!write_file_atomic(p, out, mode) || chmod(p.c_str(), mode) != 0) {
            ok = fail_errno(error, "rewrite " + p);
        }
    }
    closedir(d);
    return ok;
}

// Android's ContextImpl.ensurePrivateDirExists() only creates one level at a
// time and surfaces ENOENT when a package's standard subdir is missing; on
// rootless images the framework creates /data/user_de/0/<pkg> and
// /data/data/<pkg> but not always databases/shared_prefs/etc. Pre-create the
// standard set for every existing package so system services (e.g. ColorOS
// Athena / exsystemservice) don't crash with SQLITE_CANTOPEN during boot.
void precreate_app_data_subdirs(const std::string& data_root) {
    static const char* const subs[] = {"cache", "code_cache", "databases",
                                        "shared_prefs", "files", "no_backup"};
    for (const char* rel : {"/user_de/0", "/data"}) {
        const std::string root = data_root + rel;
        DIR* d = opendir(root.c_str());
        if (!d) continue;
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            const std::string base = root + "/" + e->d_name;
            struct stat st{};
            if (lstat(base.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
            for (const char* sub : subs) {
                const std::string p = base + "/" + sub;
                if (mkdir(p.c_str(), 0770) == 0 || errno == EEXIST) {
                    (void)chmod(p.c_str(), 0770);
                    (void)lchown(p.c_str(), st.st_uid, st.st_gid);
                }
            }
        }
        closedir(d);
    }
}

bool strip_reboot_on_failure(const std::string& R, std::string* error) {
    for (const char* d : {"/system/etc/init", "/system_ext/etc/init", "/product/etc/init",
                          "/vendor/etc/init", "/odm/etc/init"}) {
        if (!strip_reboot_on_failure_dir(R + d, error)) return false;
    }
    // APEX rc files are parsed after the directories above and carry override
    if (DIR* d = opendir((R + "/apex").c_str())) {
        bool ok = true;
        while (ok) {
            dirent* e = readdir(d);
            if (!e) break;
            const std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            ok = strip_reboot_on_failure_dir(R + "/apex/" + n + "/etc", error);
        }
        closedir(d);
        if (!ok) return false;
    }
    return true;
}

// APEX payloads are flattened into /apex/<name> because this sandbox cannot
// loop-mount them, so apexd reports no active APEXes and PackageManager
// never scans the privileged APKs inside them (GooglePermissionController,
// GoogleExtServices, ...). system_server treats those as required packages
// ("There must be exactly one permissions manager"), so expose the APK
// payloads as ordinary system packages.
bool copy_apex_packages(const std::string& R, std::string* error) {
    const std::string apex_root = R + "/apex";
    DIR* d = opendir(apex_root.c_str());
    if (!d) return true;
    std::vector<std::string> apexes;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        struct stat st{};
        if (stat((apex_root + "/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) apexes.push_back(n);
    }
    closedir(d);
    for (const auto& apex : apexes) {
        for (const char* kind : {"priv-app", "app"}) {
            const std::string dir = apex_root + "/" + apex + "/" + kind;
            DIR* kd = opendir(dir.c_str());
            if (!kd) continue;
            std::vector<std::string> pkg_dirs;
            while (dirent* e = readdir(kd)) {
                const std::string n = e->d_name;
                if (n == "." || n == "..") continue;
                struct stat st{};
                if (stat((dir + "/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) pkg_dirs.push_back(n);
            }
            closedir(kd);
            for (const auto& pkg : pkg_dirs) {
                const std::string src_dir = dir + "/" + pkg;
                DIR* ad = opendir(src_dir.c_str());
                if (!ad) continue;
                std::string apk;
                while (dirent* e = readdir(ad)) {
                    const std::string n = e->d_name;
                    if (n.size() > 4 && n.compare(n.size() - 4, 4, ".apk") == 0) { apk = n; break; }
                }
                closedir(ad);
                if (apk.empty()) continue;
                const std::string dst_dir = R + "/system/" + kind + "/" + pkg;
                if (is_directory(dst_dir)) continue;
                if (!mkdirs_or_fail(dst_dir, error)) return false;
                if (!copy_mode(src_dir + "/" + apk, dst_dir + "/" + apk, 0644, error)) return false;
            }
        }
    }
    return true;
}

// Replace `n` bytes at `off` if they match `from`; silent no-op on images
// whose binaries differ (other GSIs), so the caller need not check.
bool patch_at(const std::string& path, size_t off, const unsigned char* from,
              const unsigned char* to, size_t n) {
    const auto f = read_file(path);
    if (!f || f->size() < off + n ||
        f->compare(off, n, reinterpret_cast<const char*>(from), n) != 0)
        return false;
    std::string out = *f;
    out.replace(off, n, reinterpret_cast<const char*>(to), n);
    struct stat st{};
    mode_t mode = 0644;
    if (stat(path.c_str(), &st) == 0) mode = st.st_mode & 0777;
    return write_file_atomic(path, out, mode) && chmod(path.c_str(), mode) == 0;
}

// ColorOS 17 / Android 17 libhidlbase asserts if configureRpcThreadpool() shrinks
// the pool below threads already started. Waydroid's hwc_binder_thread calls
// configureRpcThreadpool(1, true): scan for the unique `mov w0,#1; mov w1,#1`
// sequence followed by a BL instruction and widen w0 to #4.
bool patch_hwcomposer_threadpool(const std::string& path) {
    const auto f = read_file(path);
    if (!f) return false;
    static constexpr unsigned char kPattern[8] = {
        0x20, 0x00, 0x80, 0x52,  // mov w0, #1
        0x21, 0x00, 0x80, 0x52,  // mov w1, #1
    };
    static constexpr unsigned char kMovW0_4[4] = {
        0x80, 0x00, 0x80, 0x52,  // mov w0, #4
    };
    size_t match_off = std::string::npos;
    size_t matches = 0;
    size_t pos = 0;
    while (pos + 12 <= f->size()) {
        const size_t hit = f->find(reinterpret_cast<const char*>(kPattern), pos, sizeof(kPattern));
        if (hit == std::string::npos || hit + 12 > f->size()) break;
        uint32_t next_insn = 0;
        memcpy(&next_insn, f->data() + hit + 8, sizeof(next_insn));
        if ((next_insn & 0xFC000000u) == 0x94000000u) {
            match_off = hit;
            ++matches;
            if (matches > 1) return false;
        }
        pos = hit + 1;
    }
    if (matches != 1) return false;
    std::string out = *f;
    out.replace(match_off, sizeof(kMovW0_4), reinterpret_cast<const char*>(kMovW0_4), sizeof(kMovW0_4));
    struct stat st{};
    mode_t mode = 0644;
    if (stat(path.c_str(), &st) == 0) mode = st.st_mode & 0777;
    return write_file_atomic(path, out, mode) && chmod(path.c_str(), mode) == 0;
}

// Older waydroid hwcomposer builds (e.g. the OneUI 9.5 vendor image) predate
// upstream's null-handle guard (android_hardware_waydroid b5f7e35): at early
// boot SurfaceFlinger passes a layer with a null buffer handle and
// create_android_wl_buffer() dereferences it (SIGSEGV at ldrsw x8,[x21,#8]).
// Return a null buffer instead: patch `ldrsw x8,[x21,#8]` into
// `cbz x21, cave`, where the cave (the 3 NOPs before the `ret` of the
// __arm64 jump-table stub) does `str xzr,[x23]` (sret = nullptr) and branches
// to the function's restore epilogue.
bool patch_hwcomposer_null_handle(const std::string& path) {
    const auto f = read_file(path);
    if (!f) return false;
    static constexpr unsigned char kPattern[8] = {
        0xf5, 0x03, 0x02, 0xaa,  // mov x21, x2   (handle)
        0xf4, 0x03, 0x01, 0xaa,  // mov x20, x1   (metadata)
    };
    static constexpr unsigned char kLdrsw[4] = {0xa8, 0x0a, 0x80, 0xb9};  // ldrsw x8, [x21, #8]
    static constexpr unsigned char kCave[16] = {
        0x1f, 0x20, 0x03, 0xd5, 0x1f, 0x20, 0x03, 0xd5,  // nop
        0x1f, 0x20, 0x03, 0xd5, 0xc0, 0x03, 0x5f, 0xd6,  // nop; ret
    };
    size_t match_off = std::string::npos;
    size_t matches = 0;
    size_t pos = 0;
    while (pos + 24 <= f->size()) {
        const size_t hit = f->find(reinterpret_cast<const char*>(kPattern), pos, sizeof(kPattern));
        if (hit == std::string::npos || hit + 24 > f->size()) break;
        // 0x39404..0x39418: mov; mov; stur x8,[x29,#-8]; bl; movi; ldrsw
        uint32_t movi = 0;
        memcpy(&movi, f->data() + hit + 16, sizeof(movi));
        if (movi == 0x6f00e400u && memcmp(f->data() + hit + 20, kLdrsw, 4) == 0) {
            match_off = hit;
            ++matches;
            if (matches > 1) return false;
        }
        pos = hit + 1;
    }
    if (matches != 1) return false;
    // The cave must be before the function and the epilogue is at pattern+0x158
    // (ldp x20, x19, [sp, #0x80]).
    const size_t cave = f->find(reinterpret_cast<const char*>(kCave), 0, sizeof(kCave));
    if (cave == std::string::npos || cave >= match_off) return false;
    uint32_t epi = 0;
    memcpy(&epi, f->data() + match_off + 0x158, sizeof(epi));
    if (epi != 0xa9484ff4u) return false;
    const size_t ldrsw_off = match_off + 20;
    const int64_t cbz_imm = (static_cast<int64_t>(cave) - static_cast<int64_t>(ldrsw_off)) / 4;
    const int64_t b_imm = (static_cast<int64_t>(match_off + 0x158) - static_cast<int64_t>(cave + 4)) / 4;
    if (cbz_imm < -(1 << 18) || cbz_imm >= (1 << 18) || b_imm < -(1 << 25) || b_imm >= (1 << 25))
        return false;
    const uint32_t cbz = 0xb4000000u | ((static_cast<uint32_t>(cbz_imm) & 0x7ffffu) << 5) | 21u;
    const uint32_t str_xzr = 0xf90002ffu;  // str xzr, [x23]
    const uint32_t b = 0x14000000u | (static_cast<uint32_t>(b_imm) & 0x03ffffffu);
    std::string out = *f;
    memcpy(&out[ldrsw_off], &cbz, 4);
    memcpy(&out[cave], &str_xzr, 4);
    memcpy(&out[cave + 4], &b, 4);
    struct stat st{};
    mode_t mode = 0644;
    if (stat(path.c_str(), &st) == 0) mode = st.st_mode & 0777;
    return write_file_atomic(path, out, mode) && chmod(path.c_str(), mode) == 0;
}

static void set_settings_xml_value(const std::string& path, const std::string& name,
                                   const std::string& value) {
    const auto text = read_file(path);
    if (!text) return;
    std::string out = *text;
    const std::string key = "name=\"" + name + "\"";
    size_t pos = 0;
    bool changed = false;
    while ((pos = out.find(key, pos)) != std::string::npos) {
        const size_t vpos = out.find("value=\"", pos + key.size());
        const size_t tag_end = out.find('>', pos + key.size());
        if (vpos == std::string::npos || (tag_end != std::string::npos && vpos > tag_end)) {
            pos += key.size();
            continue;
        }
        const size_t start = vpos + 7;
        const size_t end = out.find('"', start);
        if (end == std::string::npos) break;
        if (out.compare(start, end - start, value) != 0) {
            out.replace(start, end - start, value);
            changed = true;
        }
        pos = start + value.size();
    }
    if (changed) {
        std::string err;
        (void)write_mode(path, out, 0600, &err);
    }
}

// Keep the guest display awake without touch input:
// - screen_off_timeout (settings_system.xml) defaults to 30 s.
// - SystemUI's keyguard window sets WindowManager.LayoutParams.userActivityTimeout
//   to 10 s ("user_activity_timeout_override" event); PowerManagerService takes
//   min(screenOffTimeout, override) and sleeps ~10 s after boot animation.
// Disabling the keyguard (Settings.Secure lockscreen.disabled=1) removes that
// override.
static void keep_guest_awake(const Layout& l) {
    const std::string user0 = l.data + "/system/users/0/";
    set_settings_xml_value(user0 + "settings_system.xml", "screen_off_timeout", "2147483647");
    set_settings_xml_value(user0 + "settings_secure.xml", "lockscreen.disabled", "1");
    // The keyguard still shows while the device is unprovisioned, and its
    // window keeps the 10 s userActivityTimeout override. Mark provisioning
    // done so the keyguard stays off and no override sleeps the display.
    set_settings_xml_value(user0 + "settings_secure.xml", "user_setup_complete", "1");
    set_settings_xml_value(user0 + "settings_global.xml", "device_provisioned", "1");
    // Rootless healthd reports AC power, so PowerManagerService's mStayOn is
    // true with the stay-awake-while-plugged-in setting (7 = AC|USB|WIRELESS).
    // isBeingKeptAwakeLocked() then blocks both the 10 s keyguard
    // userActivityTimeout override and screen_off_timeout from sleeping the
    // display.
    set_settings_xml_value(user0 + "settings_global.xml", "stay_on_while_plugged_in", "7");
}

static bool read_pb_varint(const std::string& buf, size_t& pos, uint64_t& out) {
    out = 0;
    unsigned shift = 0;
    while (pos < buf.size()) {
        const unsigned char b = (unsigned char)buf[pos++];
        if (shift == 63 && b > 1) return false;
        out |= uint64_t(b & 0x7f) << shift;
        if ((b & 0x80) == 0) return true;
        shift += 7;
        if (shift > 63) return false;
    }
    return false;
}

static void append_pb_varint(std::string& out, uint64_t v) {
    do {
        unsigned char b = (unsigned char)(v & 0x7f);
        v >>= 7;
        if (v != 0) b |= 0x80;
        out.push_back((char)b);
    } while (v != 0);
}

// ColorOS /system_ext/bin/boot_monitor_service reads persist.sys.boot_monitor.mode
// from /data/property/persistent_properties (binary PersistentProperties protobuf:
// repeated message { string name = 1; string value = 2; } = 1). When escalated to
// "opex_incremental_disable", it sets sys.powerctl=reboot,opex_incremental_disable
// and stops all services mid-boot. Idempotently rewrite that entry to "normal",
// leaving the file untouched if absent, already normal, or malformed.
static void reset_coloros_boot_monitor_mode(const Layout& l) {
    const std::string path = l.data + "/property/persistent_properties";
    const auto f = read_file(path);
    if (!f || f->empty()) return;

    static const std::string kKey = "persist.sys.boot_monitor.mode";
    static const std::string kNormalVal = "normal";

    const std::string& data = *f;
    std::string out;
    out.reserve(data.size());
    bool changed = false;
    size_t pos = 0;

    while (pos < data.size()) {
        const size_t rec_start = pos;
        uint64_t tag = 0;
        uint64_t entry_len = 0;
        if (!read_pb_varint(data, pos, tag) || tag != 0x0a) return;
        if (!read_pb_varint(data, pos, entry_len)) return;
        if (entry_len > data.size() - pos) return;
        const size_t entry_start = pos;
        const size_t entry_end = entry_start + (size_t)entry_len;
        pos = entry_end;

        size_t ipos = entry_start;
        bool inner_ok = true;
        bool has_name = false;
        bool has_value = false;
        std::string name;
        std::string value;

        while (ipos < entry_end) {
            uint64_t itag = 0;
            uint64_t flen = 0;
            if (!read_pb_varint(data, ipos, itag)) {
                inner_ok = false;
                break;
            }
            if (itag == 0x0a || itag == 0x12) {
                if (!read_pb_varint(data, ipos, flen) || flen > entry_end - ipos) {
                    inner_ok = false;
                    break;
                }
                const std::string slice = data.substr(ipos, (size_t)flen);
                ipos += (size_t)flen;
                if (itag == 0x0a) {
                    has_name = true;
                    name = slice;
                } else {
                    has_value = true;
                    value = slice;
                }
            } else {
                inner_ok = false;
                break;
            }
        }

        if (inner_ok && has_name && name == kKey && has_value && value != kNormalVal) {
            std::string inner;
            inner.push_back((char)0x0a);
            append_pb_varint(inner, kKey.size());
            inner.append(kKey);
            inner.push_back((char)0x12);
            append_pb_varint(inner, kNormalVal.size());
            inner.append(kNormalVal);

            out.push_back((char)0x0a);
            append_pb_varint(out, inner.size());
            out.append(inner);
            changed = true;
        } else {
            out.append(data, rec_start, entry_end - rec_start);
        }
    }

    if (changed) {
        std::string err;
        (void)write_mode(path, out, 0600, &err);
    }
    // Boot monitor's ladder state lives under /metadata/boot_monitor; leaving
    // clear_next_boot / repair_exhausted around can re-arm escalation on the
    // next boot even after the mode is normalized.
    for (const char* f : {"/metadata/boot_monitor/clear_next_boot",
                          "/metadata/boot_monitor/repair_exhausted"})
        (void)unlink((l.rootfs + f).c_str());
}

// Samsung's libeffectsconfig reads audio_effects_sec.xml, which GSIs leave on
// the stock vendor partition. Without it audioserver starts normally and then
// aborts ("Failed to load XML effect configuration") on the first sound played.
bool provide_samsung_audio_effects_config(const std::string& R, std::string* error) {
    const auto lib = read_file(R + "/system/lib64/libeffectsconfig.so");
    if (!lib || lib->find("audio_effects_sec.xml") == std::string::npos) return true;
    for (const char* dir : {"/odm/etc", "/vendor/etc", "/system/etc"})
        if (is_regular_file(R + dir + "/audio_effects_sec.xml")) return true;
    for (const char* dir : {"/vendor/etc", "/system/etc"}) {
        const auto text = read_file(R + dir + "/audio_effects.xml");
        if (text) return write_mode(R + "/vendor/etc/audio_effects_sec.xml", *text, 0644, error);
    }
    return true;
}

// audio_effects.xml may name effect libraries the vendor image does not ship
// (AOSP's sample some_fx_sw / some_fx_hw). AudioPolicyEffects aborts the whole
// audioserver ("Failed to load XML effect configuration") when a library in
// the config cannot be loaded, so the guest plays no sound at all.
bool sanitize_audio_effects_config(const std::string& R, std::string* error) {
    static const char* const kFiles[] = {"/vendor/etc/audio_effects.xml",
                                         "/vendor/etc/audio_effects_sec.xml",
                                         "/system/etc/audio_effects.xml",
                                         "/odm/etc/audio_effects.xml",
                                         "/product/etc/audio_effects.xml",
                                         "/system_ext/etc/audio_effects.xml"};
    static const char* const kLibDirs[] = {"vendor/lib64/soundfx", "system/lib64/soundfx",
                                           "odm/lib64/soundfx", "product/lib64/soundfx",
                                           "system_ext/lib64/soundfx", "vendor/lib/soundfx",
                                           "system/lib/soundfx", "odm/lib/soundfx"};
    for (const char* rel : kFiles) {
        const std::string path = R + rel;
        const auto text = read_file(path);
        if (!text || text->find("<library") == std::string::npos) continue;
        std::string out;
        bool changed = false;
        for (const auto& line : split_lines(*text)) {
            if (line.find("<library") != std::string::npos) {
                const size_t p = line.find("path=\"");
                const size_t e = p == std::string::npos ? std::string::npos : line.find('"', p + 6);
                if (p != std::string::npos && e != std::string::npos) {
                    const std::string lib = line.substr(p + 6, e - p - 6);
                    bool found = false;
                    for (const char* d : kLibDirs)
                        if (is_regular_file(R + "/" + d + "/" + lib)) { found = true; break; }
                    if (!found) { changed = true; continue; }
                }
            }
            out += line + "\n";
        }
        if (changed && !write_mode(path, out, 0644, error)) return false;
    }
    return true;
}

// Drops <feature name="..."/> lines from the guest's permission XMLs. A
// feature the guest cannot back makes A17's BluetoothComponent fatal in
// system_server ("Conflicting system configuration detected") unless a
// matching service exists, so removing the feature is the supported way to
// declare the device without it.
bool remove_system_features(const std::string& R, const std::vector<std::string>& features,
                            std::string* error) {
    if (features.empty()) return true;
    static const char* const kDirs[] = {"/system/etc/permissions", "/product/etc/permissions",
                                        "/system_ext/etc/permissions", "/vendor/etc/permissions",
                                        "/odm/etc/permissions"};
    for (const char* dir_rel : kDirs) {
        DIR* d = opendir((R + dir_rel).c_str());
        if (!d) continue;
        std::vector<std::string> names;
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".xml") == 0) names.push_back(n);
        }
        closedir(d);
        for (const auto& n : names) {
            const std::string path = R + dir_rel + "/" + n;
            const auto text = read_file(path);
            if (!text) continue;
            std::string out;
            bool changed = false;
            for (const auto& line : split_lines(*text)) {
                bool drop = false;
                for (const auto& f : features) {
                    if (!f.empty() && line.find("<feature") != std::string::npos &&
                        line.find(f) != std::string::npos) {
                        drop = true;
                        break;
                    }
                }
                if (drop) {
                    changed = true;
                    continue;
                }
                out += line + "\n";
            }
            if (changed && !write_mode(path, out, 0644, error)) return false;
        }
    }
    return true;
}

bool prepare_rootfs(const Layout& l, const PrepOptions& o, std::string* error) {
    const std::string& R = l.rootfs;

    if (!flatten_apex_files(R, l.store + "/owners", error)) return false;
    if (is_regular_file(l.instance + "/debug/linkerconfig")) {
        if (!generate_linkerconfig(R, error)) return false;
    }

    // Flattened APEXes, where /apex/<name> is expected
    if (DIR* d = opendir((R + "/system/apex").c_str())) {
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            struct stat st{};
            const std::string link = R + "/apex/" + n;
            if (lstat(link.c_str(), &st) != 0 && symlink(("/system/apex/" + n).c_str(), link.c_str()) != 0) {
                closedir(d);
                return fail_errno(error, "symlink " + link);
            }
        }
        closedir(d);
    }

    // APEX APKs are now scanned directly from /apex/<name>/{priv-app,app} via vine_apex_service.
    (void)copy_apex_packages;

    if (!strip_reboot_on_failure(R, error)) return false;

    if (!remove_if_exists(l.binderfs, error)) return false;
    const std::string battery_dir = l.work + "/battery";
    for (const auto& dir : {l.binderfs, l.data, l.run, l.logs, battery_dir, l.instance + "/shared"}) {
        if (!mkdirs_or_fail(dir, error)) return false;
    }
    if (!ensure_extra_bind(l, battery_dir + ":/sys/class/power_supply", error)) return false;
    if (!mkdirs_or_fail(R + "/system/etc/selinux/perms_shadow", error)) return false;
    precreate_app_data_subdirs(l.data);

    // The previous boot's runtime state: the guest's /dev, tawcroot's
    // per-session store files (the ownership table stays), the boot signal
    for (const char* n : {"null", "zero", "random", "urandom", "kmsg"}) {
        const std::string p = R + "/dev/" + n;
        if (is_regular_file(p)) unlink(p.c_str());
    }
    for (const char* n : {"__properties__", "cgroup_info", ".booting", "socket", "pts", "input"}) {
        if (!remove_if_exists(R + "/dev/" + n, error)) return false;
    }
    for (const char* n : {"mounts", "mounts.event", "mnt", "cgroup", "cgroup.registry", "uts", "ids"}) {
        if (!remove_if_exists(l.store + "/" + n, error)) return false;
    }
    unlink((l.run + "/boot_completed").c_str());
    // Coherent User #0 credential invariant: if locksettings.db exists from an
    // earlier boot without matching /data/system_de/0/spblob/, LockSettingsService
    // fails to unwrap the synthetic password and leaves User #0 RUNNING_LOCKED
    // (hiding the launcher and crash-looping FallbackHome). Reset locksettings
    // and keystore2 together so Android regenerates a matching unsecured key set.
    const std::string lockdb = l.data + "/system/locksettings.db";
    const std::string spblob = l.data + "/system_de/0/spblob";
    if (is_regular_file(lockdb) && !is_directory(spblob)) {
        for (const char* f : {"/system/locksettings.db",
                              "/system/locksettings.db-journal",
                              "/system/locksettings.db-wal",
                              "/system/locksettings.db-shm",
                              "/misc/keystore/persistent.sqlite",
                              "/misc/keystore/persistent.sqlite-wal",
                              "/misc/keystore/persistent.sqlite-shm",
                              "/misc/keystore/persistent.sqlite-journal"}) {
            unlink((l.data + f).c_str());
        }
    }
    if (const auto prev = read_file(R + "/dev/kmsg"); prev && !prev->empty())
        (void)write_file(l.logs + "/last_kmsg.log", *prev);
    if (!write_file(R + "/dev/kmsg", "")) return fail(error, "could not create /dev/kmsg");

    // A host without AArch32 can't run the ROM's 32-bit ABIs: present it
    // as 64-bit only, like the host
    const std::string hal_service = o.lib_dir + "/libvine_hal_service.so";
    // Only for images whose audio HAL service is 32-bit (64_32 builds;
    // waydroid_arm64_only ships a 64-bit one)
    const bool modern_vendor = is_regular_file(R + "/vendor/lib64/hw/android.hardware.audio@7.1-impl.so");
    const bool own_audio_hal = is_regular_file(hal_service) &&
                               (modern_vendor || (!o.host_has_32bit &&
                                is_elf32(R + "/vendor/bin/hw/android.hardware.audio.service")));
    if (own_audio_hal && !copy_mode(hal_service, R + "/vendor/bin/hw/vine_hal_service", 0755, error))
        return false;
    if (modern_vendor) {
        // ColorOS/Android 17 init parses every file in init dirs; moving the rc
        // aside as *.disabled is not enough. Remove it so the generated
        // vine_hal_service definition owns the vendor.audio-hal service slot.
        const std::string audio_rc = R + "/vendor/etc/init/android.hardware.audio.service.rc";
        if (unlink(audio_rc.c_str()) != 0 && errno != ENOENT)
            return fail_errno(error, "remove " + audio_rc);
    }
    if (!o.host_has_32bit) {
        for (const char* f : {"/system/build.prop", "/vendor/build.prop", "/vendor/odm/etc/build.prop"}) {
            const auto text = read_file(R + f);
            if (!text) continue;
            const std::string edited = props_64bit_only(*text);
            if (edited != *text && !write_mode(R + f, edited, 0644, error)) return false;
        }
        const std::string z = R + "/system/etc/init/hw";
        if (!is_regular_file(z + "/init.zygote64.rc")) {
            const auto z6432 = read_file(z + "/init.zygote64_32.rc");
            if (!z6432) return fail(error, "the image has neither init.zygote64.rc nor init.zygote64_32.rc");
            if (!write_mode(z + "/init.zygote64.rc", zygote64_rc(*z6432), 0644, error)) return false;
        }
        if (!drop_32bit_services(R, own_audio_hal ? "android.hardware.audio.service" : "", error)) return false;
    }
    if (!provide_samsung_audio_effects_config(R, error)) return false;
    if (!sanitize_audio_effects_config(R, error)) return false;
    // Android 17's ZygoteInit.forkSystemServer asks hasSecondZygote(--abi-list),
    // which compares the argument to ro.product.cpu.abilist. Without an
    // --abi-list argument the comparison gets null, returns true, and
    // system_server spins forever connecting to /dev/socket/zygote_secondary
    // (ENOENT) on a 64-bit-only image that never starts that zygote (Samsung
    // OneUI 9.5 loops ~50k connects/s and never boots). Pass the abilist on
    // the primary zygote command line whenever no secondary zygote exists.
    {
        std::string abilist = "arm64-v8a";
        if (const auto sb = read_file(R + "/system/build.prop")) {
            for (const auto& line : split_lines(*sb))
                if (line.rfind("ro.product.cpu.abilist=", 0) == 0)
                    abilist = line.substr(std::string("ro.product.cpu.abilist=").size());
        }
        bool has_secondary = false;
        for (const char* f : {"/system/build.prop", "/vendor/build.prop",
                              "/vendor/odm/etc/build.prop", "/odm/etc/build.prop"}) {
            const auto t = read_file(R + f);
            if (t && t->find("ro.zygote=zygote64_32") != std::string::npos) {
                has_secondary = true;
                break;
            }
        }
        const std::string zrc = R + "/system/etc/init/hw/init.zygote64.rc";
        if (!has_secondary && is_regular_file(zrc)) {
            if (const auto rc = read_file(zrc)) {
                std::string out;
                bool changed = false;
                for (const auto& line : split_lines(*rc)) {
                    if (line.rfind("service zygote ", 0) == 0) {
                        std::string fixed = line;
                        const size_t p = fixed.find("--abi-list=");
                        if (p == std::string::npos) {
                            fixed += " --abi-list=" + abilist;
                        } else {
                            // The image may hard-code the pre-rewrite 32+64 abilist;
                            // it must equal ro.product.cpu.abilist after props_64bit_only.
                            const size_t v = p + 11;
                            const size_t e = fixed.find(' ', v);
                            fixed = fixed.substr(0, v) + abilist +
                                    (e == std::string::npos ? "" : fixed.substr(e));
                        }
                        if (fixed != line) changed = true;
                        out += fixed + "\n";
                    } else {
                        out += line + "\n";
                    }
                }
                if (changed && !write_mode(zrc, out, 0644, error)) return false;
            }
        }
    }
    // waydroid_arm64_only declares the omx HAL but has no service for it:
    // mediaserver then waits for IOmx forever, and with it everything that
    // lists codecs (MediaProvider never comes up, ringtones hang Settings)
    if (!is_regular_file(R + "/vendor/bin/hw/android.hardware.media.omx@1.0-service") &&
        !drop_vendor_hals(R, {"android.hardware.media.omx"}, error))
        return false;
    if (!copy_mode(o.lib_dir + "/libvine_lmkd.so", R + "/system/bin/vine_lmkd", 0755, error)) return false;
    if (is_regular_file(o.lib_dir + "/libvine_host_bridge.so") &&
        !copy_mode(o.lib_dir + "/libvine_host_bridge.so", R + "/system/bin/vine_host_bridge", 0755, error))
        return false;
    // netd drives iptables through /system/bin/iptables-restore and
    // /system/bin/ip6tables-restore, which are symlinks to the guest's
    // multi-call /system/bin/iptables binary, and refuses to start when they
    // fail. Real netfilter rules are impossible under tawcroot's fake
    // capabilities for any ROM, so install the shim everywhere; keep the
    // original once alongside for debugging, and leave the symlinks intact.
    {
        const std::string iptables_src = o.lib_dir + "/libvine_iptables.so";
        if (is_regular_file(iptables_src)) {
            const std::string iptables = R + "/system/bin/iptables";
            const std::string iptables_orig = iptables + ".vine-orig";
            if (!path_exists(iptables_orig) && path_exists(iptables) &&
                rename(iptables.c_str(), iptables_orig.c_str()) != 0)
                return fail_errno(error, "back up " + iptables);
            if (!copy_mode(iptables_src, iptables, 0755, error)) return false;
        }
    }
    // OEM vold links libcryptfs_hw.so, which in NothingOS pulls a QTI vendor
    // HAL absent from Waydroid's generic vendor; vold imports no symbols from
    // it and rootless storage uses the FUSE shim, so replace it with a stub.
    const std::string cryptfs_hw = R + "/system_ext/lib64/libcryptfs_hw.so";
    const std::string cryptfs_stub = o.lib_dir + "/libcryptfs_hw.so";
    if (!mkdirs_or_fail(R + "/system/lib64", error)) return false;
    if (is_regular_file(cryptfs_hw) &&
        !copy_mode(cryptfs_stub, cryptfs_hw, 0644, error))
        return false;
    // Also expose it on the default /system/lib64 search path: with a
    // half-initialised /linkerconfig the guest linker can miss /system_ext.
    if (is_regular_file(cryptfs_stub) &&
        !copy_mode(cryptfs_stub, R + "/system/lib64/libcryptfs_hw.so", 0644, error))
        return false;
    // vold mounts emulated storage only through FUSE: the shim fakes that
    // part over the binds vine-rootless.rc makes
    const std::string vold_rc = R + "/system/etc/init/vold.rc";
    if (const auto text = read_file(vold_rc)) {
        if (!mkdirs_or_fail(R + "/system/lib64", error) ||
            !copy_mode(o.lib_dir + "/libvine_vold_shim.so", R + "/system/lib64/libvine_vold_shim.so", 0644, error) ||
            (text->find("libvine_vold_shim") == std::string::npos &&
             !write_mode(vold_rc, with_service_option(*text, "vold", "setenv LD_PRELOAD /system/lib64/libvine_vold_shim.so"), 0644, error)))
            return false;
    }
    // The padded gralloc takes gralloc.default's place (the hwcomposer and
    // Mesa tell gralloc kinds apart by ro.hardware.gralloc) and loads it
    // under another name
    const std::string hw = R + "/vendor/lib64/hw";
    if (is_regular_file(hw + "/gralloc.default.so") && !is_regular_file(hw + "/gralloc.default_real.so") &&
        rename((hw + "/gralloc.default.so").c_str(), (hw + "/gralloc.default_real.so").c_str()) != 0)
        return fail_errno(error, "rename gralloc.default.so");
    if (is_regular_file(hw + "/gralloc.default_real.so") &&
        !copy_mode(o.lib_dir + "/libvine_gralloc.so", hw + "/gralloc.default.so", 0644, error))
        return false;
    // Waydroid's vendor HWC 2.4 service is incompatible with the HWC1 module
    // used on ColorOS 17; keep it disabled if present in the vendor image.
    const std::string composer24_rc = R + "/vendor/etc/init/android.hardware.graphics.composer@2.4-service.rc";
    if (const auto text = read_file(composer24_rc)) {
        if (!service_has_option(*text, "vendor.hwcomposer-2-4", "disabled")) {
            const std::string edited = with_service_option(*text, "vendor.hwcomposer-2-4", "disabled");
            if (edited != *text && !write_mode(composer24_rc, edited, 0644, error))
                return false;
        }
    }
    // Avoid libhidlbase threadpool shrink assert race inside hwc_binder_thread.
    // A patch that does not match (or does not apply) must not be silent.
    if (const auto f = read_file(hw + "/hwcomposer.waydroid.so")) {
        if (f->find("\x20\x00\x80\x52\x21\x00\x80\x52", 0) != std::string::npos &&
            !patch_hwcomposer_threadpool(hw + "/hwcomposer.waydroid.so"))
            fprintf(stderr, "prep: hwcomposer threadpool patch did not apply\n");
        if (!patch_hwcomposer_null_handle(hw + "/hwcomposer.waydroid.so"))
            fprintf(stderr, "prep: hwcomposer null-handle patch not applicable\n");
    }
    if (!drop_keychords(R, error)) return false;
    if (modern_vendor && !restore_modern_gralloc_mappers(R, error))
        return false;
    if (modern_vendor) {
        const std::string mapper4_src = o.lib_dir + "/libvine_mapper4.so";
        if (is_regular_file(mapper4_src)) {
            if (!copy_mode(mapper4_src, hw + "/android.hardware.graphics.mapper@4.0-impl.so", 0644, error))
                return false;
            // Disable minigbm mapper4 impls so HIDL passthrough picks our shim cleanly.
            if (DIR* d = opendir(hw.c_str())) {
                std::vector<std::string> disable_list;
                while (dirent* e = readdir(d)) {
                    const std::string n = e->d_name;
                    const std::string prefix = "android.hardware.graphics.mapper@4.0-impl.minigbm";
                    const std::string suffix = ".so";
                    if (n.size() >= prefix.size() + suffix.size() &&
                        n.compare(0, prefix.size(), prefix) == 0 &&
                        n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0) {
                        disable_list.push_back(n);
                    }
                }
                closedir(d);
                for (const auto& n : disable_list) {
                    const std::string src = hw + "/" + n;
                    const std::string dst = src + ".disabled";
                    if (rename(src.c_str(), dst.c_str()) != 0 && errno != ENOENT)
                        return fail_errno(error, "disable " + src);
                }
            }
        }
        const std::string alloc_src = o.lib_dir + "/libvine_allocator_hal.so";
        if (is_regular_file(alloc_src)) {
            const std::string bin_hw = R + "/vendor/bin/hw";
            const std::string init_dir = R + "/vendor/etc/init";
            const std::string vintf_dir = R + "/vendor/etc/vintf/manifest";
            if (!mkdirs_or_fail(bin_hw, error) ||
                !copy_mode(alloc_src, bin_hw + "/vendor.vine.graphics.allocator-service", 0755, error))
                return false;
            // Disable conflicting minigbm allocator@4.0 services/rc files so our
            // AIDL IAllocator/default owns buffer allocation cleanly.
            for (const std::string& dir : {bin_hw, init_dir}) {
                if (DIR* d = opendir(dir.c_str())) {
                    std::vector<std::string> disable_list;
                    while (dirent* e = readdir(d)) {
                        const std::string n = e->d_name;
                        if (n.find("allocator@4.0") != std::string::npos &&
                            n.find("minigbm") != std::string::npos &&
                            (n.size() < 9 || n.compare(n.size() - 9, 9, ".disabled") != 0)) {
                            disable_list.push_back(n);
                        }
                    }
                    closedir(d);
                    for (const auto& n : disable_list) {
                        const std::string src = dir + "/" + n;
                        const std::string dst = src + ".disabled";
                        if (rename(src.c_str(), dst.c_str()) != 0 && errno != ENOENT)
                            return fail_errno(error, "disable " + src);
                    }
                }
            }
            if (!mkdirs_or_fail(init_dir, error) ||
                !write_mode(init_dir + "/vendor.vine.graphics.allocator-service.rc",
                            "service vendor.vine.graphics.allocator-service "
                            "/vendor/bin/hw/vendor.vine.graphics.allocator-service\n"
                            "    class hal animation\n"
                            "    user system\n"
                            "    group graphics drmrpc\n"
                            "    capabilities SYS_NICE\n"
                            "    onrestart restart surfaceflinger\n"
                            "    task_profiles ServiceCapacityLow\n",
                            0644, error))
                return false;
            if (!mkdirs_or_fail(vintf_dir, error) ||
                !write_mode(vintf_dir + "/anyemu_allocator.xml",
                            "<manifest version=\"1.0\" type=\"device\">\n"
                            "    <hal format=\"aidl\">\n"
                            "        <name>android.hardware.graphics.allocator</name>\n"
                            "        <version>2</version>\n"
                            "        <interface>\n"
                            "            <name>IAllocator</name>\n"
                            "            <instance>default</instance>\n"
                            "        </interface>\n"
                            "    </hal>\n"
                            "</manifest>\n",
                            0644, error))
                return false;
            // Nothing serves the HIDL allocators any more; still declared,
            // SurfaceFlinger's Gralloc4Allocator waits for them forever.
            const std::string manifest = R + "/vendor/etc/vintf/manifest.xml";
            if (const auto xml = read_file(manifest)) {
                const std::string edited = drop_manifest_hal_fqnames(
                    *xml, "android.hardware.graphics.allocator", {"@3.0::", "@4.0::"});
                if (edited != *xml && !write_mode(manifest, edited, 0644, error)) return false;
            }
        }
        // Guest AIDL android.hardware.camera.provider.ICameraProvider/internal/0
        // backed by the host Camera2 bridge (libvine_camera.so) over vine_bridge
        // at /run/user/1000/vine_camera.sock. Only installed when both the guest
        // provider binary and host bridge binary are present.
        //
        // Incomplete: characteristics are empty and open() has no session yet,
        // and the sensors HAL below never writes its event FMQ. Installing them
        // would replace working stubs, so both need <instance>/debug/experimental_hals.
        const bool experimental_hals = is_regular_file(l.instance + "/debug/experimental_hals");
        const std::string cam_src = o.lib_dir + "/libvine_camera_provider.so";
        const std::string cam_host_src = o.lib_dir + "/libvine_camera.so";
        if (experimental_hals && is_regular_file(cam_src) && is_regular_file(cam_host_src)) {
            const std::string bin_hw = R + "/vendor/bin/hw";
            const std::string init_dir = R + "/vendor/etc/init";
            const std::string vintf_dir = R + "/vendor/etc/vintf/manifest";
            if (!mkdirs_or_fail(bin_hw, error) ||
                !copy_mode(cam_src, bin_hw + "/vendor.vine.camera.provider-service", 0755, error))
                return false;
            if (!mkdirs_or_fail(init_dir, error) ||
                !write_mode(init_dir + "/vendor.vine.camera.provider-service.rc",
                            "service vendor.vine.camera.provider-service "
                            "/vendor/bin/hw/vendor.vine.camera.provider-service\n"
                            "    class hal\n"
                            "    user cameraserver\n"
                            "    group audio camera input drmrpc\n"
                            "    setenv VINE_CAMERA_SOCK /run/user/1000/vine_camera.sock\n"
                            "    task_profiles CameraServiceCapacity MaxPerformance\n",
                            0644, error))
                return false;
            if (!mkdirs_or_fail(vintf_dir, error) ||
                !write_mode(vintf_dir + "/anyemu_camera.xml",
                            "<manifest version=\"1.0\" type=\"device\">\n"
                            "    <hal format=\"aidl\">\n"
                            "        <name>android.hardware.camera.provider</name>\n"
                            "        <version>1</version>\n"
                            "        <interface>\n"
                            "            <name>ICameraProvider</name>\n"
                            "            <instance>internal/0</instance>\n"
                            "        </interface>\n"
                            "    </hal>\n"
                            "</manifest>\n",
                            0644, error))
                return false;
        }
        // Guest AIDL android.hardware.sensors.ISensors/default backed by host
        // /run/user/1000/sensors.json. Optional: only installed when
        // libvine_sensors_hal.so is present in lib_dir.
        const std::string sensors_src = o.lib_dir + "/libvine_sensors_hal.so";
        if (experimental_hals && is_regular_file(sensors_src)) {
            const std::string bin_hw = R + "/vendor/bin/hw";
            const std::string init_dir = R + "/vendor/etc/init";
            const std::string vintf_dir = R + "/vendor/etc/vintf/manifest";
            if (!mkdirs_or_fail(bin_hw, error) ||
                !copy_mode(sensors_src, bin_hw + "/vendor.vine.sensors-service", 0755, error))
                return false;
            if (!mkdirs_or_fail(init_dir, error) ||
                !write_mode(init_dir + "/vendor.vine.sensors-service.rc",
                            "service vendor.vine.sensors-service "
                            "/vendor/bin/hw/vendor.vine.sensors-service\n"
                            "    class hal\n"
                            "    user system\n"
                            "    group system input\n"
                            "    setenv VINE_SENSORS_JSON /run/user/1000/sensors.json\n",
                            0644, error))
                return false;
            if (!mkdirs_or_fail(vintf_dir, error) ||
                !write_mode(vintf_dir + "/anyemu_sensors.xml",
                            "<manifest version=\"1.0\" type=\"device\">\n"
                            "    <hal format=\"aidl\">\n"
                            "        <name>android.hardware.sensors</name>\n"
                            "        <version>2</version>\n"
                            "        <interface>\n"
                            "            <name>ISensors</name>\n"
                            "            <instance>default</instance>\n"
                            "        </interface>\n"
                            "    </hal>\n"
                            "</manifest>\n",
                            0644, error))
                return false;
        }
    }
    // Android <=15 images keep product content under system/product; Android
    // 16 GSIs (NothingOS 16) have a real /product directory and a
    // system/product -> /product symlink, which cannot be followed on the
    // host extraction path. Pick the real directory when present.
    struct stat product_st;
    const std::string product_dir =
        (lstat((R + "/product").c_str(), &product_st) == 0 && S_ISDIR(product_st.st_mode))
            ? R + "/product"
            : R + "/system/product";
    const std::string product_init = product_dir + "/etc/init";
    std::string wprop = waydroid_prop(o.dpi, o.gpu);
    std::string rc = rootless_rc(own_audio_hal, o.gpu, o.ram_mb, modern_vendor);
    // Opt-in SystemUI status-bar padding RRO (com.anymeu.overlay.sbpad).
    // Pre-installed under product/overlay/ (rather than pm install into
    // /data/app/) so Android 10+ scans it as a product system overlay instead
    // of failing with INSTALL_FAILED_INTERNAL_ERROR: Scanning Failed.: Overlay...
    // ROMs whose com.android.systemui lacks the overridden dimens ignore it.
    {
        const std::string overlay_dir = product_dir + "/overlay/SystemUIStatusBarPad";
        const std::string overlay_dst = overlay_dir + "/SystemUIStatusBarPad.apk";
        if (is_regular_file(l.instance + "/debug/systemui_pad")) {
            std::vector<std::string> candidates = {
                l.instance + "/debug/SystemUIStatusBarPad.apk",
                o.lib_dir + "/libvine_systemui_pad.so",
            };
            if (!o.rom_profiles_path.empty()) {
                const size_t slash = o.rom_profiles_path.find_last_of('/');
                if (slash != std::string::npos) {
                    const std::string base = o.rom_profiles_path.substr(0, slash);
                    candidates.push_back(base + "/overlays/systemui-statusbar-pad/SystemUIStatusBarPad.apk");
                    candidates.push_back(base + "/SystemUIStatusBarPad.apk");
                }
            }
            std::string overlay_src;
            for (const auto& c : candidates) {
                if (is_regular_file(c)) { overlay_src = c; break; }
            }
            if (!overlay_src.empty()) {
                struct stat src_st{}, dst_st{};
                const bool same_size =
                    stat(overlay_src.c_str(), &src_st) == 0 &&
                    stat(overlay_dst.c_str(), &dst_st) == 0 &&
                    src_st.st_size == dst_st.st_size;
                if (!same_size) {
                    if (!mkdirs_or_fail(overlay_dir, error)) return false;
                    if (!copy_mode(overlay_src, overlay_dst, 0644, error)) return false;
                }
                rc += "\n"
                      "# Opt-in SystemUI status-bar padding RRO (<instance>/debug/systemui_pad).\n"
                      "service vine_systemui_pad /system/bin/sh -c \"/system/bin/cmd overlay enable --user 0 com.anymeu.overlay.sbpad\"\n"
                      "    user root\n"
                      "    group root\n"
                      "    oneshot\n"
                      "    disabled\n"
                      "\n"
                      "on property:sys.boot_completed=1\n"
                      "    start vine_systemui_pad\n";
            } else {
                fprintf(stderr, "prep: systemui_pad marker present but SystemUIStatusBarPad.apk not found\n");
            }
        } else {
            unlink(overlay_dst.c_str());
            rmdir(overlay_dir.c_str());
        }
    }
    {
        std::string build_prop;
        for (const char* f : {"/system/build.prop", "/vendor/build.prop", "/vendor/odm/etc/build.prop"}) {
            if (auto t = read_file(R + f)) build_prop += *t;
        }
        const RomProfile profile = load_rom_profile(o.rom_profiles_path, build_prop,
                                                    l.instance + "/debug/rom-profile.json");
        append_disabled_services(&rc, profile.init_disable_services);
        if (!remove_system_features(R, profile.remove_features, error)) return false;
        if (!mkdirs_or_fail(product_init, error) || !write_mode(product_init + "/vine-rootless.rc", rc, 0644, error)) return false;
        auto starts_with_c = [](const std::string& s, const char* prefix) {
            const size_t n = std::strlen(prefix);
            return s.size() >= n && s.compare(0, n, prefix) == 0;
        };
        auto is_valid_user_prop = [&](const std::string& k, const std::string& v) {
            if (k.empty()) return false;
            for (unsigned char c : k) {
                if (c <= 0x20 || c == 0x7F || c == '=') return false;
            }
            for (unsigned char c : v) {
                if (c == '\r' || c == '\n' || c == '\0') return false;
            }
            if (starts_with_c(k, "vine.") || starts_with_c(k, "gsm.") || starts_with_c(k, "persist.vine.")) {
                return false;
            }
            if (starts_with_c(k, "ro.")) return k.size() > 3;
            if (starts_with_c(k, "persist.")) return k.size() > 8;
            if (starts_with_c(k, "dalvik.vm.")) return k.size() > 10;
            return false;
        };
        auto set_prop_line = [](std::string* dst, const std::string& k, const std::string& v) {
            const std::string needle = k + "=";
            std::string out;
            out.reserve(dst->size() + k.size() + v.size() + 2);
            bool replaced = false;
            size_t pos = 0;
            while (pos < dst->size()) {
                const size_t nl = dst->find('\n', pos);
                const std::string line = dst->substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
                if (line.size() >= needle.size() && line.compare(0, needle.size(), needle) == 0) {
                    if (!replaced) {
                        out += needle + v + "\n";
                        replaced = true;
                    }
                } else if (!line.empty()) {
                    out += line + "\n";
                }
                if (nl == std::string::npos) break;
                pos = nl + 1;
            }
            if (!replaced) out += needle + v + "\n";
            *dst = std::move(out);
        };
        auto parse_flat_json_object = [](const std::string& text) -> std::vector<std::pair<std::string, std::string>> {
            std::vector<std::pair<std::string, std::string>> entries;
            size_t i = 0;
            auto skip_ws = [&]() {
                while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) ++i;
            };
            auto parse_str = [&](std::string* out) -> bool {
                if (i >= text.size() || text[i] != '"') return false;
                ++i;
                out->clear();
                while (i < text.size()) {
                    char c = text[i++];
                    if (c == '"') return true;
                    if (c == '\\') {
                        if (i >= text.size()) return false;
                        char e = text[i++];
                        switch (e) {
                            case '"': case '\\': case '/': out->push_back(e); break;
                            case 'b': out->push_back('\b'); break;
                            case 'f': out->push_back('\f'); break;
                            case 'n': out->push_back('\n'); break;
                            case 'r': out->push_back('\r'); break;
                            case 't': out->push_back('\t'); break;
                            case 'u': {
                                if (i + 4 > text.size()) return false;
                                uint32_t cp = 0;
                                for (int k = 0; k < 4; ++k) {
                                    char h = text[i++];
                                    cp <<= 4;
                                    if (h >= '0' && h <= '9') cp |= uint32_t(h - '0');
                                    else if (h >= 'a' && h <= 'f') cp |= uint32_t(h - 'a' + 10);
                                    else if (h >= 'A' && h <= 'F') cp |= uint32_t(h - 'A' + 10);
                                    else return false;
                                }
                                if (cp < 0x80) {
                                    out->push_back(char(cp));
                                } else if (cp < 0x800) {
                                    out->push_back(char(0xC0 | (cp >> 6)));
                                    out->push_back(char(0x80 | (cp & 0x3F)));
                                } else {
                                    out->push_back(char(0xE0 | (cp >> 12)));
                                    out->push_back(char(0x80 | ((cp >> 6) & 0x3F)));
                                    out->push_back(char(0x80 | (cp & 0x3F)));
                                }
                                break;
                            }
                            default: return false;
                        }
                    } else {
                        out->push_back(c);
                    }
                }
                return false;
            };
            skip_ws();
            if (i >= text.size() || text[i] != '{') return entries;
            ++i;
            skip_ws();
            if (i < text.size() && text[i] == '}') return entries;
            while (i < text.size()) {
                std::string k, v;
                skip_ws();
                if (!parse_str(&k)) return {};
                skip_ws();
                if (i >= text.size() || text[i] != ':') return {};
                ++i;
                skip_ws();
                if (!parse_str(&v)) return {};
                entries.emplace_back(std::move(k), std::move(v));
                skip_ws();
                if (i >= text.size()) return {};
                if (text[i] == '}') return entries;
                if (text[i] != ',') return {};
                ++i;
            }
            return {};
        };
        auto json_escape = [](const std::string& s) {
            std::string out;
            out.reserve(s.size() + 2);
            for (unsigned char c : s) {
                switch (c) {
                    case '"': out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\b': out += "\\b"; break;
                    case '\f': out += "\\f"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (c < 0x20) {
                            char buf[8];
                            std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                            out += buf;
                        } else {
                            out.push_back(char(c));
                        }
                }
            }
            return out;
        };
        std::vector<std::pair<std::string, std::string>> profile_props_kv;
        for (const auto& prop : profile.init_props) {
            if (prop.empty()) continue;
            const size_t eq = prop.find('=');
            if (eq != std::string::npos && eq > 0) {
                const std::string k = prop.substr(0, eq);
                const std::string v = prop.substr(eq + 1);
                profile_props_kv.emplace_back(k, v);
                set_prop_line(&wprop, k, v);
            } else {
                wprop += prop + "\n";
            }
        }
        std::vector<std::pair<std::string, std::string>> user_props_kv;
        if (auto user_json = read_file(l.instance + "/props.json")) {
            for (const auto& [k, v] : parse_flat_json_object(*user_json)) {
                if (!is_valid_user_prop(k, v)) continue;
                user_props_kv.emplace_back(k, v);
                set_prop_line(&wprop, k, v);
            }
        }
        {
            std::string report = "{\n  \"profileName\": \"" + json_escape(profile.name) + "\",\n  \"profile\": {";
            for (size_t idx = 0; idx < profile_props_kv.size(); ++idx) {
                if (idx > 0) report += ",";
                report += "\n    \"" + json_escape(profile_props_kv[idx].first) + "\": \"" + json_escape(profile_props_kv[idx].second) + "\"";
            }
            report += profile_props_kv.empty() ? "},\n  \"user\": {" : "\n  },\n  \"user\": {";
            for (size_t idx = 0; idx < user_props_kv.size(); ++idx) {
                if (idx > 0) report += ",";
                report += "\n    \"" + json_escape(user_props_kv[idx].first) + "\": \"" + json_escape(user_props_kv[idx].second) + "\"";
            }
            report += user_props_kv.empty() ? "}\n}\n" : "\n  }\n}\n";
            if (mkdirs_or_fail(l.instance + "/debug", nullptr)) {
                (void)write_file_atomic(l.instance + "/debug/applied-props.json", report, 0644);
            }
        }
        if (!apply_init_wait_strips_rootfs(R, profile, error))
            return false;
        // ROM-specific tethering binaries are patched declaratively from
        // strategy patch packs; missing/invalid packs are reported, never fatal.
        if (!o.patch_packs_bundled_path.empty() || !o.patch_packs_user_path.empty()) {
            PatchPackOptions packs;
            packs.rootfs = R;
            packs.bundled_dir = o.patch_packs_bundled_path;
            packs.user_dir = o.patch_packs_user_path;
            packs.report_path = l.instance + "/debug/patch-report.json";
            packs.backup_dir = l.work + "/patch-backups";
            (void)apply_patch_packs(packs, build_prop);
        }
    }
    if (!write_mode(R + "/vendor/waydroid.prop", wprop, 0644, error)) return false;
    // OEM GSIs ship an init without Waydroid's system/core patch "Import
    // waydroid.prop last", so /vendor/waydroid.prop is never loaded: zygote
    // aborts in libEGL ("couldn't find an OpenGL ES implementation ...") and
    // ro.hardware.egl/gralloc/vulkan stay unset. /vendor/build.prop is read
    // by every init; carry the same properties there between markers (prep
    // re-runs on each launch, so replace any previous block).
    {
        const std::string path = R + "/vendor/build.prop";
        const char* kBegin = "# --- anYemu waydroid.prop begin";
        const char* kEnd = "# --- anYemu waydroid.prop end";
        std::string out;
        mode_t mode = 0644;
        if (struct stat st{}; stat(path.c_str(), &st) == 0) mode = st.st_mode & 0777;
        if (const auto old = read_file(path)) {
            bool in_block = false;
            size_t pos = 0;
            while (pos < old->size()) {
                const size_t nl = old->find('\n', pos);
                const std::string line = old->substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
                if (line == kBegin) {
                    in_block = true;
                } else if (in_block) {
                    if (line == kEnd) in_block = false;
                } else {
                    out += line;
                    if (nl != std::string::npos) out += '\n';
                }
                if (nl == std::string::npos) break;
                pos = nl + 1;
            }
        }
        if (!out.empty() && out.back() != '\n') out += '\n';
        out += kBegin;
        out += '\n';
        out += wprop;
        out += kEnd;
        out += '\n';
        if (!write_file_atomic(path, out, mode) || chmod(path.c_str(), mode) != 0)
            return fail_errno(error, "write " + path);
    }
    // Waydroid's patched libhidlbase calls isHostHalAllowed() which does
    // tinyxml2 doc.LoadFile("/system/etc/hosthals.xml") and dereferences
    // FirstChildElement("hosthals") without a null check: on OEM GSIs
    // without the file every passthrough registration segfaults
    // (vendor.gralloc-2-0 SIGSEGV -> surfaceflinger restart loop).
    // Ship the same file as the Waydroid LineageOS image.
    if (!is_regular_file(R + "/system/etc/hosthals.xml")) {
        static const char kHostHalsXml[] = R"XML(<hosthals version="1.0">
    <hal>
        <name>android.hardware.camera.provider</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.cas</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.configstore</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.drm</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.gnss</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.graphics.allocator</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.graphics.mapper</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.ir</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.nfc</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.power</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.thermal</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.vibrator</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.broadcastradio</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.contexthub</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.memtrack</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.neuralnetworks</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.renderscript</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>vendor.mediatek.hardware.mms</name>
        <priority>true</priority>
    </hal>
    <hal>
        <name>android.hardware.media.c2</name>
        <priority>true</priority>
    </hal>
</hosthals>
)XML";
        if (!write_mode(R + "/system/etc/hosthals.xml", kHostHalsXml, 0644, error)) return false;
    }
    // Waydroid's arm64 vendor HALs are built against the Waydroid-patched
    // libhidlbase (host-hwbinder support: IBinder/IInterface::isHostHwBinder,
    // Parcel::Parcel(bool), ProcessState::self(bool), ...; waydroid-patches
    // base-patches-33 system/libhwbinder/0001). System images without that
    // patch fail to link vendor HIDL services (keymaster@4.0 exits 1 with
    // "cannot locate symbol ...isHostHwBinder"). The vendor namespace searches
    // /vendor/lib64 before the VNDK APEX, so install the VNDK33 libhidlbase
    // from the Waydroid LineageOS 20 image there (lineage-20.0-20260927-VANILLA
    // waydroid_arm64-system.zip /system/apex/com.android.vndk.current/lib64/
    // libhidlbase.so, the same VNDK major as this vendor's ro.vndk.version=33).
    {
        const std::string vlib = R + "/vendor/lib64";
        if (!mkdirs_or_fail(vlib, error))
            return false;
        if (!modern_vendor &&
            !copy_mode(o.lib_dir + "/libwaydroid_libhidlbase.so", vlib + "/libhidlbase.so", 0644, error))
            return false;

        // vendor.waydroid.task@1.0-service ships in Waydroid's *system* image
        // (lineage-20.0-20260927-VANILLA .../system/bin/hw), not in its vendor
        // image. The Waydroid graphics.composer@2.1-service blocks on
        // IWaydroidTask/default before it registers IComposer, so put the
        // service in the vendor partition where its libs/rc belong.
        // OEM GSIs with config_enableWifiDisplay=true require FEATURE_WIFI_DIRECT
        // during OnBootPhase_520 or WifiDisplayAdapter throws RuntimeException.
        const std::string perm_dir = R + "/vendor/etc/permissions";
        if (mkdirs_or_fail(perm_dir, error)) {
            const std::string wd_xml = perm_dir + "/android.hardware.wifi.direct.xml";
            if (access(wd_xml.c_str(), F_OK) != 0) {
                (void)write_mode(wd_xml,
                    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                    "<permissions>\n"
                    "    <feature name=\"android.hardware.wifi.direct\" />\n"
                    "</permissions>\n", 0644, error);
            }
        }
        if (!mkdirs_or_fail(R + "/vendor/bin/hw", error))
            return false;
        if (!copy_mode(o.lib_dir + "/libwaydroid_task_service.so",
                       R + "/vendor/bin/hw/vendor.waydroid.task@1.0-service", 0755, error))
            return false;

        // Minimal AIDL android.hardware.power.IPower/default (Android 16
        // HintManagerService requires it; Waydroid vendor is HIDL power@1.0
        // only). servicemanager's waitForDeclaredService also requires the
        // instance to be declared in a VINTF manifest fragment.
        if (!modern_vendor &&
            !copy_mode(o.lib_dir + "/libvine_power_hal.so",
                       R + "/vendor/bin/hw/vendor.waydroid.power-service", 0755, error))
            return false;
        if (!copy_mode(o.lib_dir + "/libvine_apex_service.so",
                       R + "/system/bin/vine_apex_service", 0755, error))
            return false;
        const std::string vintf_dir = R + "/vendor/etc/vintf/manifest";
        if (!modern_vendor) {
            if (!mkdirs_or_fail(vintf_dir, error) ||
                !write_mode(vintf_dir + "/anymeu_power.xml",
                            "<manifest version=\"1.0\" type=\"device\">\n"
                            "    <hal format=\"aidl\">\n"
                            "        <name>android.hardware.power</name>\n"
                            "        <version>6</version>\n"
                            "        <interface>\n"
                            "            <name>IPower</name>\n"
                            "            <instance>default</instance>\n"
                            "        </interface>\n"
                            "    </hal>\n"
                            "</manifest>\n",
                            0644, error))
                return false;
        } else {
            // Modern Waydroid vendors already ship manifest/power-default.xml
            // declaring android.hardware.power v6 IPower/default.
            unlink((vintf_dir + "/anymeu_power.xml").c_str());
        }

        // Stock-GSI VNDK interface libs (android.hardware.*@x.y.so in the
        // VNDK APEX) are compiled against the stock libhwbinder ABI: their
        // BnHw* vtables place onTransact at +0x58, while Waydroid's
        // libhidlbase dispatches it at +0x60 (IBinder gained isHostHwBinder
        // after remoteBinder). A vendor service that implements such an
        // interface (configstore@1.1, memtrack@1.0, cas@1.2, graphics
        // allocators) therefore jumps to the destructor slot on the first
        // interfaceChain and SIGSEGVs. Give those binaries the stock
        // libhidlbase (from the guest's own VNDK APEX), renamed to the
        // same 14-char length (libhidlbas2.so) and rewritten into their
        // DT_NEEDED string in place. Services whose interface libs all
        // live in /vendor/lib64 (Waydroid-built, patched ABI) keep the
        // Waydroid libhidlbase.
        if (!modern_vendor) {
            std::string stock;
        for (const char* p : {"/apex/com.android.vndk.v33/lib64/libhidlbase.so",
                              "/apex/com.android.vndk.v34/lib64/libhidlbase.so",
                              "/system/lib64/libhidlbase.so"}) {
            const auto f = read_file(R + p);
            if (f) { stock = *f; break; }
        }
        if (!stock.empty()) {
            const std::string sp = vlib + "/libhidlbas2.so";
            if (!write_file_atomic(sp, stock, 0644) || chmod(sp.c_str(), 0644) != 0)
                return fail_errno(error, "write " + sp);
            DIR* d = opendir((R + "/vendor/bin/hw").c_str());
            if (d) {
                bool ok = true;
                while (ok) {
                    dirent* e = readdir(d);
                    if (!e) break;
                    const std::string n = e->d_name;
                    if (n == "." || n == "..") continue;
                    const std::string fpath = R + "/vendor/bin/hw/" + n;
                    struct stat st{};
                    if (lstat(fpath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
                    const auto f = read_file(fpath);
                    if (!f || f->find("libhidlbase.so") == std::string::npos) continue;
                    bool needs_stock = false;
                    for (size_t i = 0; i + 17 < f->size() && !needs_stock; ++i) {
                        const bool hw = f->compare(i, 17, "android.hardware.") == 0;
                        const bool hidl = f->compare(i, 12, "android.hidl.") == 0;
                        if (!hw && !hidl) continue;
                        if (i > 0 && (unsigned char)(*f)[i - 1] >= 33) continue;  // tail of a longer string
                        size_t j = i;
                        while (j < f->size() && (unsigned char)(*f)[j] >= 33 && (unsigned char)(*f)[j] < 127) ++j;
                        if (j >= f->size()) break;
                        const std::string name = f->substr(i, j - i);
                        if (name.size() > 3 && name.compare(name.size() - 3, 3, ".so") == 0 &&
                            !path_exists(R + "/vendor/lib64/" + name))
                            needs_stock = true;
                        i = j;
                    }
                    if (!needs_stock) continue;
                    std::string out = *f;
                    const char from[] = "libhidlbase.so";
                    for (size_t pos = 0; (pos = out.find(from, pos)) != std::string::npos; pos += 14)
                        memcpy(&out[pos], "libhidlbas2.so", 14);
                    const mode_t mode = st.st_mode & 0777;
                    if (!write_file_atomic(fpath, out, mode) || chmod(fpath.c_str(), mode) != 0) {
                        ok = fail_errno(error, "rewrite " + fpath);
                        break;
                    }
                }
                closedir(d);
            }
        }
        }
    }
    // NothingOS' libntf.so declares the AArch64 BTI property but its
    // GetNtFeature entry point has no BTI landing pad; the loader maps its
    // pages PROT_BTI (the CPU advertises BTI) and surfaceflinger dies with
    // SIGILL on the first PLT call into it. Clear the BTI bit from the GNU
    // property note (keep PAC) so its pages load without PROT_BTI.
    {
        const std::string ntf = R + "/system_ext/lib64/libntf.so";
        if (const auto f = read_file(ntf)) {
            static const char from_bytes[16] = {0, 0, 0, (char)0xc0, 4, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0};
            static const char to_bytes[16] = {0, 0, 0, (char)0xc0, 4, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0};
            const std::string from(from_bytes, 16), to(to_bytes, 16);
            const size_t pos = f->find(from);
            if (pos != std::string::npos) {
                std::string out = *f;
                out.replace(pos, 16, to);
                struct stat st{};
                mode_t mode = 0644;
                if (stat(ntf.c_str(), &st) == 0) mode = st.st_mode & 0777;
                if (!write_file_atomic(ntf, out, mode) || chmod(ntf.c_str(), mode) != 0)
                    return fail_errno(error, "write " + ntf);
            }
        }
    }
    if (o.gpu && (!copy_mode(o.lib_dir + "/libvine_vk_gfxstream.so", hw + "/vulkan.gfxstream.so", 0644, error) ||
                  // Android 17's libvulkan loads the ICD by module name
                  // ("vulkan.gfxstream.so") through android_load_sphal_library.
                  // Without a generated /linkerconfig/ld.config.txt there is no
                  // sphal namespace and it falls back to the default namespace,
                  // whose search paths include /vendor/lib64 but not
                  // /vendor/lib64/hw. Keep a copy next to the hw/ module so the
                  // name resolves either way.
                  !copy_mode(o.lib_dir + "/libvine_vk_gfxstream.so", R + "/vendor/lib64/vulkan.gfxstream.so", 0644, error) ||
                  !copy_mode(o.lib_dir + "/libvine_gralloc.so", hw + "/gralloc.vine.so", 0644, error)))
        return false;

    // A first boot has no app ops recorded, and LineageOS 20's SystemUI
    // then crashes on getPackagesForOps() returning null. Seed one that
    // persists: SYSTEM_ALERT_WINDOW allowed for the system package.
    const std::string appops = l.data + "/system/appops.xml";
    if (!path_exists(appops)) {
        if (!mkdirs_or_fail(l.data + "/system", error)) return false;
        if (!write_file(appops,
                        "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<app-ops v=\"1\">\n<pkg n=\"android\">\n"
                        "<uid n=\"1000\">\n<op n=\"24\" m=\"0\" />\n</uid>\n</pkg>\n</app-ops>\n")) {
            return fail(error, "could not write " + appops);
        }
    }

    // Read from the tethering apex's dir, migrated from the legacy one
    for (const char* dir : {"/misc/ethernet", "/misc/apexdata/com.android.tethering/misc/ethernet"}) {
        const std::string d = l.data + dir;
        if (!mkdirs_or_fail(d, error) || !write_mode(d + "/ipconfig.txt", ethernet_ipconfig(), 0644, error)) return false;
    }

    // libbinder access()es the driver before opening it.
    //
    // Vivo's FileDescriptorAllowlist::IsAllowed (OriginOS libandroid_runtime)
    // admits an fd only if its /proc/self/fd path is on the stock allowlist
    // or starts with /vendor/zygote_whitelist/. Vivo's zygote (libbinder
    // BBinder_init) opens /dev/binder while preloading, so on a real device
    // the device node resolves under that directory; without it
    // forkSystemServer aborts ("Not allowlisted"). Keep a node path there
    // and point /dev/<name> at it, so the guest-visible readlink path (which
    // tawcroot synthesizes) satisfies the allowlist.
    if (!mkdirs_or_fail(R + "/vendor/zygote_whitelist", error)) return false;
    for (const char* b : {"binder", "hwbinder", "vndbinder"}) {
        const std::string node = R + "/vendor/zygote_whitelist/" + b;
        if (!path_exists(node) && !write_mode(node, "", 0666, error)) return false;
        if (!symlink_over(std::string("/vendor/zygote_whitelist/") + b, R + "/dev/" + b, error)) return false;
    }
    // Vivo's framework looks up VivoCommonService during zygote preload, which
    // initializes libbinder's ProcessState before fork. Stock childPostFork
    // then marks mForked and closes the driver fd, and the forked system_server
    // aborts in ProcessState::init ("libbinder ProcessState can not be used
    // after fork"). Under tawcroot every fork child rebuilds its fd table via
    // zygote's FileDescriptorTable::ReopenOrDetach, which reopens the binder
    // device at the same fd number with a fresh connection — so the inherited
    // ProcessState fd is already private to the child. Keep it open and don't
    // mark it forked. Guarded: skips silently on any other libbinder build.
    {
        const std::string libbinder = R + "/system/lib64/libbinder.so";
        static const unsigned char strb_forked[4] = {0x09, 0xe1, 0x03, 0x39};
        static const unsigned char bl_close[4]    = {0xba, 0x9a, 0x00, 0x94};
        static const unsigned char str_fd_m1[4]   = {0x09, 0x11, 0x00, 0xb9};
        static const unsigned char nop[4]         = {0x1f, 0x20, 0x03, 0xd5};
        static const unsigned char bl_shutdown[4] = {0x0f, 0xea, 0xff, 0x97};
        static const unsigned char tbnz_gshut[4]  = {0xe8, 0x03, 0x00, 0x37};
        (void)patch_at(libbinder, 0x96254, strb_forked, nop, 4);
        /* Drop the parent's IPCThreadState TLS (created in zygote at uid 0)
         * so the child builds a fresh one with clearCaller() = getuid()
         * (== the post-setresuid uid) instead of inheriting mCallingUid 0
         * into local same-process binder calls. */
        (void)patch_at(libbinder, 0x96258, bl_close, bl_shutdown, 4);
        (void)patch_at(libbinder, 0x96258, nop, bl_shutdown, 4);  /* already-NOP'd rootfs */
        (void)patch_at(libbinder, 0x96264, str_fd_m1, nop, 4);
        /* IPCThreadState::shutdown() sets gShutdown; let self() still
         * rebuild the TLS key/state in this (forked) process. */
        (void)patch_at(libbinder, 0x51d1c, tbnz_gshut, nop, 4);
        /* self() is also inlined into writeInterfaceToken, enforceInterface,
         * BpBinder::transact and others, so the NOP above misses most callers:
         * they still saw gShutdown and got a null state (SIGSEGV at 0x21 right
         * after fork, reported as "start timeout"). Make shutdown() free only
         * the thread's state: do not set gShutdown, delete the TLS key or
         * clear gHaveTLS. Every copy then builds a fresh state. */
        static const unsigned char strb_gshut[4]  = {0x09, 0xd1, 0x0e, 0x39};
        static const unsigned char bl_key_del[4]  = {0x52, 0xb1, 0x00, 0x94};
        static const unsigned char stlrb_have[4]  = {0x9f, 0xfe, 0x9f, 0x08};
        (void)patch_at(libbinder, 0x90ab8, strb_gshut, nop, 4);
        (void)patch_at(libbinder, 0x90af8, bl_key_del, nop, 4);
        (void)patch_at(libbinder, 0x90afc, stlrb_have, nop, 4);
    }
    // Vivo's vibration JNI natives (SetTriggerVibrateIntensity,
    // getVibrationInfo) call android::getExtensionVibService(), which blocks
    // forever in AServiceManager_waitForService for the vibrator AIDL HAL
    // (android.hardware.vibrator.IVibrator/default) — absent in the matched
    // Waydroid vendor. system_server's main thread hangs in
    // VibratorManagerService.<init> and the Watchdog kills it ("Blocked in
    // handler on main thread"). Replace that BL with `mov x0, #0` so the
    // function takes its existing null-service path: it logs and returns an
    // empty shared_ptr, which halCall null-checks and reports as a failed
    // status. Guarded on the BL word; skips on any other libvivo_servers build.
    {
        static const unsigned char bl_wait[4] = {0x63, 0x2d, 0x00, 0x94};
        static const unsigned char mov_x0_zero[4] = {0x00, 0x00, 0x80, 0xd2};
        (void)patch_at(R + "/system/lib64/libvivo_servers.so", 0x1299c,
                       bl_wait, mov_x0_zero, 4);
    }
    // OriginOS libservice-connectivity JNI_OnLoad: Vivo's added ownership /
    // mode checks in register_com_android_server_connectivity_ClatCoordinator
    // set a failure flag that then branches to abort() (system_server dies
    // SIGABRT while loading the tethering JNI). Skip the abort branch.
    // Guarded on the b.eq encoding; skips on any other build.
    {
        static const unsigned char b_eq_abort[4] = {0x00, 0x0a, 0x00, 0x54};
        static const unsigned char nop[4]        = {0x1f, 0x20, 0x03, 0xd5};
        (void)patch_at(R + "/apex/com.android.tethering/lib64/libservice-connectivity.so",
                       0xb1b8, b_eq_abort, nop, 4);
    }
    // What first-stage init would have created; /dev/input empty for the
    // hwcomposer's FIFOs
    for (const char* d : {"/dev/socket", "/dev/pts", "/dev/input", "/mnt/vendor", "/mnt/product", "/run/user/1000"}) {
        if (!mkdirs_or_fail(R + d, error)) return false;
    }
    // apexd-bootstrap polls for /dev/loop-control for 20s before sighing
    // "Failed to pre-allocate loop devices" (APEXes are flattened here,
    // 0 packages activated). A placeholder ends the wait immediately.
    if (!path_exists(R + "/dev/loop-control") &&
        !write_mode(R + "/dev/loop-control", "", 0600, error))
        return false;

    // netd has no netfilter (iptables) / eBPF privileges in the app sandbox.
    // Without these it dies before registering its service, leaving
    // system_server stuck in NetdService.get() until the watchdog kills it.
    {
        // libnetd_updatable_init: return 0 instead of aborting when the BPF
        // programs pinned by bpfloader cannot be fetched (bpf(2) denied).
        static const unsigned char ud_from[8] = {0xff, 0xc3, 0x02, 0xd1, 0xfd, 0x7b, 0x08, 0xa9};
        static const unsigned char ud_to[8] = {0x00, 0x00, 0x80, 0x52, 0xc0, 0x03, 0x5f, 0xd6};
        (void)patch_at(R + "/apex/com.android.tethering/lib64/libnetd_updatable.so", 0xb5a4,
                       ud_from, ud_to, sizeof ud_to);
        // netd Controllers::init(): skip the exit(1)/(2)/(3) branches when
        // BandwidthController / RouteController / XfrmController init fails.
        const std::string netd = R + "/system/bin/netd";
        static const unsigned char cbnz_bw[4] = {0xc0, 0x07, 0x00, 0x35};
        static const unsigned char cbnz_rt[4] = {0xc0, 0x06, 0x00, 0x35};
        static const unsigned char cbnz_xf[4] = {0xe8, 0x05, 0x00, 0x35};
        static const unsigned char nop[4] = {0x1f, 0x20, 0x03, 0xd5};
        (void)patch_at(netd, 0x57a2c, cbnz_bw, nop, sizeof nop);
        (void)patch_at(netd, 0x57a74, cbnz_rt, nop, sizeof nop);
        (void)patch_at(netd, 0x57ab8, cbnz_xf, nop, sizeof nop);
        // netd RouteController::sendNetlinkRequest: return 0 instead of -errno (-ENOTCONN)
        // so ConnectivityService networkAdd/RemoveUidRangesParcel succeeds without CAP_NET_ADMIN.
        static const unsigned char neg_w21_w0[4] = {0xf5, 0x03, 0x00, 0x4b};
        static const unsigned char mov_w21_0[4]  = {0xf5, 0x03, 0x1f, 0x2a};
        (void)patch_at(netd, 0x64bd0, neg_w21_w0, mov_w21_0, sizeof mov_w21_0);
        // libnetd_resolv DnsProxyListener: skip abort() if DnsBpfHelper::init fails.
        static const unsigned char cbnz_dns[4] = {0x60, 0x04, 0x00, 0x35};
        (void)patch_at(R + "/apex/com.android.tethering/lib64/libnetd_resolv.so", 0x1a1cdc,
                       cbnz_dns, nop, sizeof nop);
        // libservice-connectivity ClatCoordinator JNI_OnLoad: skip abort() on /sys/fs/bpf check.
        static const unsigned char beq_clat[4] = {0xe0, 0x09, 0x00, 0x54};
        (void)patch_at(R + "/apex/com.android.tethering/lib64/libservice-connectivity.so", 0xb750,
                       beq_clat, nop, sizeof nop);
        // libnetworkstats.so: bypass BpfMap::abortOnMismatch() on stub BPF maps.
        const std::string netstats = R + "/apex/com.android.tethering/lib64/libnetworkstats.so";
        static const unsigned char sub_sp_160[4] = {0xff, 0x83, 0x05, 0xd1};
        static const unsigned char ret_insn[4]   = {0xc0, 0x03, 0x5f, 0xd6};
        for (off_t off : {off_t(0x1d3dc), off_t(0x1d74c), off_t(0x2504c),
                          off_t(0x25284), off_t(0x2ed3c)}) {
            (void)patch_at(netstats, off, sub_sp_160, ret_insn, sizeof ret_insn);
        }
        // libandroid_net_connectivity_com_android_net_module_util_jni.so:
        // skip KeySize/ValueSize checks and F_OFD_SETLK on stub BPF memfds.
        const std::string bpfjni = R + "/apex/com.android.tethering/lib64/libandroid_net_connectivity_com_android_net_module_util_jni.so";
        static const unsigned char bne_key[4] = {0x21, 0x0a, 0x00, 0x54};
        static const unsigned char bne_val[4] = {0xa1, 0x05, 0x00, 0x54};
        static const unsigned char bl_fcntl[4] = {0xe1, 0x0a, 0x00, 0x94};
        static const unsigned char mov_w0_0[4] = {0x00, 0x00, 0x80, 0x52};
        (void)patch_at(bpfjni, 0x4a08, bne_key, nop, sizeof nop);
        (void)patch_at(bpfjni, 0x4aa4, bne_val, nop, sizeof nop);
        (void)patch_at(bpfjni, 0x555c, bl_fcntl, mov_w0_0, sizeof mov_w0_0);
        // ColorOS 17 and OneUI 9.5 tethering APEX patches are declarative
        // manifests in strategies/patch-packs/*.json (applied above).
    }
    // Minimal WebView guest browser (FOSS Browser, de.baumann.browser) for OEM
    // GSIs that ship without Chrome. Fetched in CI by
    // scripts/rootless/fetch-browser.sh (see docs/browser.md).
    // Installed into app/ rather than priv-app/ because WebView browsing needs
    // no privileged permissions and avoids ro.control_privapp_permissions=enforce
    // boot aborts on Android 16/17.
    {
        std::vector<std::string> candidates = {
            l.instance + "/debug/FossBrowser.apk",
            o.lib_dir + "/libvine_browser.so",
        };
        if (!o.rom_profiles_path.empty()) {
            const size_t slash = o.rom_profiles_path.find_last_of('/');
            if (slash != std::string::npos) {
                candidates.push_back(o.rom_profiles_path.substr(0, slash) + "/browser/FossBrowser.apk");
            }
        }
        std::string browser_src;
        for (const auto& c : candidates) {
            if (is_regular_file(c)) { browser_src = c; break; }
        }
        if (!browser_src.empty()) {
            struct stat product_st{};
            const bool product_is_dir =
                (lstat((R + "/product").c_str(), &product_st) == 0 && S_ISDIR(product_st.st_mode));
            const std::string dst_dir =
                (product_is_dir ? (R + "/product") : (R + "/system")) + "/app/FossBrowser";
            const std::string dst_apk = dst_dir + "/FossBrowser.apk";
            struct stat src_st{}, dst_st{};
            const bool same_size =
                stat(browser_src.c_str(), &src_st) == 0 &&
                stat(dst_apk.c_str(), &dst_st) == 0 &&
                src_st.st_size == dst_st.st_size;
            if (!same_size) {
                if (!mkdirs_or_fail(dst_dir, error)) return false;
                if (!copy_mode(browser_src, dst_apk, 0644, error)) return false;
            }
        }
    }
    // OEM "factory apps" hook: stage user-supplied apps from <instance>/debug/apks/
    // into /data/misc/vine_factory/apps/<name>/ (NOT /system/app/, where OneUI's
    // PackageManager skips system apps outside its allow list and non-OneUI ROMs
    // waste space alongside the /data/app/ install). Accepts either a single
    // <name>.apk file or a subfolder <name>/ containing split *.apk files.
    // See docs/factory-apps.md.
    {
        auto has_apk_ext = [](const std::string& n) {
            return n.size() >= 5 && n.compare(n.size() - 4, 4, ".apk") == 0;
        };
        auto valid_app_name = [](const std::string& n) {
            return !n.empty() && n != "." && n != ".." &&
                   n.find('/') == std::string::npos &&
                   n.find("..") == std::string::npos &&
                   n.find('\n') == std::string::npos &&
                   n.find('\r') == std::string::npos;
        };
        auto fnv1a_update = [](uint64_t h, const void* data, size_t len) {
            const auto* p = static_cast<const unsigned char*>(data);
            for (size_t i = 0; i < len; ++i) {
                h ^= static_cast<uint64_t>(p[i]);
                h *= 1099511628211ULL;
            }
            return h;
        };

        // Clean up legacy /system/app/VineFactory_* copies left by older prep runs.
        const std::string sys_app_dir = R + "/system/app";
        if (DIR* sd = opendir(sys_app_dir.c_str())) {
            std::vector<std::string> legacy;
            while (dirent* e = readdir(sd)) {
                const std::string n = e->d_name;
                if (n.rfind("VineFactory_", 0) == 0) legacy.push_back(sys_app_dir + "/" + n);
            }
            closedir(sd);
            for (const auto& p : legacy) {
                if (!remove_if_exists(p, error)) return false;
            }
        }

        const std::string factory_src_dir = l.instance + "/debug/apks";
        const std::string factory_base = l.data + "/misc/vine_factory";
        const std::string factory_apps = factory_base + "/apps";
        const std::string factory_state = factory_base + "/state";
        std::unordered_set<std::string> active_names;

        struct FactoryApp {
            std::string name;
            std::vector<std::pair<std::string, std::string>> apks; // (filename, full_src_path)
            std::string fingerprint;
        };
        std::vector<FactoryApp> apps;

        if (DIR* d = opendir(factory_src_dir.c_str())) {
            while (dirent* e = readdir(d)) {
                const std::string entry = e->d_name;
                if (entry == "." || entry == "..") continue;
                const std::string full = factory_src_dir + "/" + entry;
                struct stat st{};
                if (stat(full.c_str(), &st) != 0) continue;

                FactoryApp app;
                if (S_ISREG(st.st_mode) && has_apk_ext(entry)) {
                    app.name = entry.substr(0, entry.size() - 4);
                    if (!valid_app_name(app.name)) continue;
                    app.apks.push_back({entry, full});
                } else if (S_ISDIR(st.st_mode)) {
                    if (!valid_app_name(entry)) continue;
                    app.name = entry;
                    if (DIR* sub = opendir(full.c_str())) {
                        while (dirent* se = readdir(sub)) {
                            const std::string sf = se->d_name;
                            if (!has_apk_ext(sf)) continue;
                            const std::string sfull = full + "/" + sf;
                            struct stat sst{};
                            if (stat(sfull.c_str(), &sst) == 0 && S_ISREG(sst.st_mode)) {
                                app.apks.push_back({sf, sfull});
                            }
                        }
                        closedir(sub);
                    }
                    if (app.apks.empty()) continue;
                    std::sort(app.apks.begin(), app.apks.end());
                } else {
                    continue;
                }

                uint64_t h = 14695981039346656037ULL;
                uint64_t total_size = 0;
                for (const auto& [apk_name, apk_path] : app.apks) {
                    struct stat ast{};
                    if (stat(apk_path.c_str(), &ast) != 0) continue;
                    const long long nsec =
#if defined(__APPLE__)
                        static_cast<long long>(ast.st_mtimespec.tv_nsec);
#else
                        static_cast<long long>(ast.st_mtim.tv_nsec);
#endif
                    const std::string rec = apk_name + ":" +
                        std::to_string(static_cast<long long>(ast.st_size)) + ":" +
                        std::to_string(static_cast<long long>(ast.st_mtime)) + ":" +
                        std::to_string(nsec) + "\n";
                    h = fnv1a_update(h, rec.data(), rec.size());
                    total_size += static_cast<uint64_t>(ast.st_size);
                }
                char hex[17];
                std::snprintf(hex, sizeof(hex), "%016llx", static_cast<unsigned long long>(h));
                app.fingerprint = std::to_string(app.apks.size()) + "-" +
                                  std::to_string(total_size) + "-" + hex;
                active_names.insert(app.name);
                apps.push_back(std::move(app));
            }
            closedir(d);
        }

        // Prune staged apps and state markers for APKs removed from <instance>/debug/apks/.
        if (DIR* ad = opendir(factory_apps.c_str())) {
            std::vector<std::string> stale;
            while (dirent* e = readdir(ad)) {
                const std::string n = e->d_name;
                if (n == "." || n == "..") continue;
                if (active_names.find(n) == active_names.end()) stale.push_back(n);
            }
            closedir(ad);
            for (const auto& n : stale) {
                if (!remove_if_exists(factory_apps + "/" + n, error)) return false;
                unlink((factory_state + "/" + n + ".installed").c_str());
                unlink((factory_state + "/" + n + ".fail_fp").c_str());
                unlink((factory_state + "/" + n + ".retries").c_str());
            }
        }

        for (const auto& app : apps) {
            const std::string installed_fp = read_file(factory_state + "/" + app.name + ".installed").value_or("");
            if (installed_fp == app.fingerprint) continue;

            const std::string dst_dir = factory_apps + "/" + app.name;
            const std::string fp_path = dst_dir + "/.fingerprint";
            const std::string staged_fp = read_file(fp_path).value_or("");
            if (staged_fp == app.fingerprint) continue;

            if (!remove_if_exists(dst_dir, error)) return false;
            if (!mkdirs_or_fail(dst_dir, error)) return false;
            for (const auto& [apk_name, apk_path] : app.apks) {
                if (!copy_mode(apk_path, dst_dir + "/" + apk_name, 0644, error)) return false;
            }
            if (!write_mode(fp_path, app.fingerprint, 0644, error)) return false;
        }
    }
    keep_guest_awake(l);
    reset_coloros_boot_monitor_mode(l);
    return mkdirs_or_fail(l.run + "/pulse", error);
}

} // namespace vine::rootless
