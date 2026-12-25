#include "rootless_profile.h"

#include "../utils/vine_utils.h"

#include <cctype>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vine::rootless {

namespace {

struct Json {
    enum class Kind { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
    bool boolean = false;
    double number = 0;
    std::string str;
    std::vector<Json> array;
    std::vector<std::pair<std::string, Json>> object;
};

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {
        // Skip optional UTF-8 BOM.
        if (s_.size() >= 3 &&
            static_cast<unsigned char>(s_[0]) == 0xEF &&
            static_cast<unsigned char>(s_[1]) == 0xBB &&
            static_cast<unsigned char>(s_[2]) == 0xBF) {
            i_ = 3;
        }
    }

    std::optional<Json> parse() {
        skip_ws();
        auto v = value(0);
        if (!v) return std::nullopt;
        skip_ws();
        if (i_ != s_.size()) return std::nullopt;
        return v;
    }

private:
    const std::string& s_;
    size_t i_ = 0;

    void skip_ws() {
        while (i_ < s_.size() && std::isspace((unsigned char)s_[i_])) ++i_;
    }

    bool eat(char c) {
        skip_ws();
        if (i_ < s_.size() && s_[i_] == c) { ++i_; return true; }
        return false;
    }

    std::optional<std::string> string() {
        skip_ws();
        if (i_ >= s_.size() || s_[i_] != '"') return std::nullopt;
        ++i_;
        std::string out;
        while (i_ < s_.size()) {
            char c = s_[i_++];
            if (c == '"') return out;
            if (c != '\\') { out.push_back(c); continue; }
            if (i_ >= s_.size()) return std::nullopt;
            char e = s_[i_++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (i_ + 4 > s_.size()) return std::nullopt;
                    unsigned code = 0;
                    for (int k = 0; k < 4; ++k) {
                        char h = s_[i_ + k];
                        code <<= 4;
                        if (h >= '0' && h <= '9') code += h - '0';
                        else if (h >= 'a' && h <= 'f') code += h - 'a' + 10;
                        else if (h >= 'A' && h <= 'F') code += h - 'A' + 10;
                        else return std::nullopt;
                    }
                    i_ += 4;
                    if (code < 0x80) out.push_back((char)code);
                    else if (code < 0x800) {
                        out.push_back((char)(0xC0 | (code >> 6)));
                        out.push_back((char)(0x80 | (code & 0x3F)));
                    } else {
                        out.push_back((char)(0xE0 | (code >> 12)));
                        out.push_back((char)(0x80 | ((code >> 6) & 0x3F)));
                        out.push_back((char)(0x80 | (code & 0x3F)));
                    }
                    break;
                }
                default: return std::nullopt;
            }
        }
        return std::nullopt;
    }

    std::optional<Json> value(int depth) {
        if (depth > 64) return std::nullopt;
        skip_ws();
        if (i_ >= s_.size()) return std::nullopt;
        char c = s_[i_];
        if (c == '{') {
            ++i_;
            Json v; v.kind = Json::Kind::Object;
            skip_ws();
            if (eat('}')) return v;
            while (true) {
                auto key = string();
                if (!key || !eat(':')) return std::nullopt;
                auto val = value(depth + 1);
                if (!val) return std::nullopt;
                v.object.emplace_back(*key, std::move(*val));
                if (eat('}')) return v;
                if (!eat(',')) return std::nullopt;
            }
        }
        if (c == '[') {
            ++i_;
            Json v; v.kind = Json::Kind::Array;
            skip_ws();
            if (eat(']')) return v;
            while (true) {
                auto val = value(depth + 1);
                if (!val) return std::nullopt;
                v.array.push_back(std::move(*val));
                if (eat(']')) return v;
                if (!eat(',')) return std::nullopt;
            }
        }
        if (c == '"') {
            auto str = string();
            if (!str) return std::nullopt;
            Json v; v.kind = Json::Kind::String; v.str = std::move(*str);
            return v;
        }
        if (s_.compare(i_, 4, "true") == 0) {
            i_ += 4; Json v; v.kind = Json::Kind::Bool; v.boolean = true; return v;
        }
        if (s_.compare(i_, 5, "false") == 0) {
            i_ += 5; Json v; v.kind = Json::Kind::Bool; v.boolean = false; return v;
        }
        if (s_.compare(i_, 4, "null") == 0) {
            i_ += 4; return Json{};
        }
        size_t start = i_;
        if (s_[i_] == '-') ++i_;
        bool digits = false;
        while (i_ < s_.size() && std::isdigit((unsigned char)s_[i_])) { ++i_; digits = true; }
        if (!digits) return std::nullopt;
        if (i_ < s_.size() && s_[i_] == '.') {
            ++i_;
            bool frac = false;
            while (i_ < s_.size() && std::isdigit((unsigned char)s_[i_])) { ++i_; frac = true; }
            if (!frac) return std::nullopt;
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            bool exp = false;
            while (i_ < s_.size() && std::isdigit((unsigned char)s_[i_])) { ++i_; exp = true; }
            if (!exp) return std::nullopt;
        }
        Json v; v.kind = Json::Kind::Number;
        v.number = std::strtod(s_.substr(start, i_ - start).c_str(), nullptr);
        return v;
    }
};

const Json* member(const Json& obj, const std::string& key) {
    if (obj.kind != Json::Kind::Object) return nullptr;
    const Json* found = nullptr;
    for (const auto& kv : obj.object)
        if (kv.first == key) found = &kv.second;
    return found;
}

void read_strings(const Json& obj, const char* key, std::vector<std::string>* out) {
    const Json* v = member(obj, key);
    if (!v || v->kind != Json::Kind::Array) return;
    out->clear();
    for (const auto& item : v->array)
        if (item.kind == Json::Kind::String) out->push_back(item.str);
}

void apply_object(const Json& obj, RomProfile* p, bool allow_name) {
    auto parse_logical_size = [](const Json& v, RomProfile* out) {
        if (v.kind != Json::Kind::String) return;
        const size_t x = v.str.find('x');
        if (x == std::string::npos) return;
        int w = std::atoi(v.str.substr(0, x).c_str());
        int h = std::atoi(v.str.substr(x + 1).c_str());
        if (w >= 240 && h >= 240) { out->logical_width = w; out->logical_height = h; }
    };
    if (allow_name) {
        if (const Json* n = member(obj, "name"); n && n->kind == Json::Kind::String)
            p->name = n->str;
    }
    if (const Json* v = member(obj, "sync_timezone"); v && v->kind == Json::Kind::Bool)
        p->sync_timezone = v->boolean;
    if (const Json* v = member(obj, "logical_size")) parse_logical_size(*v, p);
    if (const Json* v = member(obj, "logical_density"); v && v->kind == Json::Kind::Number) {
        int d = (int)v->number;
        if (d >= 80 && d <= 960) p->logical_density = d;
    }
    if (const Json* v = member(obj, "logical_override_below_width"); v && v->kind == Json::Kind::Number) {
        int w = (int)v->number;
        if (w >= 0 && w <= 4096) p->logical_override_below_width = w;
    }
    if (const Json* v = member(obj, "vendor_profile"); v && v->kind == Json::Kind::String)
        p->vendor_profile = v->str;
    if (const Json* v = member(obj, "target_sdk"); v && v->kind == Json::Kind::Number) {
        int sdk = (int)v->number;
        if (sdk >= 0 && sdk <= 99) p->target_sdk = sdk;
    }
    read_strings(obj, "hal_adapters", &p->hal_adapters);
    if (const Json* v = member(obj, "notes"); v && v->kind == Json::Kind::String)
        p->notes = v->str;
    // Coherent virtual device v2 nested objects (all optional; flat keys above stay valid).
    if (const Json* id = member(obj, "identity"); id && id->kind == Json::Kind::Object) {
        if (const Json* v = member(*id, "manufacturer"); v && v->kind == Json::Kind::String)
            p->identity_manufacturer = v->str;
        if (const Json* v = member(*id, "brand"); v && v->kind == Json::Kind::String)
            p->identity_brand = v->str;
        if (const Json* v = member(*id, "model"); v && v->kind == Json::Kind::String)
            p->identity_model = v->str;
        if (const Json* v = member(*id, "device"); v && v->kind == Json::Kind::String)
            p->identity_device = v->str;
        if (const Json* v = member(*id, "vendor_profile"); v && v->kind == Json::Kind::String)
            p->vendor_profile = v->str;
        if (const Json* v = member(*id, "target_sdk"); v && v->kind == Json::Kind::Number) {
            int sdk = (int)v->number;
            if (sdk >= 0 && sdk <= 99) p->target_sdk = sdk;
        }
        read_strings(*id, "hal_adapters", &p->hal_adapters);
        read_strings(*id, "props", &p->identity_props);
    }
    if (const Json* disp = member(obj, "display"); disp && disp->kind == Json::Kind::Object) {
        if (const Json* v = member(*disp, "logical_size")) parse_logical_size(*v, p);
        if (const Json* v = member(*disp, "logical_density"); v && v->kind == Json::Kind::Number) {
            int d = (int)v->number;
            if (d >= 80 && d <= 960) p->logical_density = d;
        }
        if (const Json* v = member(*disp, "override_below_width"); v && v->kind == Json::Kind::Number) {
            int w = (int)v->number;
            if (w >= 0 && w <= 4096) p->logical_override_below_width = w;
        } else if (const Json* v2 = member(*disp, "logical_override_below_width");
                   v2 && v2->kind == Json::Kind::Number) {
            int w = (int)v2->number;
            if (w >= 0 && w <= 4096) p->logical_override_below_width = w;
        }
        if (const Json* v = member(*disp, "refresh_hz"); v && v->kind == Json::Kind::Number) {
            int hz = (int)v->number;
            if (hz >= 0 && hz <= 240) p->display_refresh_hz = hz;
        }
    }
    if (const Json* waits = member(obj, "waits"); waits && waits->kind == Json::Kind::Object) {
        read_strings(*waits, "init_strip_waits", &p->init_strip_waits);
        if (const Json* v = member(*waits, "keyguard_dismiss_attempts"); v && v->kind == Json::Kind::Number) {
            int a = (int)v->number;
            if (a >= 0 && a <= 60) p->keyguard_dismiss_attempts = a;
        }
        if (const Json* v = member(*waits, "keyguard_dismiss_interval_ms"); v && v->kind == Json::Kind::Number) {
            int ms = (int)v->number;
            if (ms >= 0 && ms <= 60000) p->keyguard_dismiss_interval_ms = ms;
        }
    }
    if (const Json* strat = member(obj, "strategy"); strat && strat->kind == Json::Kind::Object) {
        if (const Json* v = member(*strat, "gralloc"); v && v->kind == Json::Kind::String)
            p->strategy_gralloc = v->str;
        if (const Json* v = member(*strat, "allocator"); v && v->kind == Json::Kind::String)
            p->strategy_allocator = v->str;
        if (const Json* v = member(*strat, "audio"); v && v->kind == Json::Kind::String)
            p->strategy_audio = v->str;
    }
    // Also accept nested "vendor" / "hal" metadata objects.
    if (const Json* vendor = member(obj, "vendor"); vendor && vendor->kind == Json::Kind::Object) {
        if (const Json* vp = member(*vendor, "profile"); vp && vp->kind == Json::Kind::String)
            p->vendor_profile = vp->str;
        if (const Json* sdk_v = member(*vendor, "target_sdk"); sdk_v && sdk_v->kind == Json::Kind::Number) {
            int sdk = (int)sdk_v->number;
            if (sdk >= 0 && sdk <= 99) p->target_sdk = sdk;
        }
        read_strings(*vendor, "hal_adapters", &p->hal_adapters);
    }
    if (const Json* hal = member(obj, "hal"); hal) {
        if (hal->kind == Json::Kind::Array) {
            p->hal_adapters.clear();
            for (const auto& item : hal->array)
                if (item.kind == Json::Kind::String) p->hal_adapters.push_back(item.str);
        } else if (hal->kind == Json::Kind::Object) {
            read_strings(*hal, "adapters", &p->hal_adapters);
        }
    }
    read_strings(obj, "disable_packages", &p->disable_packages);
    read_strings(obj, "init_strip_waits", &p->init_strip_waits);
    read_strings(obj, "init_disable_services", &p->init_disable_services);
    read_strings(obj, "init_props", &p->init_props);
    read_strings(obj, "remove_features", &p->remove_features);
}

bool has_match(const Json& obj, const std::string& build_prop) {
    const Json* m = member(obj, "match");
    if (!m || m->kind != Json::Kind::Array) return false;
    for (const auto& item : m->array) {
        if (item.kind == Json::Kind::String && !item.str.empty() &&
            build_prop.find(item.str) != std::string::npos)
            return true;
    }
    return false;
}

} // namespace

RomProfile load_rom_profile(const std::string& profiles_path,
                            const std::string& guest_build_prop,
                            const std::string& debug_override_path) {
    RomProfile profile;
    std::optional<Json> root;
    if (!profiles_path.empty()) {
        if (auto text = read_file(profiles_path)) {
            Parser parser(*text);
            root = parser.parse();
        }
    }
    if (root && root->kind == Json::Kind::Object) {
        const Json* profiles = member(*root, "profiles");
        if (profiles && profiles->kind == Json::Kind::Object) {
            const Json* fallback = nullptr;
            const Json* selected = nullptr;
            for (const auto& kv : profiles->object) {
                if (kv.second.kind != Json::Kind::Object) continue;
                if (kv.first == "default") fallback = &kv.second;
                if (!selected && has_match(kv.second, guest_build_prop)) {
                    selected = &kv.second;
                    profile.name = kv.first;
                }
            }
            if (fallback) apply_object(*fallback, &profile, false);
            if (selected && selected != fallback) {
                apply_object(*selected, &profile, false);
            } else if (fallback) {
                profile.name = "default";
            } else {
                apply_object(*profiles, &profile, false); // single-profile debug override fallback
            }
        }
    }
    if (!debug_override_path.empty()) {
        if (auto text = read_file(debug_override_path)) {
            Parser parser(*text);
            if (auto override_obj = parser.parse();
                override_obj && override_obj->kind == Json::Kind::Object) {
                apply_object(*override_obj, &profile, true);
            }
        }
    }
    return profile;
}

bool apply_init_wait_strips(const std::string& init_rc_path,
                            const RomProfile& profile,
                            std::string* error) {
    if (profile.init_strip_waits.empty()) return true;
    auto text = read_file(init_rc_path);
    if (!text) return true;
    std::string out;
    out.reserve(text->size() + 64);
    bool changed = false;
    size_t pos = 0;
    while (pos < text->size()) {
        size_t nl = text->find('\n', pos);
        std::string line = text->substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == 'w' &&
            line.compare(first, 13, "wait_for_prop") == 0 &&
            first + 13 < line.size() && (line[first + 13] == ' ' || line[first + 13] == '\t')) {
            size_t p = first + 13;
            while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
            size_t e = p;
            while (e < line.size() && line[e] != ' ' && line[e] != '\t' && line[e] != '\r') ++e;
            const std::string prop = line.substr(p, e - p);
            for (const auto& strip : profile.init_strip_waits) {
                if (prop == strip) {
                    line.insert(first, "# ");
                    changed = true;
                    break;
                }
            }
        }
        out += line;
        if (nl == std::string::npos) break;
        out += '\n';
        pos = nl + 1;
    }
    if (!changed) return true;
    if (!write_file_atomic(init_rc_path, out, 0644)) {
        if (error) *error = "could not rewrite " + init_rc_path;
        return false;
    }
    chmod(init_rc_path.c_str(), 0644);
    return true;
}

namespace {

bool ends_with(const std::string& s, const char* suffix) {
    const size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool walk_rc_dir(const std::string& dir, const RomProfile& profile, int depth, std::string* error) {
    if (depth > 8) return true;
    DIR* d = opendir(dir.c_str());
    if (!d) return true;
    bool ok = true;
    while (struct dirent* e = readdir(d)) {
        if (std::strcmp(e->d_name, ".") == 0 || std::strcmp(e->d_name, "..") == 0) continue;
        const std::string path = dir + "/" + e->d_name;
        struct stat st{};
        if (lstat(path.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!walk_rc_dir(path, profile, depth + 1, error)) { ok = false; break; }
        } else if (S_ISREG(st.st_mode) && ends_with(path, ".rc")) {
            if (!apply_init_wait_strips(path, profile, error)) { ok = false; break; }
        }
    }
    closedir(d);
    return ok;
}

} // namespace

bool apply_init_wait_strips_rootfs(const std::string& rootfs,
                                   const RomProfile& profile,
                                   std::string* error) {
    if (profile.init_strip_waits.empty()) return true;
    for (const char* rel : {"/system/etc/init", "/system_ext/etc/init",
                            "/product/etc/init", "/vendor/etc/init",
                            "/odm/etc/init", "/vendor/etc/init/hw"}) {
        if (!walk_rc_dir(rootfs + rel, profile, 0, error)) return false;
    }
    return true;
}

} // namespace vine::rootless
