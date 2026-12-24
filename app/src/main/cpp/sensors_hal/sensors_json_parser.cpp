#include "sensors_json_parser.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace vine::sensors {
namespace {

const char* const kTrackedKeys[] = {
    "accelerometer",
    "gyroscope",
    "magnetic_field",
    "light",
    "proximity",
    "rotation_vector",
};

void skip_ws(const char*& p) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
}

std::string find_object_slice(const std::string& json, const char* key) {
    const std::string pat = std::string("\"") + key + "\"";
    size_t pos = json.find(pat);
    if (pos == std::string::npos) return {};
    const char* p = json.c_str() + pos + pat.size();
    skip_ws(p);
    if (*p != ':') return {};
    ++p;
    skip_ws(p);
    if (*p != '{') return {};

    const char* start = p;
    int depth = 0;
    bool in_str = false;
    while (*p) {
        char c = *p;
        if (in_str) {
            if (c == '\\' && p[1]) {
                p += 2;
                continue;
            }
            if (c == '"') in_str = false;
            ++p;
            continue;
        }
        if (c == '"') {
            in_str = true;
            ++p;
            continue;
        }
        if (c == '{') {
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0) {
                return std::string(start, static_cast<size_t>((p - start) + 1));
            }
        }
        ++p;
    }
    return {};
}

bool json_get_raw(const std::string& obj, const char* key, std::string& out) {
    const std::string pat = std::string("\"") + key + "\"";
    size_t pos = obj.find(pat);
    if (pos == std::string::npos) return false;
    const char* p = obj.c_str() + pos + pat.size();
    skip_ws(p);
    if (*p != ':') return false;
    ++p;
    skip_ws(p);
    if (*p == '"') {
        ++p;
        out.clear();
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) ++p;
            out.push_back(*p++);
        }
        return true;
    }
    const char* start = p;
    while (*p && *p != ',' && *p != '}' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') {
        ++p;
    }
    out.assign(start, static_cast<size_t>(p - start));
    return !out.empty();
}

std::vector<float> json_get_float_array(const std::string& obj, const char* key) {
    std::vector<float> vals;
    const std::string pat = std::string("\"") + key + "\"";
    size_t pos = obj.find(pat);
    if (pos == std::string::npos) return vals;
    const char* p = obj.c_str() + pos + pat.size();
    skip_ws(p);
    if (*p != ':') return vals;
    ++p;
    skip_ws(p);
    if (*p != '[') return vals;
    ++p;
    while (*p) {
        skip_ws(p);
        if (*p == ',') {
            ++p;
            continue;
        }
        if (*p == ']') break;
        char* end = nullptr;
        double v = std::strtod(p, &end);
        if (end == p) break;
        vals.push_back(std::isfinite(v) ? static_cast<float>(v) : 0.0f);
        p = end;
    }
    return vals;
}

}  // namespace

int32_t sensor_type_from_key(const std::string& key) {
    if (key == "accelerometer") return kSensorTypeAccelerometer;
    if (key == "magnetic_field") return kSensorTypeMagneticField;
    if (key == "gyroscope") return kSensorTypeGyroscope;
    if (key == "light") return kSensorTypeLight;
    if (key == "proximity") return kSensorTypeProximity;
    if (key == "rotation_vector") return kSensorTypeRotationVector;
    return 0;
}
const char* sensor_key_from_type(int32_t type) {
    switch (type) {
        case kSensorTypeAccelerometer: return "accelerometer";
        case kSensorTypeMagneticField: return "magnetic_field";
        case kSensorTypeGyroscope: return "gyroscope";
        case kSensorTypeLight: return "light";
        case kSensorTypeProximity: return "proximity";
        case kSensorTypeRotationVector: return "rotation_vector";
        default: return nullptr;
    }
}

int32_t sensor_handle_from_type(int32_t type) {
    // Stable positive handles 1..N matching Sensor.TYPE_*.
    return type > 0 ? type : 0;
}

bool parse_sensors_json(const std::string& json, SensorsSnapshot& out) {
    out = SensorsSnapshot{};
    std::string raw;
    if (json_get_raw(json, "timestamp_ms", raw)) {
        out.timestamp_ms = std::strtoll(raw.c_str(), nullptr, 10);
    }
    if (json_get_raw(json, "available", raw)) {
        out.available = (raw == "true");
    }
    const std::string sensors_obj = find_object_slice(json, "sensors");
    if (sensors_obj.empty()) {
        return false;
    }
    for (const char* key : kTrackedKeys) {
        const std::string entry = find_object_slice(sensors_obj, key);
        if (entry.empty()) continue;
        SensorSample s;
        s.key = key;
        s.type = sensor_type_from_key(s.key);
        s.handle = sensor_handle_from_type(s.type);
        if (json_get_raw(entry, "present", raw)) {
            s.present = (raw == "true");
        }
        if (json_get_raw(entry, "name", raw)) {
            s.name = raw;
        }
        if (json_get_raw(entry, "accuracy", raw)) {
            s.accuracy = static_cast<int32_t>(std::strtol(raw.c_str(), nullptr, 10));
        }
        if (json_get_raw(entry, "timestamp_ns", raw)) {
            s.timestamp_ns = std::strtoll(raw.c_str(), nullptr, 10);
        }
        s.values = json_get_float_array(entry, "values");
        out.sensors.push_back(std::move(s));
    }
    return true;
}

bool read_sensors_json_file(const std::string& path, SensorsSnapshot& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return parse_sensors_json(oss.str(), out);
}

}  // namespace vine::sensors
