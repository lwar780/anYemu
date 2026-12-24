#include "apex_flatten.h"
#include "erofs_extract.h"
#include "ext4_extract.h"

#include <zlib.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace vine::rootless {
namespace {

constexpr uint8_t kApkSigBlockMagic[16] = {
    'A', 'P', 'K', ' ', 'S', 'i', 'g', ' ', 'B', 'l', 'o', 'c', 'k', ' ', '4', '2',
};

struct ZipEntry {
    std::string name;
    uint16_t version_made = 0;
    uint16_t version_needed = 0;
    uint16_t flags = 0;
    uint16_t method = 0;
    uint16_t mod_time = 0;
    uint16_t mod_date = 0;
    uint32_t crc32 = 0;
    uint32_t csize = 0;
    uint32_t usize = 0;
    uint16_t internal_attr = 0;
    uint32_t external_attr = 0;
    size_t data_off = 0;
    std::vector<uint8_t> local_extra;
    std::vector<uint8_t> cd_extra;
    std::string comment;
};

uint16_t rd16(const uint8_t* p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
uint32_t rd32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
uint64_t rd64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= uint64_t(p[i]) << (i * 8);
    return v;
}

void wr16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(uint8_t(v & 0xff));
    out.push_back(uint8_t((v >> 8) & 0xff));
}
void wr32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t((v >> (i * 8)) & 0xff));
}

bool find_eocd(const std::vector<uint8_t>& d, size_t* eocd_out, uint32_t* cd_off_out,
               uint16_t* count_out) {
    if (d.size() < 22) return false;
    size_t min_pos = d.size() > 0x10000 + 22 ? d.size() - (0x10000 + 22) : 0;
    for (size_t i = d.size() - 22; ; --i) {
        if (rd32(&d[i]) == 0x06054b50u) {
            if (eocd_out) *eocd_out = i;
            if (cd_off_out) *cd_off_out = rd32(&d[i + 16]);
            if (count_out) *count_out = rd16(&d[i + 10]);
            return true;
        }
        if (i == min_pos || i == 0) break;
    }
    return false;
}

bool parse_zip_entries(const std::vector<uint8_t>& d, std::vector<ZipEntry>& out,
                       uint32_t* cd_off_out = nullptr) {
    // Prefer the central directory: APEX/CAPEX zips use data descriptors
    // (flag bit 3), so local header sizes are zero until after the payload.
    size_t eocd = 0;
    uint32_t cd_off = 0;
    uint16_t count = 0;
    if (find_eocd(d, &eocd, &cd_off, &count)) {
        if (cd_off_out) *cd_off_out = cd_off;
        size_t p = cd_off;
        for (uint16_t k = 0; k < count && p + 46 <= d.size(); k++) {
            if (rd32(&d[p]) != 0x02014b50u) break;
            ZipEntry e;
            e.version_made = rd16(&d[p + 4]);
            e.version_needed = rd16(&d[p + 6]);
            e.flags = rd16(&d[p + 8]);
            e.method = rd16(&d[p + 10]);
            e.mod_time = rd16(&d[p + 12]);
            e.mod_date = rd16(&d[p + 14]);
            e.crc32 = rd32(&d[p + 16]);
            e.csize = rd32(&d[p + 20]);
            e.usize = rd32(&d[p + 24]);
            uint16_t nlen = rd16(&d[p + 28]);
            uint16_t elen = rd16(&d[p + 30]);
            uint16_t clen = rd16(&d[p + 32]);
            e.internal_attr = rd16(&d[p + 36]);
            e.external_attr = rd32(&d[p + 38]);
            uint32_t loc = rd32(&d[p + 42]);
            if (p + 46 + nlen + elen + clen > d.size()) break;
            e.name.assign(reinterpret_cast<const char*>(&d[p + 46]), nlen);
            if (elen > 0) e.cd_extra.assign(d.begin() + p + 46 + nlen, d.begin() + p + 46 + nlen + elen);
            if (clen > 0) e.comment.assign(reinterpret_cast<const char*>(&d[p + 46 + nlen + elen]), clen);
            if (loc + 30 > d.size()) break;
            uint16_t lnlen = rd16(&d[loc + 26]);
            uint16_t lelen = rd16(&d[loc + 28]);
            if (size_t(loc) + 30 + lnlen + lelen > d.size()) break;
            if (lelen > 0) {
                e.local_extra.assign(d.begin() + loc + 30 + lnlen,
                                     d.begin() + loc + 30 + lnlen + lelen);
            }
            size_t data_at = size_t(loc) + 30 + lnlen + lelen;
            if (data_at + e.csize > d.size()) break;
            e.data_off = data_at;
            out.push_back(std::move(e));
            p = p + 46 + nlen + elen + clen;
        }
        if (!out.empty()) return true;
    }
    size_t p = 0;
    while (p + 30 <= d.size()) {
        if (rd32(&d[p]) != 0x04034b50u) break;
        ZipEntry e;
        e.version_needed = rd16(&d[p + 4]);
        e.flags = rd16(&d[p + 6]);
        e.method = rd16(&d[p + 8]);
        e.mod_time = rd16(&d[p + 10]);
        e.mod_date = rd16(&d[p + 12]);
        e.crc32 = rd32(&d[p + 14]);
        e.csize = rd32(&d[p + 18]);
        e.usize = rd32(&d[p + 22]);
        uint16_t nlen = rd16(&d[p + 26]);
        uint16_t elen = rd16(&d[p + 28]);
        size_t name_at = p + 30;
        size_t data_at = name_at + nlen + elen;
        if (data_at > d.size() || data_at + e.csize > d.size()) break;
        e.name.assign(reinterpret_cast<const char*>(&d[name_at]), nlen);
        if (elen > 0) e.local_extra.assign(d.begin() + name_at + nlen, d.begin() + data_at);
        e.data_off = data_at;
        out.push_back(std::move(e));
        p = data_at + e.csize;
    }
    return !out.empty();
}

// Mirrors AOSP ApkSigningBlockUtils.findApkSigningBlock layout checks.
bool find_apk_signing_block(const std::vector<uint8_t>& d, uint32_t cd_off,
                            size_t* start_out, size_t* end_out) {
    if (cd_off < 32 || cd_off > d.size()) return false;
    const size_t footer = size_t(cd_off) - 24;
    if (std::memcmp(&d[footer + 8], kApkSigBlockMagic, sizeof kApkSigBlockMagic) != 0) {
        return false;
    }
    const uint64_t size_in_footer = rd64(&d[footer]);
    if (size_in_footer < 24 || size_in_footer > uint64_t(0x7fffffff - 8)) return false;
    const uint64_t total_size = size_in_footer + 8;
    if (total_size > cd_off) return false;
    const size_t start = size_t(cd_off) - size_t(total_size);
    const uint64_t size_in_header = rd64(&d[start]);
    if (size_in_header != size_in_footer) return false;
    if (start_out) *start_out = start;
    if (end_out) *end_out = cd_off;
    return true;
}

bool read_entry(const std::vector<uint8_t>& d, const ZipEntry& e, std::vector<uint8_t>& out) {
    if (e.method == 0) {
        out.assign(d.begin() + e.data_off, d.begin() + e.data_off + e.csize);
        return true;
    }
    if (e.method != 8) return false;
    out.clear();
    if (e.usize > 0 && e.usize < (1u << 30)) out.reserve(e.usize);
    z_stream zs{};
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;
    zs.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(&d[e.data_off]));
    zs.avail_in = e.csize;
    uint8_t buf[64 * 1024];
    int rc = Z_OK;
    while (rc == Z_OK) {
        zs.next_out = buf;
        zs.avail_out = sizeof buf;
        rc = inflate(&zs, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR) break;
        size_t n = sizeof buf - zs.avail_out;
        if (n) out.insert(out.end(), buf, buf + n);
        if (rc == Z_STREAM_END) break;
        if (rc == Z_BUF_ERROR && zs.avail_in == 0) break;
    }
    inflateEnd(&zs);
    return rc == Z_STREAM_END;
}

bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize(size_t(n));
    return size_t(n) == 0 || bool(f.read(reinterpret_cast<char*>(out.data()), n));
}

bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), data.size());
    return bool(f);
}

bool write_text(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (!text.empty()) f.write(text.data(), text.size());
    return bool(f);
}

bool rm_rf(const std::string& path) {
    struct stat st{};
    if (lstat(path.c_str(), &st) != 0) return true;
    if (!S_ISDIR(st.st_mode)) return unlink(path.c_str()) == 0;
    DIR* d = opendir(path.c_str());
    if (!d) return false;
    bool ok = true;
    while (dirent* e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (!rm_rf(path + "/" + e->d_name)) ok = false;
    }
    closedir(d);
    return ok && rmdir(path.c_str()) == 0;
}

bool ends_with(const std::string& s, const char* suf) {
    size_t n = strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

bool has_jar_in_javalib(const std::string& dest) {
    DIR* d = opendir((dest + "/javalib").c_str());
    if (!d) return false;
    bool found = false;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (ends_with(n, ".jar")) {
            found = true;
            break;
        }
    }
    closedir(d);
    return found;
}

void sync_debug_flag_marker(const std::string& rootfs, const std::string& dest_root) {
    static const char kSuffix[] = "/rootless/rootfs";
    const std::string marker = dest_root + "/.vine_apex_packages_enabled";
    if (!ends_with(rootfs, kSuffix)) return;
    const std::string instance = rootfs.substr(0, rootfs.size() - strlen(kSuffix));
    struct stat st{};
    if (stat((instance + "/debug/apex_packages").c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
        write_text(marker, "1\n");
    } else {
        unlink(marker.c_str());
    }
}

bool flatten_one(const std::string& rootfs, const std::string& owners,
                 const std::string& partition, const std::string& guest_rel_dir,
                 const std::string& file_path, const std::string& base, std::string* error) {
    std::vector<uint8_t> raw;
    if (!read_file(file_path, raw)) {
        if (error) *error = "cannot read " + file_path;
        return false;
    }
    std::vector<ZipEntry> outer;
    if (!parse_zip_entries(raw, outer)) {
        if (error) *error = "not a zip APEX: " + file_path;
        return false;
    }
    std::vector<uint8_t> payload_zip = raw;
    std::vector<ZipEntry> entries = outer;
    ApexManifestInfo meta;
    std::vector<uint8_t> manifest_bytes;
    for (auto& e : entries) {
        if (e.name == "apex_manifest.pb") {
            if (read_entry(raw, e, manifest_bytes)) meta = parse_apex_manifest_pb(manifest_bytes);
            break;
        }
    }
    const ZipEntry* orig = nullptr;
    for (auto& e : entries) {
        if (e.name == "original_apex") {
            orig = &e;
            break;
        }
    }
    if (orig) {
        if (!read_entry(raw, *orig, payload_zip)) {
            if (error) *error = "cannot inflate original_apex in " + file_path;
            return false;
        }
        std::vector<ZipEntry> nested;
        if (!parse_zip_entries(payload_zip, nested)) {
            if (error) *error = "original_apex is not a zip: " + file_path;
            return false;
        }
        entries = std::move(nested);
        for (auto& e : entries) {
            if (e.name == "apex_manifest.pb") {
                std::vector<uint8_t> m;
                if (read_entry(payload_zip, e, m)) {
                    ApexManifestInfo nested_meta = parse_apex_manifest_pb(m);
                    if (meta.name.empty()) meta.name = nested_meta.name;
                    if (meta.version == 0) meta.version = nested_meta.version;
                    if (meta.version_name.empty()) meta.version_name = nested_meta.version_name;
                    if (nested_meta.provide_shared_apex_libs) meta.provide_shared_apex_libs = true;
                    if (manifest_bytes.empty()) manifest_bytes = std::move(m);
                }
                break;
            }
        }
    }
    std::string pkg = meta.name;
    if (pkg.empty()) {
        pkg = base;
        if (ends_with(pkg, "_compressed.apex")) pkg.erase(pkg.size() - strlen("_compressed.apex"));
        else if (ends_with(pkg, ".apex")) pkg.erase(pkg.size() - strlen(".apex"));
        else if (ends_with(pkg, ".capex")) pkg.erase(pkg.size() - strlen(".capex"));
    }
    if (pkg.empty() || pkg.find('/') != std::string::npos) {
        if (error) *error = "invalid APEX package name in " + file_path;
        return false;
    }
    const ZipEntry* pay = nullptr;
    for (auto& e : entries) {
        if (e.name == "apex_payload.img") {
            pay = &e;
            break;
        }
    }
    if (!pay) {
        if (error) *error = "APEX has no apex_payload.img: " + file_path;
        return false;
    }
    std::vector<uint8_t> image;
    if (!read_entry(payload_zip, *pay, image)) {
        if (error) *error = "cannot extract apex_payload.img in " + file_path;
        return false;
    }
    const std::string tmp = rootfs + "/apex/.apex-payload.tmp";
    const std::string dest = rootfs + "/apex/" + pkg;
    if (!write_file(tmp, image)) {
        if (error) *error = "cannot write temp apex payload for " + file_path;
        return false;
    }
    if (!rm_rf(dest)) {
        unlink(tmp.c_str());
        if (error) *error = "cannot replace " + dest;
        return false;
    }
    char err[512] = {0};
    int rc = vine_erofs_extract(tmp.c_str(), dest.c_str(), owners.c_str(), err, sizeof err);
    if (rc == 0) {
        rc = vine_ext4_extract(tmp.c_str(), dest.c_str(), owners.c_str(), err, sizeof err);
    } else if (rc == 1) {
        rc = 0;
    }
    unlink(tmp.c_str());
    if (rc != 0) {
        if (error) *error = std::string("extract payload ") + base + ": " + err;
        return false;
    }

    // Ensure apex_manifest.pb is present inside the flattened directory.
    if (!manifest_bytes.empty()) {
        struct stat st{};
        const std::string mpath = dest + "/apex_manifest.pb";
        if (stat(mpath.c_str(), &st) != 0) {
            write_file(mpath, manifest_bytes);
        }
    }

    // Build payload-free signed stub container (.vine_apex_stub.apex) so
    // PackageManager / InstallPackageHelper.scanApexPackages can parse it.
    std::vector<uint8_t> stub;
    bool has_sig = false;
    bool has_stub = false;
    std::string stub_err;
    if (build_apex_stub_zip(payload_zip, stub, &has_sig, &stub_err) && has_sig) {
        has_stub = write_file(dest + "/.vine_apex_stub.apex", stub);
    }

    const int64_t version_code = meta.version > 0 ? meta.version : 1;
    const std::string version_name =
        !meta.version_name.empty() ? meta.version_name : std::to_string(version_code);
    const std::string guest_preinstalled = guest_rel_dir + "/" + base;
    const bool has_jars = has_jar_in_javalib(dest);
    write_text(dest + "/.vine_apex_meta",
               format_apex_meta(partition, guest_preinstalled, version_code, version_name,
                                has_jars, meta.provide_shared_apex_libs, has_stub));

    unlink(file_path.c_str());
    return true;
}

}  // namespace

ApexManifestInfo parse_apex_manifest_pb(const std::vector<uint8_t>& b) {
    ApexManifestInfo info;
    size_t i = 0;
    auto varint = [&](uint64_t& v) -> bool {
        v = 0;
        int shift = 0;
        while (i < b.size() && shift < 64) {
            uint8_t c = b[i++];
            v |= uint64_t(c & 0x7f) << shift;
            if (!(c & 0x80)) return true;
            shift += 7;
        }
        return false;
    };
    while (i < b.size()) {
        uint64_t tag = 0;
        if (!varint(tag)) break;
        uint32_t field = uint32_t(tag >> 3);
        uint32_t wire = uint32_t(tag & 7);
        if (wire == 0) {
            uint64_t val = 0;
            if (!varint(val)) break;
            if (field == 2) info.version = static_cast<int64_t>(val);
            else if (field == 11) info.provide_shared_apex_libs = (val != 0);
        } else if (wire == 2) {
            uint64_t len = 0;
            if (!varint(len) || len > b.size() - i) break;
            if (field == 1) info.name.assign(reinterpret_cast<const char*>(&b[i]), size_t(len));
            else if (field == 5) {
                info.version_name.assign(reinterpret_cast<const char*>(&b[i]), size_t(len));
            }
            i += size_t(len);
        } else if (wire == 1) {
            if (b.size() - i < 8) break;
            i += 8;
        } else if (wire == 5) {
            if (b.size() - i < 4) break;
            i += 4;
        } else {
            break;
        }
    }
    return info;
}

bool build_apex_stub_zip(const std::vector<uint8_t>& apex_zip,
                         std::vector<uint8_t>& out_stub,
                         bool* has_signing_block,
                         std::string* error) {
    out_stub.clear();
    if (has_signing_block) *has_signing_block = false;

    uint32_t cd_off = 0;
    std::vector<ZipEntry> entries;
    if (!parse_zip_entries(apex_zip, entries, &cd_off)) {
        if (error) *error = "invalid APEX zip";
        return false;
    }

    bool has_manifest = false;
    for (const auto& e : entries) {
        if (e.name == "AndroidManifest.xml") has_manifest = true;
    }
    if (!has_manifest) {
        if (error) *error = "APEX zip missing AndroidManifest.xml";
        return false;
    }

    size_t sig_start = 0;
    size_t sig_end = 0;
    const bool sig_found = find_apk_signing_block(apex_zip, cd_off, &sig_start, &sig_end);

    struct WrittenEntry {
        const ZipEntry* entry;
        uint32_t local_off;
        uint16_t flags;
    };
    std::vector<WrittenEntry> written;
    written.reserve(entries.size());

    for (const auto& e : entries) {
        if (e.name == "apex_payload.img") continue;
        const uint32_t local_off = static_cast<uint32_t>(out_stub.size());
        const uint16_t flags = static_cast<uint16_t>(e.flags & ~0x0008u);  // clear data descriptor

        // Keep STORED entries 4-byte aligned for Android ApkAssets/AssetManager.
        std::vector<uint8_t> extra = e.local_extra;
        if (e.method == 0) {
            size_t data_pos = out_stub.size() + 30 + e.name.size() + extra.size();
            size_t pad = (4 - (data_pos & 3)) & 3;
            if (pad) extra.insert(extra.end(), pad, 0);
        }

        wr32(out_stub, 0x04034b50u);  // local file header signature
        wr16(out_stub, e.version_needed);
        wr16(out_stub, flags);
        wr16(out_stub, e.method);
        wr16(out_stub, e.mod_time);
        wr16(out_stub, e.mod_date);
        wr32(out_stub, e.crc32);
        wr32(out_stub, e.csize);
        wr32(out_stub, e.usize);
        wr16(out_stub, static_cast<uint16_t>(e.name.size()));
        wr16(out_stub, static_cast<uint16_t>(extra.size()));
        out_stub.insert(out_stub.end(), e.name.begin(), e.name.end());
        out_stub.insert(out_stub.end(), extra.begin(), extra.end());
        out_stub.insert(out_stub.end(), apex_zip.begin() + e.data_off,
                        apex_zip.begin() + e.data_off + e.csize);
        written.push_back({&e, local_off, flags});
    }

    if (sig_found) {
        out_stub.insert(out_stub.end(), apex_zip.begin() + sig_start, apex_zip.begin() + sig_end);
        if (has_signing_block) *has_signing_block = true;
    }

    const uint32_t new_cd_off = static_cast<uint32_t>(out_stub.size());
    for (const auto& w : written) {
        const ZipEntry& e = *w.entry;
        wr32(out_stub, 0x02014b50u);  // central directory file header
        wr16(out_stub, e.version_made);
        wr16(out_stub, e.version_needed);
        wr16(out_stub, w.flags);
        wr16(out_stub, e.method);
        wr16(out_stub, e.mod_time);
        wr16(out_stub, e.mod_date);
        wr32(out_stub, e.crc32);
        wr32(out_stub, e.csize);
        wr32(out_stub, e.usize);
        wr16(out_stub, static_cast<uint16_t>(e.name.size()));
        wr16(out_stub, static_cast<uint16_t>(e.cd_extra.size()));
        wr16(out_stub, static_cast<uint16_t>(e.comment.size()));
        wr16(out_stub, 0);  // disk number start
        wr16(out_stub, e.internal_attr);
        wr32(out_stub, e.external_attr);
        wr32(out_stub, w.local_off);
        out_stub.insert(out_stub.end(), e.name.begin(), e.name.end());
        out_stub.insert(out_stub.end(), e.cd_extra.begin(), e.cd_extra.end());
        out_stub.insert(out_stub.end(), e.comment.begin(), e.comment.end());
    }
    const uint32_t new_cd_size = static_cast<uint32_t>(out_stub.size()) - new_cd_off;

    wr32(out_stub, 0x06054b50u);  // EOCD
    wr16(out_stub, 0);            // disk number
    wr16(out_stub, 0);            // cd start disk
    wr16(out_stub, static_cast<uint16_t>(written.size()));
    wr16(out_stub, static_cast<uint16_t>(written.size()));
    wr32(out_stub, new_cd_size);
    wr32(out_stub, new_cd_off);
    wr16(out_stub, 0);            // comment length
    return true;
}

std::string format_apex_meta(const std::string& partition,
                             const std::string& preinstalled_path,
                             int64_t version_code,
                             const std::string& version_name,
                             bool has_classpath_jars,
                             bool provide_shared_apex_libs,
                             bool has_stub) {
    std::string out;
    out += "partition=" + partition + "\n";
    out += "preinstalled=" + preinstalled_path + "\n";
    out += "versionCode=" + std::to_string(version_code) + "\n";
    out += "versionName=" + version_name + "\n";
    out += std::string("hasClassPathJars=") + (has_classpath_jars ? "1\n" : "0\n");
    out += std::string("provideSharedApexLibs=") + (provide_shared_apex_libs ? "1\n" : "0\n");
    out += std::string("hasStub=") + (has_stub ? "1\n" : "0\n");
    return out;
}

bool flatten_apex_files(const std::string& rootfs, const std::string& owners_path,
                        std::string* error) {
    struct PartitionDir {
        const char* rel;
        const char* partition;
    };
    static const PartitionDir kDirs[] = {
        {"/system/apex", "SYSTEM"},
        {"/system_ext/apex", "SYSTEM_EXT"},
        {"/product/apex", "PRODUCT"},
        {"/vendor/apex", "VENDOR"},
        {"/odm/apex", "ODM"},
    };
    const std::string dest_root = rootfs + "/apex";
    mkdir(dest_root.c_str(), 0755);
    sync_debug_flag_marker(rootfs, dest_root);
    for (const auto& dinfo : kDirs) {
        const std::string dir_path = rootfs + dinfo.rel;
        DIR* d = opendir(dir_path.c_str());
        if (!d) continue;
        std::vector<std::string> files;
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            if (!ends_with(n, ".apex") && !ends_with(n, ".capex")) continue;
            files.push_back(n);
        }
        closedir(d);
        for (const auto& n : files) {
            const std::string p = dir_path + "/" + n;
            struct stat st{};
            if (lstat(p.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
            if (!flatten_one(rootfs, owners_path, dinfo.partition, dinfo.rel, p, n, error)) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace vine::rootless
