#include "radio_state.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>

#include <fcntl.h>
#include <strings.h>
#include <unistd.h>

namespace vine::radio {
namespace {

constexpr size_t kMaxDialLen = 64;
constexpr size_t kIccidLen = 19;
constexpr size_t kImsiLen = 15;

// 3GPP TS 31.102 file ids.
constexpr int32_t EF_ICCID = 0x2FE2;
constexpr int32_t EF_SPN = 0x6F46;
constexpr int32_t EF_AD = 0x6FAD;

// 3GPP TS 27.007 +CRSM command values.
constexpr int32_t COMMAND_READ_BINARY = 0xB0;
constexpr int32_t COMMAND_GET_RESPONSE = 0xC0;

bool all_digits(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool is_numeric_operator(const std::string& s) {
    return (s.size() == 5 || s.size() == 6) && all_digits(s);
}

char luhn_digit(const std::string& body) {
    int sum = 0;
    bool twice = true;
    for (auto it = body.rbegin(); it != body.rend(); ++it, twice = !twice) {
        int d = *it - '0';
        if (twice && (d *= 2) > 9) d -= 9;
        sum += d;
    }
    return static_cast<char>('0' + (10 - sum % 10) % 10);
}

uint64_t fnv1a(const std::string& s) {
    uint64_t h = 14695981039346656037ull;
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}

std::string derived_digits(const std::string& seed, size_t count) {
    std::string out;
    for (int round = 0; out.size() < count; ++round) {
        char buf[24];
        snprintf(buf, sizeof buf, "%018llu",
                 static_cast<unsigned long long>(fnv1a(seed + "#" + std::to_string(round)) %
                                                 1000000000000000000ull));
        out += buf;
    }
    out.resize(count);
    return out;
}

std::string to_hex(const std::vector<uint8_t>& bytes) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (uint8_t b : bytes) {
        out += kHex[b >> 4];
        out += kHex[b & 0xF];
    }
    return out;
}

void append_utf8(std::string* out, unsigned cp) {
    if (cp < 0x80) {
        *out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        *out += static_cast<char>(0xC0 | (cp >> 6));
        *out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        *out += static_cast<char>(0xE0 | (cp >> 12));
        *out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        *out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Reads the string literal at json[i] (the opening quote); returns the index
// after the closing quote, or npos.
size_t read_string(const std::string& json, size_t i, std::string* out) {
    for (++i; i < json.size(); ++i) {
        char c = json[i];
        if (c == '"') return i + 1;
        if (c != '\\') {
            if (out) *out += c;
            continue;
        }
        if (++i >= json.size()) return std::string::npos;
        c = json[i];
        if (c == 'u') {
            unsigned cp = 0;
            if (i + 4 >= json.size()) return std::string::npos;
            for (int k = 0; k < 4; ++k) {
                const char h = json[++i];
                cp <<= 4;
                if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
                else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
                else return std::string::npos;
            }
            // Surrogates only encode emoji and the like here; drop them rather
            // than emit invalid UTF-8.
            if (out && (cp < 0xD800 || cp > 0xDFFF)) append_utf8(out, cp);
        } else if (out) {
            switch (c) {
                case 'n': *out += '\n'; break;
                case 't': *out += '\t'; break;
                case 'r': *out += '\r'; break;
                case 'b': *out += '\b'; break;
                case 'f': *out += '\f'; break;
                default: *out += c;
            }
        }
    }
    return std::string::npos;
}

}  // namespace

std::optional<std::string> json_value(const std::string& json, const std::string& key) {
    int depth = 0;
    for (size_t i = 0; i < json.size();) {
        const char c = json[i];
        if (c == '{' || c == '[') {
            ++depth;
            ++i;
        } else if (c == '}' || c == ']') {
            --depth;
            ++i;
        } else if (c == '"') {
            std::string name;
            i = read_string(json, i, &name);
            if (i == std::string::npos) return std::nullopt;
            size_t v = json.find_first_not_of(" \t\r\n", i);
            if (v == std::string::npos || json[v] != ':') continue;  // a value, not a key
            v = json.find_first_not_of(" \t\r\n", v + 1);
            if (v == std::string::npos) return std::nullopt;
            i = v;
            if (depth != 1 || name != key) {
                if (json[v] == '"') i = read_string(json, v, nullptr);
                if (i == std::string::npos) return std::nullopt;
                continue;
            }
            std::string value;
            if (json[v] == '"') {
                if (read_string(json, v, &value) == std::string::npos) return std::nullopt;
                return value;
            }
            const size_t end = json.find_first_of(",} \t\r\n", v);
            if (end == std::string::npos) return std::nullopt;
            return json.substr(v, end - v);
        } else {
            ++i;
        }
    }
    return std::nullopt;
}

SimState parse_sim_state(const std::string& name) {
    if (name == "READY" || name == "LOADED") return SimState::Ready;
    // The guest cannot unlock the host SIM: reporting the lock would only put
    // up a PIN screen that no PIN satisfies.
    if (name == "NOT_READY" || name == "PIN_REQUIRED" || name == "PUK_REQUIRED" ||
        name == "NETWORK_LOCKED")
        return SimState::NotReady;
    if (name == "CARD_IO_ERROR" || name == "PERM_DISABLED") return SimState::Error;
    if (name == "CARD_RESTRICTED") return SimState::Restricted;
    return SimState::Absent;
}

std::optional<HostTelephony> parse_host_telephony(const std::string& json) {
    const auto sim = json_value(json, "sim_state_name");
    if (!sim) return std::nullopt;
    auto text = [&](const char* key) { return json_value(json, key).value_or(""); };
    HostTelephony h;
    h.sim = parse_sim_state(*sim);
    h.sim_numeric = text("sim_operator_numeric");
    if (!is_numeric_operator(h.sim_numeric)) {
        // READY precedes the operator while the host SIM loads. The operator
        // seeds the ICCID, so without it a throwaway subscription would appear.
        h.sim_numeric.clear();
        if (h.sim == SimState::Ready) h.sim = SimState::NotReady;
    }
    h.sim_name = text("sim_operator_name");
    h.network_numeric = text("network_operator_numeric");
    if (!is_numeric_operator(h.network_numeric)) h.network_numeric.clear();
    h.network_name = text("network_operator_name");
    h.roaming = text("is_network_roaming") == "true";
    return h;
}

bool is_valid_imei(const std::string& imei) {
    return imei.size() == 15 && all_digits(imei) && luhn_digit(imei.substr(0, 14)) == imei[14];
}

std::string derive_iccid(const std::string& imei, const std::string& sim_numeric) {
    const std::string body =
            "89" + derived_digits("iccid:" + imei + ":" + sim_numeric,
                                  kIccidLen - 3);
    return body + luhn_digit(body);
}

std::string derive_imsi(const std::string& imei, const std::string& sim_numeric) {
    return sim_numeric +
           derived_digits("imsi:" + imei + ":" + sim_numeric, kImsiLen - sim_numeric.size());
}

std::optional<std::vector<uint8_t>> read_sim_file(int32_t file_id, const std::string& imei,
                                                  const HostTelephony& host) {
    switch (file_id) {
        case EF_ICCID: {
            // Swapped-nibble BCD, 10 bytes, padded with F.
            std::string digits = derive_iccid(imei, host.sim_numeric);
            digits.resize(20, 'F');
            std::vector<uint8_t> out;
            for (size_t i = 0; i < digits.size(); i += 2) {
                auto nibble = [](char c) { return c == 'F' ? 0xF : c - '0'; };
                out.push_back(static_cast<uint8_t>(nibble(digits[i + 1]) << 4 | nibble(digits[i])));
            }
            return out;
        }
        case EF_AD:
            // Byte 4 is the MNC length; without it the framework guesses.
            return std::vector<uint8_t>{
                    0, 0, 0,
                    static_cast<uint8_t>(host.sim_numeric.size() - 3)};
        case EF_SPN: {
            // Display condition + 16 bytes of GSM 7-bit text, which equals
            // ASCII for these characters only.
            if (host.sim_name.empty()) return std::nullopt;
            std::vector<uint8_t> out{0x00};
            for (unsigned char c : host.sim_name) {
                if (!isalnum(c) && !strchr(" !#%&'()*+,-./:;<=>?", c)) return std::nullopt;
                if (out.size() < 17) out.push_back(c);
            }
            out.resize(17, 0xFF);
            return out;
        }
        default:
            return std::nullopt;
    }
}

SimIo sim_io(int32_t command, int32_t file_id, int32_t p1, int32_t p2, int32_t p3,
             const std::string& imei, const HostTelephony& host) {
    if (host.sim != SimState::Ready) return {0x6F, 0x00, ""};
    if (command != COMMAND_GET_RESPONSE && command != COMMAND_READ_BINARY)
        return {0x6D, 0x00, ""};  // instruction not supported
    const auto file = read_sim_file(file_id, imei, host);
    if (!file) return {0x94, 0x04, ""};  // IccIoResult maps this to IccFileNotFound
    if (command == COMMAND_GET_RESPONSE) {
        // TS 51.011 9.2.1 layout, as parsed by IccFileHandler: size at 2..3,
        // id at 4..5, type 4 (EF) at 6, structure 0 (transparent) at 13.
        std::vector<uint8_t> r(15, 0);
        r[2] = static_cast<uint8_t>(file->size() >> 8);
        r[3] = static_cast<uint8_t>(file->size());
        r[4] = static_cast<uint8_t>(file_id >> 8);
        r[5] = static_cast<uint8_t>(file_id);
        r[6] = 4;
        r[11] = 1;
        r[12] = 2;
        return {0x90, 0x00, to_hex(r)};
    }
    const size_t offset = static_cast<size_t>((p1 & 0x7F) << 8 | (p2 & 0xFF));
    if (offset > file->size()) return {0x6B, 0x00, ""};  // offset outside the EF
    const size_t want = p3 <= 0 ? file->size() : static_cast<size_t>(p3);
    const size_t len = std::min(want, file->size() - offset);
    const auto begin = file->begin() + static_cast<std::ptrdiff_t>(offset);
    return {0x90, 0x00, to_hex({begin, begin + static_cast<std::ptrdiff_t>(len)})};
}

std::optional<std::string> normalize_dial_number(const std::string& raw) {
    auto trim = [](const std::string& s) {
        const char* ws = " \t\r\n\v\f";
        const size_t a = s.find_first_not_of(ws);
        return a == std::string::npos ? std::string()
                                      : s.substr(a, s.find_last_not_of(ws) - a + 1);
    };
    std::string s = trim(raw);
    if (strncasecmp(s.c_str(), "tel:", 4) == 0) s = trim(s.substr(4));
    if (s.empty() || s.size() > kMaxDialLen) return std::nullopt;
    bool dialable = false;
    for (char c : s) {
        if ((c >= '0' && c <= '9') || c == '*' || c == '#') dialable = true;
        else if (!strchr("+,;-() ", c) || c == '\0') return std::nullopt;
    }
    if (!dialable) return std::nullopt;
    return s;
}

bool write_dial_request(const std::string& state_dir, const std::string& raw,
                        std::string* error) {
    const auto number = normalize_dial_number(raw);
    if (!number) {
        *error = "invalid number";
        return false;
    }
    static std::atomic<unsigned long> seq{0};
    const std::string tmp = state_dir + "/.dial.req.tmp." + std::to_string(getpid()) + "." +
                            std::to_string(++seq);
    const std::string dst = state_dir + "/dial.req";
    auto fail = [&](const char* what) {
        *error = std::string(what) + ": " + strerror(errno);
        unlink(tmp.c_str());
        return false;
    };
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) return fail("open");
    const std::string line = *number + "\n";
    for (size_t off = 0; off < line.size();) {
        const ssize_t n = write(fd, line.data() + off, line.size() - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            fail("write");
            close(fd);
            return false;
        }
        off += static_cast<size_t>(n);
    }
    if (fsync(fd) != 0) {
        fail("fsync");
        close(fd);
        return false;
    }
    if (close(fd) != 0) return fail("close");
    if (rename(tmp.c_str(), dst.c_str()) != 0) return fail("rename");
    return true;
}

}  // namespace vine::radio
