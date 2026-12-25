#include "sensor_engine.h"

#include <algorithm>
#include <limits>

namespace vine::sensors {
namespace {

// Continuous sensors are capped at 50 Hz. SensorService rounds every value to a
// multiple of `resolution`, so light needs a fine one.
constexpr SensorTraits kTraits[] = {
    {kSensorTypeAccelerometer, "android.sensor.accelerometer",
     78.4532f, 0.0012f, 0.25f, 20000, 1000000, kFlagContinuous, 3},
    {kSensorTypeMagneticField, "android.sensor.magnetic_field",
     4912.0f, 0.15f, 0.5f, 20000, 1000000, kFlagContinuous, 3},
    {kSensorTypeGyroscope, "android.sensor.gyroscope",
     34.9066f, 0.001f, 0.5f, 20000, 1000000, kFlagContinuous, 3},
    {kSensorTypeLight, "android.sensor.light",
     40000.0f, 0.01f, 0.1f, 0, 1000000, kFlagOnChange, 1},
    {kSensorTypeProximity, "android.sensor.proximity",
     5.0f, 1.0f, 0.1f, 0, 1000000, kFlagOnChange | kFlagWakeUp, 1},
    {kSensorTypeRotationVector, "android.sensor.rotation_vector",
     1.0f, 0.0001f, 0.5f, 20000, 1000000, kFlagContinuous, 4},
};

// SensorStatus: UNRELIABLE 0 .. ACCURACY_HIGH 3, NO_CONTACT -1; same values as
// SensorManager.SENSOR_STATUS_* on the host.
// Rotation vector events carry EventPayload::Data (up to 5 floats: x,y,z,w,
// heading accuracy); the extra values must not be trimmed to the three-axis
// shape used for presence checks.
bool is_data_payload_type(int32_t type) {
    return type == kSensorTypeRotationVector || type == kSensorTypeGeomagneticRotationVector;
}

int8_t to_status(int32_t accuracy) {
    return static_cast<int8_t>(std::clamp(accuracy, -1, 3));
}

}  // namespace

const SensorTraits* sensor_traits(int32_t type) {
    for (const SensorTraits& t : kTraits) {
        if (t.type == type) return &t;
    }
    return nullptr;
}

void SensorEngine::set_sensors(const std::vector<SensorSample>& sensors) {
    std::map<int32_t, State> next;
    for (const SensorSample& s : sensors) {
        const SensorTraits* traits = sensor_traits(s.type);
        if (!s.present || !traits) continue;
        auto old = states_.find(s.handle);
        State& state = next[s.handle];
        if (old != states_.end()) state = old->second;
        if (!state.traits) state.period_ns = traits->max_delay_us * 1000LL;
        state.traits = traits;
    }
    states_ = std::move(next);
}

void SensorEngine::reset() {
    for (auto& [handle, s] : states_) {
        s.active = false;
        s.pending_flushes = 0;
        s.needs_initial = false;
        s.reported.clear();
        s.last_sample_timestamp_ns = 0;
    }
}

bool SensorEngine::activate(int32_t handle, bool enabled, int64_t now_ns) {
    auto it = states_.find(handle);
    if (it == states_.end()) return false;
    State& s = it->second;
    if (s.active == enabled) return true;
    s.active = enabled;
    s.pending_flushes = 0;
    s.next_due_ns = now_ns;
    s.needs_initial = enabled && s.traits->on_change();
    s.last_sample_timestamp_ns = 0;
    return true;
}

bool SensorEngine::batch(int32_t handle, int64_t period_ns) {
    auto it = states_.find(handle);
    if (it == states_.end()) return false;
    State& s = it->second;
    const int64_t old_period = s.period_ns;
    s.period_ns = std::clamp<int64_t>(period_ns, s.traits->min_delay_us * 1000LL,
                                      s.traits->max_delay_us * 1000LL);
    // Keep the phase of the last report so a faster rate takes effect at once.
    s.next_due_ns += s.period_ns - old_period;
    return true;
}

bool SensorEngine::flush(int32_t handle) {
    auto it = states_.find(handle);
    if (it == states_.end() || !it->second.active) return false;
    ++it->second.pending_flushes;
    return true;
}

void SensorEngine::update(const SensorsSnapshot& snapshot, int64_t now_ns) {
    if (snapshot.timestamp_ms != source_timestamp_ms_) {
        source_timestamp_ms_ = snapshot.timestamp_ms;
        source_changed_ns_ = now_ns;
    }
    for (const SensorSample& sample : snapshot.sensors) {
        auto it = states_.find(sample.handle);
        if (it == states_.end()) continue;
        State& s = it->second;
        s.sample = sample;
        if (!sample.present || sample.values.size() < s.traits->value_count) {
            s.sample.values.clear();
        } else if (is_data_payload_type(s.traits->type)) {
            s.sample.values.resize(std::min<size_t>(s.sample.values.size(), 16));
        } else {
            s.sample.values.resize(s.traits->value_count);
        }
    }
}

bool SensorEngine::source_fresh(int64_t now_ns) const {
    return source_timestamp_ms_ >= 0 && now_ns - source_changed_ns_ <= kSourceStaleNs;
}

bool SensorEngine::wants_report(const State& s) {
    if (!s.active || s.sample.values.empty()) return false;
    return !s.traits->on_change() || s.needs_initial || s.sample.values != s.reported;
}

bool SensorEngine::collect(int64_t now_ns, const Sink& sink) {
    const bool fresh = source_fresh(now_ns);
    for (auto& [handle, s] : states_) {
        const bool wake_up = s.traits->wake_up();
        // There is no FIFO, so everything measured so far is already queued.
        while (s.pending_flushes > 0) {
            EventFrame f = make_frame(handle, kSensorTypeMetaData, now_ns, PayloadTag::kMeta);
            f.value.meta_what = kMetaFlushComplete;
            if (!sink(f, wake_up)) return false;
            --s.pending_flushes;
        }
        if (!fresh || !wants_report(s) || now_ns < s.next_due_ns) continue;

        // Fresh host samples carry the host's CLOCK_BOOTTIME measurement time
        // (same kernel, same clock). Repeats of a held sample, initial on-change
        // activation reports, and future/non-increasing host timestamps use "now".
        int64_t timestamp = now_ns;
        if (!s.needs_initial && s.sample.timestamp_ns != s.last_sample_timestamp_ns &&
            s.sample.timestamp_ns > s.last_timestamp_ns && s.sample.timestamp_ns <= now_ns) {
            timestamp = s.sample.timestamp_ns;
        }

        // Rotation vector is EventPayload::Data (float[16] values) in the AIDL
        // definition; Vec4 is only for GAME_ROTATION_VECTOR. SensorService
        // aborts on the wrong tag.
        const bool data_payload = is_data_payload_type(s.traits->type);
        const PayloadTag tag = data_payload
                                   ? PayloadTag::kData
                                   : (s.traits->value_count == 4
                                          ? PayloadTag::kVec4
                                          : (s.traits->value_count == 3 ? PayloadTag::kVec3
                                                                        : PayloadTag::kScalar));
        EventFrame f = make_frame(handle, s.traits->type, timestamp, tag);
        if (data_payload) {
            const size_t n = std::min<size_t>(s.sample.values.size(), 16);
            for (size_t i = 0; i < n; ++i) f.value.data.values[i] = s.sample.values[i];
        } else if (s.traits->value_count == 4) {
            f.value.vec4 = {s.sample.values[0], s.sample.values[1],
                            s.sample.values[2], s.sample.values[3]};
        } else if (s.traits->value_count == 3) {
            f.value.vec3 = {s.sample.values[0], s.sample.values[1], s.sample.values[2],
                            to_status(s.sample.accuracy)};
        } else {
            f.value.scalar = s.sample.values[0];
        }
        if (!sink(f, wake_up)) return false;

        s.last_timestamp_ns = timestamp;
        s.last_sample_timestamp_ns = s.sample.timestamp_ns;
        s.needs_initial = false;
        s.reported = s.sample.values;
        s.next_due_ns += s.period_ns;
        // On-change, or more than a period behind: restart the cadence from now.
        if (s.traits->on_change() || s.next_due_ns <= now_ns) {
            s.next_due_ns = now_ns + s.period_ns;
        }
    }
    return true;
}

bool SensorEngine::any_active() const {
    return std::any_of(states_.begin(), states_.end(),
                       [](const auto& e) { return e.second.active; });
}
std::vector<std::pair<int32_t, int32_t>> SensorEngine::active_demand() const {
    std::vector<std::pair<int32_t, int32_t>> out;
    for (const auto& [handle, s] : states_) {
        (void)handle;
        if (!s.active || !s.traits) continue;
        const int64_t period_us = std::max<int64_t>(
            s.traits->min_delay_us,
            std::min<int64_t>(s.traits->max_delay_us, s.period_ns / 1000LL));
        out.emplace_back(s.traits->type, static_cast<int32_t>(period_us));
    }
    return out;
}

int64_t SensorEngine::next_deadline(int64_t now_ns) const {
    int64_t deadline = std::numeric_limits<int64_t>::max();
    const bool fresh = source_fresh(now_ns);
    for (const auto& [handle, s] : states_) {
        if (s.pending_flushes > 0) return now_ns;
        if (fresh && wants_report(s)) deadline = std::min(deadline, s.next_due_ns);
    }
    return deadline;
}

}  // namespace vine::sensors
