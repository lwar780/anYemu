#include "rootless_patchpacks.h"

#include "../utils/vine_utils.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace vine::rootless {

namespace {

// Minimal strict JSON parser, matching the one rootless_profile.cpp uses.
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

bool check_keys(const Json& obj, std::initializer_list<const char*> allowed,
                std::string* why) {
    if (obj.kind != Json::Kind::Object) {
        *why = "expected object";
        return false;
    }
    for (const auto& kv : obj.object) {
        bool ok = false;
        for (const char* a : allowed)
            if (kv.first == a) { ok = true; break; }
        if (!ok) {
            *why = "unknown key \"" + kv.first + "\"";
            return false;
        }
    }
    return true;
}

bool required_string(const Json& obj, const char* key, std::string* out,
                     std::string* why, bool allow_empty = false) {
    const Json* v = member(obj, key);
    if (!v) {
        *why = std::string("missing key \"") + key + "\"";
        return false;
    }
    if (v->kind != Json::Kind::String) {
        *why = std::string("\"") + key + "\" must be a string";
        return false;
    }
    if (!allow_empty && v->str.empty()) {
        *why = std::string("\"") + key + "\" must not be empty";
        return false;
    }
    *out = v->str;
    return true;
}

bool optional_string(const Json& obj, const char* key, std::string* out,
                     std::string* why) {
    const Json* v = member(obj, key);
    if (!v) return true;
    if (v->kind != Json::Kind::String) {
        *why = std::string("\"") + key + "\" must be a string";
        return false;
    }
    *out = v->str;
    return true;
}

bool int_value(const Json& v, int* out, const char* what, std::string* why) {
    if (v.kind != Json::Kind::Number || v.number < 0 ||
        v.number != std::floor(v.number) || v.number > 2147483647.0) {
        *why = std::string("\"") + what + "\" must be a non-negative integer";
        return false;
    }
    *out = static_cast<int>(v.number);
    return true;
}

bool parse_hex_bytes(const std::string& in, std::string* out, std::string* why) {
    std::string s;
    for (char c : in)
        if (!std::isspace(static_cast<unsigned char>(c))) s.push_back(c);
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s.erase(0, 2);
    if (s.empty()) {
        *why = "hex byte string must not be empty";
        return false;
    }
    if (s.size() % 2 != 0) {
        *why = "hex byte string must have an even number of digits";
        return false;
    }
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::string bytes;
    bytes.reserve(s.size() / 2);
    for (size_t i = 0; i < s.size(); i += 2) {
        const int hi = nibble(s[i]), lo = nibble(s[i + 1]);
        if (hi < 0 || lo < 0) {
            *why = "hex byte string contains a non-hex character";
            return false;
        }
        bytes.push_back(static_cast<char>((hi << 4) | lo));
    }
    *out = std::move(bytes);
    return true;
}

bool parse_offset(const Json& v, uint64_t* out, std::string* why) {
    if (v.kind == Json::Kind::Number) {
        if (v.number < 0 || v.number != std::floor(v.number) || v.number > 9.0e15) {
            *why = "\"offset\" must be a non-negative integer";
            return false;
        }
        *out = static_cast<uint64_t>(v.number);
        return true;
    }
    if (v.kind == Json::Kind::String) {
        std::string s = v.str;
        if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) {
            *why = "\"offset\" string must start with 0x";
            return false;
        }
        uint64_t value = 0;
        for (size_t i = 2; i < s.size(); ++i) {
            const char c = s[i];
            uint64_t digit = 0;
            if (c >= '0' && c <= '9') digit = static_cast<uint64_t>(c - '0');
            else if (c >= 'a' && c <= 'f') digit = static_cast<uint64_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = static_cast<uint64_t>(c - 'A' + 10);
            else {
                *why = "\"offset\" contains a non-hex character";
                return false;
            }
            if (value > (UINT64_MAX >> 4)) {
                *why = "\"offset\" overflows";
                return false;
            }
            value = (value << 4) | digit;
        }
        *out = value;
        return true;
    }
    *why = "\"offset\" must be a number or 0x-prefixed hex string";
    return false;
}

struct MatchClause {
    enum class Op { Equals, Prefix, Contains } op = Op::Equals;
    std::string prop;
    std::string value;
};

struct MatchRule {
    std::vector<MatchClause> any;
    std::vector<MatchClause> all;
};

struct PatchEntry {
    std::string id;
    std::string description;
    std::string file;
    uint64_t offset = 0;
    std::string expect;
    std::string replace;
};

struct Pack {
    std::string id;
    std::string name;
    std::string source;
    std::string signature;
    int schema = 1;
    int version = 1;
    int priority = 0;
    MatchRule match;
    std::vector<PatchEntry> patches;
};

const char* op_name(MatchClause::Op op) {
    switch (op) {
        case MatchClause::Op::Equals: return "equals";
        case MatchClause::Op::Prefix: return "prefix";
        case MatchClause::Op::Contains: return "contains";
    }
    return "?";
}

bool parse_clause(const Json& v, MatchClause* out, std::string* why) {
    if (!check_keys(v, {"prop", "equals", "prefix", "contains"}, why)) return false;
    if (!required_string(v, "prop", &out->prop, why)) return false;
    const Json* eq = member(v, "equals");
    const Json* pre = member(v, "prefix");
    const Json* con = member(v, "contains");
    const int ops = (eq ? 1 : 0) + (pre ? 1 : 0) + (con ? 1 : 0);
    if (ops != 1) {
        *why = "match clause must have exactly one of \"equals\", \"prefix\", \"contains\"";
        return false;
    }
    const Json* chosen = eq ? eq : (pre ? pre : con);
    if (chosen->kind != Json::Kind::String || chosen->str.empty()) {
        *why = "match clause comparison value must be a non-empty string";
        return false;
    }
    out->op = eq ? MatchClause::Op::Equals : (pre ? MatchClause::Op::Prefix : MatchClause::Op::Contains);
    out->value = chosen->str;
    return true;
}

bool parse_clause_list(const Json& obj, const char* key, std::vector<MatchClause>* out,
                       std::string* why) {
    const Json* v = member(obj, key);
    if (!v) return true;
    if (v->kind != Json::Kind::Array) {
        *why = std::string("\"") + key + "\" must be an array";
        return false;
    }
    for (const auto& item : v->array) {
        MatchClause clause;
        if (!parse_clause(item, &clause, why)) return false;
        out->push_back(std::move(clause));
    }
    return true;
}

bool parse_match(const Json& obj, MatchRule* out, std::string* why) {
    if (!check_keys(obj, {"any", "all"}, why)) return false;
    if (!parse_clause_list(obj, "any", &out->any, why)) return false;
    if (!parse_clause_list(obj, "all", &out->all, why)) return false;
    if (out->any.empty() && out->all.empty()) {
        *why = "\"match\" needs a non-empty \"any\" or \"all\" array";
        return false;
    }
    return true;
}

bool valid_pack_id(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool valid_guest_path(const std::string& path) {
    if (path.empty() || path[0] != '/' || path.back() == '/') return false;
    for (char c : path) {
        if (static_cast<unsigned char>(c) < 0x20 || c == '\\') return false;
    }
    size_t pos = 0;
    while (pos < path.size()) {
        size_t next = path.find('/', pos + 1);
        if (next == std::string::npos) next = path.size();
        const std::string part = path.substr(pos + 1, next - pos - 1);
        if (part.empty() || part == "." || part == "..") return false;
        pos = next;
    }
    return true;
}

std::optional<Pack> validate_pack(const Json& root, const std::string& source,
                                  std::string* why) {
    if (!check_keys(root, {"schema", "id", "name", "description", "version",
                           "signature", "match", "patches"}, why))
        return std::nullopt;
    Pack pack;
    pack.source = source;

    const Json* schema = member(root, "schema");
    if (!schema) {
        *why = "missing key \"schema\"";
        return std::nullopt;
    }
    if (!int_value(*schema, &pack.schema, "schema", why)) return std::nullopt;
    if (pack.schema != 1) {
        *why = "unsupported pack schema " + std::to_string(pack.schema);
        return std::nullopt;
    }

    if (!required_string(root, "id", &pack.id, why)) return std::nullopt;
    if (!valid_pack_id(pack.id)) {
        *why = "\"id\" must be 1-64 chars of [A-Za-z0-9._-]";
        return std::nullopt;
    }
    if (!optional_string(root, "name", &pack.name, why)) return std::nullopt;
    if (const Json* desc = member(root, "description"); desc && desc->kind != Json::Kind::String) {
        *why = "\"description\" must be a string";
        return std::nullopt;
    }
    const Json* version = member(root, "version");
    if (!version) {
        *why = "missing key \"version\"";
        return std::nullopt;
    }
    if (!int_value(*version, &pack.version, "version", why)) return std::nullopt;
    if (pack.version < 1) {
        *why = "\"version\" must be >= 1";
        return std::nullopt;
    }
    if (!optional_string(root, "signature", &pack.signature, why)) return std::nullopt;

    const Json* match = member(root, "match");
    if (!match) {
        *why = "missing key \"match\"";
        return std::nullopt;
    }
    if (!parse_match(*match, &pack.match, why)) return std::nullopt;

    const Json* patches = member(root, "patches");
    if (!patches || patches->kind != Json::Kind::Array || patches->array.empty()) {
        *why = "\"patches\" must be a non-empty array";
        return std::nullopt;
    }
    std::set<std::string> ids;
    for (const auto& item : patches->array) {
        if (!check_keys(item, {"id", "description", "file", "offset", "expect", "replace"}, why))
            return std::nullopt;
        PatchEntry entry;
        if (!required_string(item, "id", &entry.id, why)) return std::nullopt;
        if (!ids.insert(entry.id).second) {
            *why = "duplicate patch id \"" + entry.id + "\"";
            return std::nullopt;
        }
        if (!required_string(item, "description", &entry.description, why)) return std::nullopt;
        if (!required_string(item, "file", &entry.file, why)) return std::nullopt;
        if (!valid_guest_path(entry.file)) {
            *why = "\"file\" must be a guest-absolute path without . or .. components";
            return std::nullopt;
        }
        const Json* offset = member(item, "offset");
        if (!offset) {
            *why = "patch \"" + entry.id + "\" is missing \"offset\"";
            return std::nullopt;
        }
        std::string detail;
        if (!parse_offset(*offset, &entry.offset, &detail)) {
            *why = "patch \"" + entry.id + "\": " + detail;
            return std::nullopt;
        }
        std::string expect_hex, replace_hex;
        if (!required_string(item, "expect", &expect_hex, why)) return std::nullopt;
        if (!required_string(item, "replace", &replace_hex, why)) return std::nullopt;
        if (!parse_hex_bytes(expect_hex, &entry.expect, &detail)) {
            *why = "patch \"" + entry.id + "\" expect: " + detail;
            return std::nullopt;
        }
        if (!parse_hex_bytes(replace_hex, &entry.replace, &detail)) {
            *why = "patch \"" + entry.id + "\" replace: " + detail;
            return std::nullopt;
        }
        if (entry.expect.size() != entry.replace.size()) {
            *why = "patch \"" + entry.id + "\": expect and replace must be the same length";
            return std::nullopt;
        }
        pack.patches.push_back(std::move(entry));
    }
    return pack;
}

void trim_ws(std::string* s) {
    size_t begin = 0;
    while (begin < s->size() && std::isspace(static_cast<unsigned char>((*s)[begin]))) ++begin;
    size_t end = s->size();
    while (end > begin && std::isspace(static_cast<unsigned char>((*s)[end - 1]))) --end;
    *s = s->substr(begin, end - begin);
}

std::map<std::string, std::string> parse_props(const std::string& text) {
    std::map<std::string, std::string> props;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        const std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        std::string trimmed = line;
        trim_ws(&trimmed);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        const size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimmed.substr(0, eq);
        std::string value = trimmed.substr(eq + 1);
        trim_ws(&key);
        trim_ws(&value);
        if (!key.empty()) props[key] = value;
    }
    return props;
}

bool clause_matches(const MatchClause& c, const std::map<std::string, std::string>& props,
                    std::string* detail) {
    const auto it = props.find(c.prop);
    if (it == props.end()) return false;
    const std::string& v = it->second;
    bool ok = false;
    switch (c.op) {
        case MatchClause::Op::Equals: ok = v == c.value; break;
        case MatchClause::Op::Prefix: ok = v.rfind(c.value, 0) == 0; break;
        case MatchClause::Op::Contains: ok = v.find(c.value) != std::string::npos; break;
    }
    if (ok && detail) {
        *detail = c.prop + " " + op_name(c.op) + " \"" + c.value + "\"";
    }
    return ok;
}

bool pack_matches(const Pack& pack, const std::map<std::string, std::string>& props,
                  std::string* reason) {
    std::string all_detail;
    for (const auto& c : pack.match.all) {
        std::string detail;
        if (!clause_matches(c, props, &detail)) return false;
        if (!all_detail.empty()) all_detail += "; ";
        all_detail += detail;
    }
    std::string any_detail;
    if (!pack.match.any.empty()) {
        bool found = false;
        for (const auto& c : pack.match.any) {
            std::string detail;
            if (clause_matches(c, props, &detail)) {
                found = true;
                any_detail = detail;
                break;
            }
        }
        if (!found) return false;
    }
    if (!all_detail.empty() && !any_detail.empty()) *reason = "all: " + all_detail + "; any: " + any_detail;
    else if (!all_detail.empty()) *reason = "all: " + all_detail;
    else *reason = "any: " + any_detail;
    return true;
}

std::string hex_u64(uint64_t value) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    do {
        out.push_back(digits[value & 0xf]);
        value >>= 4;
    } while (value != 0);
    std::reverse(out.begin(), out.end());
    return "0x" + out;
}

std::string hex_bytes(const std::string& bytes) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (unsigned char c : bytes) {
        if (!out.empty()) out.push_back(' ');
        out.push_back(digits[c >> 4]);
        out.push_back(digits[c & 0xf]);
    }
    return out;
}

std::string json_escape(const std::string& s) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() + 8);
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
                    out += "\\u00";
                    out.push_back(digits[c >> 4]);
                    out.push_back(digits[c & 0xf]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

void load_packs_from_dir(const std::string& dir, int priority,
                         std::vector<Pack>* packs, std::map<std::string, size_t>* index,
                         std::vector<std::string>* errors) {
    if (dir.empty()) return;
    DIR* d = opendir(dir.c_str());
    if (!d) {
        if (errno != ENOENT && errno != ENOTDIR) {
            errors->push_back(dir + ": " + strerror(errno));
        }
        return;
    }
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.size() <= 5 || name.compare(name.size() - 5, 5, ".json") != 0) continue;
        if (!is_regular_file(dir + "/" + name)) continue;
        names.push_back(name);
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const auto& name : names) {
        const std::string path = dir + "/" + name;
        const auto text = read_file(path);
        if (!text) {
            errors->push_back(path + ": could not read file");
            continue;
        }
        Parser parser(*text);
        const auto root = parser.parse();
        if (!root) {
            errors->push_back(path + ": invalid JSON");
            continue;
        }
        std::string why;
        auto pack = validate_pack(*root, path, &why);
        if (!pack) {
            errors->push_back(path + ": " + why);
            continue;
        }
        pack->priority = priority;
        const std::string id = pack->id;
        const auto it = index->find(id);
        if (it != index->end()) {
            if ((*packs)[it->second].priority == priority) {
                errors->push_back(path + ": duplicate pack id \"" + id + "\"");
                continue;
            }
            (*packs)[it->second] = std::move(*pack);
        } else {
            (*index)[id] = packs->size();
            packs->push_back(std::move(*pack));
        }
    }
}

struct PatchOutcome {
    const PatchEntry* entry = nullptr;
    std::string status;
    std::string reason;
    std::string actual;
    std::string backup;
};

struct PackOutcome {
    Pack pack;
    bool matched = false;
    std::string match_reason;
    std::vector<PatchOutcome> patches;
};

PatchOutcome apply_one(const PatchEntry& patch, const PatchPackOptions& options) {
    PatchOutcome out;
    out.entry = &patch;
    if (options.rootfs.empty()) {
        out.status = "skipped";
        out.reason = "no-rootfs";
        return out;
    }
    const std::string path = options.rootfs + patch.file;
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) {
        out.status = "skipped";
        out.reason = "file-missing";
        return out;
    }
    if (!S_ISREG(st.st_mode)) {
        out.status = "skipped";
        out.reason = "not-regular-file";
        return out;
    }
    const auto bytes = read_file(path);
    if (!bytes) {
        out.status = "skipped";
        out.reason = "unreadable";
        return out;
    }
    const size_t n = patch.expect.size();
    if (patch.offset > bytes->size() ||
        n > bytes->size() - static_cast<size_t>(patch.offset)) {
        out.status = "skipped";
        out.reason = "out-of-range";
        return out;
    }
    const size_t off = static_cast<size_t>(patch.offset);
    if (bytes->compare(off, n, patch.replace) == 0) {
        out.status = "already-applied";
        out.reason = "replacement already present";
        return out;
    }
    if (bytes->compare(off, n, patch.expect) != 0) {
        out.status = "skipped";
        out.reason = "expect-mismatch";
        out.actual = hex_bytes(bytes->substr(off, n));
        return out;
    }
    const mode_t mode = st.st_mode & 0777;
    if (!options.backup_dir.empty()) {
        std::string rel = patch.file;
        while (!rel.empty() && rel[0] == '/') rel.erase(0, 1);
        const std::string backup = options.backup_dir + "/" + rel;
        if (!path_exists(backup)) {
            const size_t slash = backup.find_last_of('/');
            if (slash != std::string::npos) mkdirs(backup.substr(0, slash));
            (void)write_file_atomic(backup, *bytes, mode);
            (void)chmod(backup.c_str(), mode);
        }
        if (path_exists(backup)) out.backup = backup;
    }
    std::string patched = *bytes;
    patched.replace(off, n, patch.replace);
    if (!write_file_atomic(path, patched, mode) || chmod(path.c_str(), mode) != 0) {
        out.status = "skipped";
        out.reason = "write-failed";
        return out;
    }
    out.status = "applied";
    out.reason = "expect matched";
    return out;
}

std::string build_report(const std::vector<PackOutcome>& outcomes,
                         const std::vector<std::string>& matched_ids,
                         const std::vector<std::string>& errors,
                         const PatchPackSummary& summary) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"schema\": 1,\n";
    out << "  \"matched_packs\": [";
    for (size_t i = 0; i < matched_ids.size(); ++i) {
        if (i) out << ", ";
        out << "\"" << json_escape(matched_ids[i]) << "\"";
    }
    out << "],\n";
    out << "  \"packs\": [\n";
    for (size_t i = 0; i < outcomes.size(); ++i) {
        const PackOutcome& po = outcomes[i];
        out << "    {\n";
        out << "      \"id\": \"" << json_escape(po.pack.id) << "\",\n";
        out << "      \"version\": " << po.pack.version << ",\n";
        out << "      \"source\": \"" << json_escape(po.pack.source) << "\",\n";
        out << "      \"matched\": " << (po.matched ? "true" : "false") << ",\n";
        out << "      \"match_reason\": \"" << json_escape(po.match_reason) << "\",\n";
        out << "      \"patches\": [";
        if (!po.patches.empty()) out << "\n";
        for (size_t j = 0; j < po.patches.size(); ++j) {
            const PatchOutcome& r = po.patches[j];
            out << "        {\n";
            out << "          \"id\": \"" << json_escape(r.entry->id) << "\",\n";
            out << "          \"file\": \"" << json_escape(r.entry->file) << "\",\n";
            out << "          \"offset\": \"" << hex_u64(r.entry->offset) << "\",\n";
            out << "          \"status\": \"" << json_escape(r.status) << "\",\n";
            out << "          \"reason\": \"" << json_escape(r.reason) << "\"";
            if (!r.actual.empty()) out << ",\n          \"actual\": \"" << json_escape(r.actual) << "\"";
            if (!r.backup.empty()) out << ",\n          \"backup\": \"" << json_escape(r.backup) << "\"";
            out << "\n        }" << (j + 1 < po.patches.size() ? "," : "") << "\n";
        }
        if (!po.patches.empty()) out << "      ";
        out << "]\n";
        out << "    }" << (i + 1 < outcomes.size() ? "," : "") << "\n";
    }
    out << "  ],\n";
    out << "  \"errors\": [";
    for (size_t i = 0; i < errors.size(); ++i) {
        if (i) out << ", ";
        out << "\"" << json_escape(errors[i]) << "\"";
    }
    out << "],\n";
    out << "  \"summary\": {\n";
    out << "    \"loaded\": " << summary.packs_loaded << ",\n";
    out << "    \"matched\": " << summary.packs_matched << ",\n";
    out << "    \"applied\": " << summary.applied << ",\n";
    out << "    \"already_applied\": " << summary.already_applied << ",\n";
    out << "    \"skipped\": " << summary.skipped << ",\n";
    out << "    \"errors\": " << summary.errors << "\n";
    out << "  }\n";
    out << "}\n";
    return out.str();
}

} // namespace

PatchPackSummary apply_patch_packs(const PatchPackOptions& options,
                                   const std::string& guest_build_prop) {
    PatchPackSummary summary;
    std::vector<std::string> errors;
    std::vector<Pack> packs;
    std::map<std::string, size_t> pack_index;
    load_packs_from_dir(options.bundled_dir, 0, &packs, &pack_index, &errors);
    load_packs_from_dir(options.user_dir, 1, &packs, &pack_index, &errors);
    summary.packs_loaded = static_cast<int>(packs.size());
    summary.errors = static_cast<int>(errors.size());

    const auto props = parse_props(guest_build_prop);
    std::vector<PackOutcome> outcomes;
    std::vector<std::string> matched_ids;
    outcomes.reserve(packs.size());
    for (const auto& pack : packs) {
        PackOutcome outcome;
        outcome.pack = pack;
        outcome.match_reason.clear();
        outcome.matched = pack_matches(pack, props, &outcome.match_reason);
        if (outcome.matched) {
            matched_ids.push_back(pack.id);
            ++summary.packs_matched;
            for (const auto& patch : pack.patches) {
                PatchOutcome result = apply_one(patch, options);
                if (result.status == "applied") ++summary.applied;
                else if (result.status == "already-applied") ++summary.already_applied;
                else ++summary.skipped;
                outcome.patches.push_back(std::move(result));
            }
        }
        outcomes.push_back(std::move(outcome));
    }

    if (!options.report_path.empty()) {
        const size_t slash = options.report_path.find_last_of('/');
        if (slash != std::string::npos) (void)mkdirs(options.report_path.substr(0, slash));
        const std::string report =
            build_report(outcomes, matched_ids, errors, summary);
        if (!write_file_atomic(options.report_path, report, 0644)) {
            fprintf(stderr, "[patch-packs] warning: could not write report %s\n",
                    options.report_path.c_str());
        }
    }

    for (const auto& err : errors) {
        fprintf(stderr, "[patch-packs] error: %s\n", err.c_str());
    }
    std::string matched;
    for (size_t i = 0; i < matched_ids.size(); ++i) {
        if (i) matched += ",";
        matched += matched_ids[i];
    }
    if (matched.empty()) matched = "-";
    fprintf(stderr,
            "[patch-packs] loaded=%d matched=%s applied=%d already-applied=%d skipped=%d errors=%d\n",
            summary.packs_loaded, matched.c_str(), summary.applied,
            summary.already_applied, summary.skipped, summary.errors);
    return summary;
}

} // namespace vine::rootless
