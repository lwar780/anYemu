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

struct ZipEntry {
    std::string name;
    uint16_t method = 0;
    uint32_t csize = 0;
    uint32_t usize = 0;
    size_t data_off = 0;
};

uint16_t rd16(const uint8_t* p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
uint32_t rd32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

bool parse_local_entries(const std::vector<uint8_t>& d, std::vector<ZipEntry>& out) {
    // Prefer the central directory: APEX/CAPEX zips use data descriptors
    // (flag bit 3), so local header sizes are zero until after the payload.
    if (d.size() >= 22) {
        size_t min = d.size() > 0x10000 + 22 ? d.size() - (0x10000 + 22) : 0;
        size_t eocd = SIZE_MAX;
        for (size_t i = d.size() - 22; i + 1 > min; i--) {
            if (rd32(&d[i]) == 0x06054b50u) { eocd = i; break; }
            if (i == 0) break;
        }
        if (eocd != SIZE_MAX) {
            uint32_t cd_off = rd32(&d[eocd + 16]);
            uint16_t count = rd16(&d[eocd + 10]);
            size_t p = cd_off;
            for (uint16_t k = 0; k < count && p + 46 <= d.size(); k++) {
                if (rd32(&d[p]) != 0x02014b50u) break;
                ZipEntry e;
                e.method = rd16(&d[p + 10]);
                e.csize = rd32(&d[p + 20]);
                e.usize = rd32(&d[p + 24]);
                uint16_t nlen = rd16(&d[p + 28]);
                uint16_t elen = rd16(&d[p + 30]);
                uint16_t clen = rd16(&d[p + 32]);
                uint32_t loc = rd32(&d[p + 42]);
                if (p + 46 + nlen > d.size()) break;
                e.name.assign(reinterpret_cast<const char*>(&d[p + 46]), nlen);
                if (loc + 30 > d.size()) break;
                uint16_t lnlen = rd16(&d[loc + 26]);
                uint16_t lelen = rd16(&d[loc + 28]);
                size_t data_at = size_t(loc) + 30 + lnlen + lelen;
                if (data_at + e.csize > d.size()) break;
                e.data_off = data_at;
                out.push_back(e);
                p = p + 46 + nlen + elen + clen;
            }
            if (!out.empty()) return true;
        }
    }
    size_t p = 0;
    while (p + 30 <= d.size()) {
        if (rd32(&d[p]) != 0x04034b50u) break;
        ZipEntry e;
        e.method = rd16(&d[p + 8]);
        e.csize = rd32(&d[p + 18]);
        e.usize = rd32(&d[p + 22]);
        uint16_t nlen = rd16(&d[p + 26]);
        uint16_t elen = rd16(&d[p + 28]);
        size_t name_at = p + 30;
        size_t data_at = name_at + nlen + elen;
        if (data_at > d.size() || data_at + e.csize > d.size()) break;
        e.name.assign(reinterpret_cast<const char*>(&d[name_at]), nlen);
        e.data_off = data_at;
        out.push_back(e);
        p = data_at + e.csize;
    }
    return !out.empty();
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

// Minimal protobuf field-1 string decoder for apex_manifest.pb.
std::string manifest_name(const std::vector<uint8_t>& b) {
    size_t i = 0;
    auto varint = [&](uint64_t& v) -> bool {
        v = 0; int shift = 0;
        while (i < b.size() && shift < 64) {
            uint8_t c = b[i++];
            v |= uint64_t(c & 0x7f) << shift;
            if (!(c & 0x80)) return true;
            shift += 7;
        }
        return false;
    };
    while (i < b.size()) {
        uint64_t tag;
        if (!varint(tag)) break;
        uint32_t field = uint32_t(tag >> 3);
        uint32_t wire = uint32_t(tag & 7);
        if (wire == 0) {
            uint64_t skip;
            if (!varint(skip)) break;
        } else if (wire == 2) {
            uint64_t len;
            if (!varint(len) || i + len > b.size()) break;
            if (field == 1) return std::string(reinterpret_cast<const char*>(&b[i]), size_t(len));
            i += len;
        } else if (wire == 1) {
            i += 8;
        } else if (wire == 5) {
            i += 4;
        } else {
            break;
        }
    }
    return {};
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

bool flatten_one(const std::string& rootfs, const std::string& owners,
                 const std::string& file_path, const std::string& base, std::string* error) {
    std::vector<uint8_t> raw;
    if (!read_file(file_path, raw)) {
        if (error) *error = "cannot read " + file_path;
        return false;
    }
    std::vector<ZipEntry> outer;
    if (!parse_local_entries(raw, outer)) {
        if (error) *error = "not a zip APEX: " + file_path;
        return false;
    }
    std::string pkg;
    std::vector<uint8_t> payload_zip = raw;
    std::vector<ZipEntry> entries = outer;
    std::vector<uint8_t> manifest;
    if (const ZipEntry* me = [&]() -> const ZipEntry* {
            for (auto& e : entries) if (e.name == "apex_manifest.pb") return &e;
            return nullptr;
        }()) {
        if (read_entry(raw, *me, manifest)) pkg = manifest_name(manifest);
    }
    const ZipEntry* orig = nullptr;
    for (auto& e : entries) if (e.name == "original_apex") orig = &e;
    if (orig) {
        if (!read_entry(raw, *orig, payload_zip)) {
            if (error) *error = "cannot inflate original_apex in " + file_path;
            return false;
        }
        std::vector<ZipEntry> nested;
        if (!parse_local_entries(payload_zip, nested)) {
            if (error) *error = "original_apex is not a zip: " + file_path;
            return false;
        }
        entries = nested;
        if (pkg.empty()) {
            for (auto& e : entries) if (e.name == "apex_manifest.pb") {
                std::vector<uint8_t> m;
                if (read_entry(payload_zip, e, m)) pkg = manifest_name(m);
            }
        }
    }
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
    for (auto& e : entries) if (e.name == "apex_payload.img") pay = &e;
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
    unlink(file_path.c_str());
    return true;
}

}  // namespace

bool flatten_apex_files(const std::string& rootfs, const std::string& owners_path,
                        std::string* error) {
    static const char* const kDirs[] = {
        "/system/apex", "/system_ext/apex", "/product/apex", "/vendor/apex", "/odm/apex",
    };
    const std::string dest_root = rootfs + "/apex";
    mkdir(dest_root.c_str(), 0755);
    for (const char* rel : kDirs) {
        const std::string dir_path = rootfs + rel;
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
            if (!flatten_one(rootfs, owners_path, p, n, error)) return false;
        }
    }
    return true;
}

}  // namespace vine::rootless
