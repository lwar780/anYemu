#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vine::sensors {

// Standard Android Sensor.TYPE_* constants.
constexpr int32_t kSensorTypeAccelerometer = 1;
constexpr int32_t kSensorTypeMagneticField = 2;
constexpr int32_t kSensorTypeGyroscope = 4;
constexpr int32_t kSensorTypeLight = 5;
constexpr int32_t kSensorTypeProximity = 8;
constexpr int32_t kSensorTypeRotationVector = 11;
constexpr int32_t kSensorTypeGeomagneticRotationVector = 20;

struct SensorSample {
    int32_t handle = 0;
    int32_t type = 0;
    std::string key;
    std::string name;
    bool present = false;
    int32_t accuracy = 0;
    int64_t timestamp_ns = 0;
    std::vector<float> values;
};

struct SensorsSnapshot {
    int64_t timestamp_ms = 0;
    bool available = false;
    std::vector<SensorSample> sensors;
};

// Parses HostHardwareBridge's /run/user/1000/sensors.json schema.
// Returns true if the input contained valid top-level structure.
bool parse_sensors_json(const std::string& json, SensorsSnapshot& out);

// Reads and parses a sensors.json file from disk.
bool read_sensors_json_file(const std::string& path, SensorsSnapshot& out);

// Maps HostHardwareBridge sensor key -> Android Sensor.TYPE_* (0 if unknown).
int32_t sensor_type_from_key(const std::string& key);
// Maps Android Sensor.TYPE_* -> HostHardwareBridge sensor key (nullptr if unknown).
const char* sensor_key_from_type(int32_t type);

// Maps Android Sensor.TYPE_* -> stable sensor handle (>0).
int32_t sensor_handle_from_type(int32_t type);

}  // namespace vine::sensors
