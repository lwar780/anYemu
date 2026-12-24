/*
 * test_sensors_hal_unit.cpp — Host-runnable unit test, no Android needed:
 *
 *   cd app/src/main/cpp/sensors_hal
 *   clang++ -std=c++17 -Wall -Wextra -Werror test_sensors_hal_unit.cpp \
 *       sensor_engine.cpp sensors_json_parser.cpp -o /tmp/test_sensors_hal && /tmp/test_sensors_hal
 */
#undef NDEBUG
#include "fmq_ring.h"
#include "sensor_engine.h"
#include "sensor_layout.h"
#include "sensors_json_parser.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace vine::sensors;

namespace {

constexpr int64_t kMs = 1'000'000;

template <typename V>
V read_at(int fd, off_t offset) {
    V v{};
    assert(pread(fd, &v, sizeof(v), offset) == static_cast<ssize_t>(sizeof(v)));
    return v;
}

// Same layout AidlMQDescriptorShimBase computes: counters at 0 and 8, ring at
// 16, event-flag word at align8(16 + ring).
struct Queue {
    int fd = -1;
    off_t flag_offset = 0;
    QueueDescriptor desc;

    Queue(size_t quantum, size_t depth) {
        char path[] = "/tmp/vine_fmq_XXXXXX";
        fd = mkstemp(path);
        assert(fd >= 0);
        unlink(path);
        const int64_t ring = static_cast<int64_t>(quantum * depth);
        flag_offset = (16 + ring + 7) & ~int64_t{7};
        assert(ftruncate(fd, flag_offset + 4) == 0);
        desc.quantum = static_cast<int32_t>(quantum);
        desc.fds = {fd};
        desc.grantors = {{0, 0, 8}, {0, 8, 8}, {0, 16, ring},
                         {0, static_cast<int32_t>(flag_offset), 4}};
    }
    ~Queue() { close(fd); }
};

void test_ring_bytes() {
    Queue q(kEventQuantum, kSensorServiceQueueDepth);
    assert(q.flag_offset == 16 + 96 * 256);
    const uint64_t junk = 12345;
    assert(pwrite(q.fd, &junk, 8, 8) == 8);

    FmqRing<EventFrame> ring;
    std::string error;
    assert(ring.map(q.desc, error));
    assert(ring.capacity() == 256 && ring.available_to_read() == 0);
    assert(read_at<uint64_t>(q.fd, 8) == 0);  // counters reset

    EventFrame accel = make_frame(1, 1, 0x1122334455667788, PayloadTag::kVec3);
    accel.value.vec3 = {1.5f, -2.5f, 9.8f, 3};
    EventFrame light = make_frame(5, 5, 42, PayloadTag::kScalar);
    light.value.scalar = 123.25f;
    EventFrame flush = make_frame(8, kSensorTypeMetaData, 43, PayloadTag::kMeta);
    flush.value.meta_what = kMetaFlushComplete;
    assert(ring.write(accel) && ring.write(light) && ring.write(flush));
    ring.wake(kEventQueueReadAndProcess);

    // Raw offsets, independent of EventFrame.
    assert(read_at<uint64_t>(q.fd, 0) == 0);
    assert(read_at<uint64_t>(q.fd, 8) == 3 * 96);
    assert(read_at<uint32_t>(q.fd, q.flag_offset) == 1);
    off_t e = 16;
    assert(read_at<int64_t>(q.fd, e) == 0x1122334455667788);
    assert(read_at<int32_t>(q.fd, e + 8) == 1 && read_at<int32_t>(q.fd, e + 12) == 1);
    assert(read_at<int8_t>(q.fd, e + 16) == 0);
    assert(read_at<float>(q.fd, e + 24) == 1.5f && read_at<float>(q.fd, e + 28) == -2.5f);
    assert(read_at<float>(q.fd, e + 32) == 9.8f && read_at<int8_t>(q.fd, e + 36) == 3);
    e += 96;
    assert(read_at<int32_t>(q.fd, e + 12) == 5 && read_at<int8_t>(q.fd, e + 16) == 4);
    assert(read_at<float>(q.fd, e + 24) == 123.25f);
    e += 96;
    assert(read_at<int32_t>(q.fd, e + 8) == 8 && read_at<int32_t>(q.fd, e + 12) == 0);
    assert(read_at<int8_t>(q.fd, e + 16) == 3 && read_at<int32_t>(q.fd, e + 24) == 1);
}

void test_ring_full_and_wrap() {
    Queue q(kEventQuantum, kSensorServiceQueueDepth);
    FmqRing<EventFrame> ring;
    std::string error;
    assert(ring.map(q.desc, error));
    int64_t written = 0;
    int64_t expected = 0;
    EventFrame f;
    for (int round = 0; round < 5; ++round) {
        while (ring.write(make_frame(1, 1, written, PayloadTag::kVec3))) ++written;
        assert(ring.available_to_read() == 256);
        for (int i = 0; i < 100; ++i) {
            assert(ring.read(f) && f.timestamp == expected++);
        }
    }
    while (ring.read(f)) assert(f.timestamp == expected++);
    assert(written == 256 + 4 * 100 && expected == written);
    assert(read_at<uint64_t>(q.fd, 8) == static_cast<uint64_t>(written) * 96);  // free-running
}

void test_map_rejects_bad_descriptors() {
    FmqRing<EventFrame> ring;
    std::string error;
    Queue q(kEventQuantum, 4);
    auto bad = [&](auto change) {
        QueueDescriptor d = q.desc;
        change(d);
        assert(!ring.map(d, error) && !ring.mapped() && !error.empty());
        assert(!ring.write(EventFrame{}));
    };
    bad([](QueueDescriptor& d) { d.quantum = 104; });
    bad([](QueueDescriptor& d) { d.grantors.pop_back(); });
    bad([](QueueDescriptor& d) { d.grantors[2].fd_index = 1; });
    bad([](QueueDescriptor& d) { d.grantors[1].offset = 4; });
    bad([](QueueDescriptor& d) { d.grantors[2].extent = 100; });
    bad([](QueueDescriptor& d) { d.grantors[2].extent = -96; });

    // Re-initialize on the same object, and the int32 wake lock queue.
    Queue other(kEventQuantum, 8);
    assert(ring.map(q.desc, error) && ring.capacity() == 4);
    assert(ring.map(other.desc, error) && ring.capacity() == 8);
    Queue wake(4, kSensorServiceQueueDepth);
    FmqRing<int32_t> locks;
    int32_t v = 0;
    assert(locks.map(wake.desc, error) && locks.capacity() == 256);
    assert(!locks.read(v) && locks.write(7) && locks.read(v) && v == 7);
}

std::string json(int64_t ts_ms, float x, float lux, int64_t lux_ts) {
    return "{\"timestamp_ms\":" + std::to_string(ts_ms) +
           ",\"available\":true,\"sensors\":{"
           "\"accelerometer\":{\"present\":true,\"name\":\"Acc\",\"values\":[" + std::to_string(x) +
           ",0,9.8],\"accuracy\":2,\"timestamp_ns\":5},"
           "\"gyroscope\":{\"present\":false,\"values\":[]},"
           "\"light\":{\"present\":true,\"name\":\"Lux\",\"values\":[" + std::to_string(lux) +
           ",0,0],\"accuracy\":3,\"timestamp_ns\":" + std::to_string(lux_ts) + "},"
           "\"proximity\":{\"present\":true,\"name\":\"Prox\",\"values\":[5],\"accuracy\":3,"
           "\"timestamp_ns\":1}}}";
}

struct Harness {
    SensorEngine engine;
    std::vector<EventFrame> events;
    std::vector<bool> wake;
    bool full = false;

    void feed(const std::string& text, int64_t now) {
        SensorsSnapshot snap;
        assert(parse_sensors_json(text, snap));
        if (engine.states().empty()) engine.set_sensors(snap.sensors);
        engine.update(snap, now);
    }
    size_t collect(int64_t now) {
        events.clear();
        wake.clear();
        engine.collect(now, [this](const EventFrame& f, bool w) {
            if (full) return false;
            events.push_back(f);
            wake.push_back(w);
            return true;
        });
        return events.size();
    }
};

void test_continuous() {
    Harness h;
    h.feed(json(1, 1.0f, 10, 1), 0);
    assert(!h.engine.activate(4, true, 0));  // gyroscope absent
    assert(!h.engine.batch(99, 1) && !h.engine.flush(99));
    assert(h.collect(0) == 0);  // nothing active

    assert(h.engine.batch(1, 1));  // clamped to 50 Hz
    assert(h.engine.activate(1, true, 0));
    size_t n = 0;
    int64_t last = -1;
    for (int64_t t = 0; t < 1000 * kMs; t += 5 * kMs) {
        n += h.collect(t);
        for (const auto& e : h.events) {
            assert(e.sensor_type == 1 && e.tag == PayloadTag::kVec3);
            assert(e.timestamp == t && e.timestamp > last && e.value.vec3.status == 2);
            last = e.timestamp;
        }
    }
    assert(n == 50);
    assert(h.engine.next_deadline(995 * kMs) == 1000 * kMs);

    assert(h.engine.batch(1, 200 * kMs));
    n = 0;
    for (int64_t t = 1000 * kMs; t < 2000 * kMs; t += 5 * kMs) n += h.collect(t);
    assert(n == 5);

    // Bridge gone: stop repeating, resume with the next snapshot.
    assert(h.collect(kSourceStaleNs + 1) == 0);
    assert(h.engine.next_deadline(kSourceStaleNs + 1) == INT64_MAX);
    h.feed(json(2, 2.0f, 10, 1), 6000 * kMs);
    assert(h.collect(6000 * kMs) == 1 && h.events[0].value.vec3.x == 2.0f);

    assert(h.engine.activate(1, false, 6000 * kMs) && !h.engine.any_active());
    assert(h.collect(6500 * kMs) == 0);
}

void test_on_change() {
    Harness h;
    h.feed(json(1, 0, 10, 100), 1000 * kMs);
    assert(h.engine.batch(5, 0) && h.engine.activate(5, true, 1000 * kMs));
    // Current value once on activation, stamped now.
    assert(h.collect(1000 * kMs) == 1);
    assert(h.events[0].tag == PayloadTag::kScalar && h.events[0].value.scalar == 10.0f);
    assert(h.events[0].timestamp == 1000 * kMs && !h.wake[0]);
    assert(h.collect(1500 * kMs) == 0);
    h.feed(json(2, 0, 10, 100), 2000 * kMs);
    assert(h.collect(2000 * kMs) == 0);  // unchanged

    h.feed(json(3, 0, 20, 2500 * kMs), 3000 * kMs);
    assert(h.collect(3000 * kMs) == 1 && h.events[0].timestamp == 2500 * kMs);  // host time
    h.feed(json(4, 0, 30, 9999 * kMs), 4000 * kMs);
    assert(h.collect(4000 * kMs) == 1 && h.events[0].timestamp == 4000 * kMs);  // future
    h.feed(json(5, 0, 40, 3500 * kMs), 5000 * kMs);
    assert(h.collect(5000 * kMs) == 1 && h.events[0].timestamp == 5000 * kMs);  // backwards

    // A refused event is retried, not lost.
    h.feed(json(6, 0, 50, 5500 * kMs), 6000 * kMs);
    h.full = true;
    assert(h.collect(6000 * kMs) == 0);
    h.full = false;
    assert(h.collect(6020 * kMs) == 1 && h.events[0].value.scalar == 50.0f);
}

void test_flush_and_reset() {
    Harness h;
    h.feed(json(1, 0, 10, 100), 0);
    assert(!h.engine.flush(8));  // inactive
    assert(h.engine.activate(8, true, 0));
    assert(h.collect(0) == 1 && h.wake[0]);  // proximity is a wake-up sensor
    assert(h.engine.flush(8) && h.engine.flush(8));
    assert(h.engine.next_deadline(1) == 1);
    h.full = true;
    assert(h.collect(1) == 0);
    h.full = false;
    assert(h.collect(2) == 2);  // one completion per flush, survives a full queue
    for (const auto& e : h.events) {
        assert(e.sensor_type == kSensorTypeMetaData && e.sensor_handle == 8);
        assert(e.tag == PayloadTag::kMeta && e.value.meta_what == kMetaFlushComplete);
    }
    assert(h.wake[0] && h.wake[1] && h.collect(3) == 0);

    assert(h.engine.flush(8));
    h.engine.reset();
    assert(!h.engine.any_active() && h.collect(4) == 0);
    assert(h.engine.activate(8, true, 5) && h.collect(5) == 1);  // reports again
}

}  // namespace

int main() {
    test_ring_bytes();
    test_ring_full_and_wrap();
    test_map_rejects_bad_descriptors();
    test_continuous();
    test_on_change();
    test_flush_and_reset();
    std::puts("sensors HAL unit tests passed");
    return 0;
}
