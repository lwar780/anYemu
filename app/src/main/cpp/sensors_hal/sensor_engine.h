#pragma once

// Decides which sensor events are due. No threads, clocks or I/O: callers pass
// CLOCK_BOOTTIME nanoseconds and a sink, and serialize access themselves.

#include "sensor_layout.h"
#include "sensors_json_parser.h"

#include <cstdint>
#include <functional>
#include <map>
#include <utility>
#include <vector>

namespace vine::sensors {

struct SensorTraits {
    int32_t type;
    const char* type_string;
    float max_range;
    float resolution;
    float power_ma;
    int32_t min_delay_us;
    int32_t max_delay_us;
    int32_t flags;
    size_t value_count;  // 3: vec3 payload, 1: scalar payload

    bool on_change() const { return (flags & kFlagOnChange) != 0; }
    bool wake_up() const { return (flags & kFlagWakeUp) != 0; }
};

// Null for sensor types this HAL does not support.
const SensorTraits* sensor_traits(int32_t type);

// Without a new snapshot for this long the host bridge is considered gone and
// held samples are no longer repeated. The bridge writes once per second.
constexpr int64_t kSourceStaleNs = 5'000'000'000;

class SensorEngine {
public:
    // Returns false if the event could not be queued; it is retried later.
    using Sink = std::function<bool(const EventFrame&, bool wake_up)>;

    struct State {
        const SensorTraits* traits = nullptr;
        bool active = false;
        int64_t period_ns = 0;
        int64_t next_due_ns = 0;
        int64_t last_timestamp_ns = 0;
        int64_t last_sample_timestamp_ns = 0;
        uint32_t pending_flushes = 0;
        bool needs_initial = false;  // on-change: report current value once
        SensorSample sample;         // latest host reading, values empty if none
        std::vector<float> reported;
    };

    // Replaces the set of known sensors, keeping state of those that remain.
    void set_sensors(const std::vector<SensorSample>& sensors);
    // Deactivates everything and drops pending work.
    void reset();

    // These return false for an unknown handle (flush: or an inactive sensor).
    bool activate(int32_t handle, bool enabled, int64_t now_ns);
    bool batch(int32_t handle, int64_t period_ns);
    bool flush(int32_t handle);

    void update(const SensorsSnapshot& snapshot, int64_t now_ns);
    // Emits everything due. Returns false if the sink refused an event.
    bool collect(int64_t now_ns, const Sink& sink);

    bool any_active() const;
    // Earliest time collect() has something to do, INT64_MAX if nothing is pending.
    int64_t next_deadline(int64_t now_ns) const;
    std::vector<std::pair<int32_t, int32_t>> active_demand() const;

    const std::map<int32_t, State>& states() const { return states_; }

private:
    bool source_fresh(int64_t now_ns) const;
    static bool wants_report(const State& s);

    std::map<int32_t, State> states_;
    int64_t source_timestamp_ms_ = -1;
    int64_t source_changed_ns_ = 0;
};

}  // namespace vine::sensors
