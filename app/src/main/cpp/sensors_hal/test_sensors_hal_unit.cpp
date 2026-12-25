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
#include "sensors_shm.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>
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
void test_continuous_preserves_fresh_host_timestamp() {
    Harness h;
    // Initial sample at t=100ms, host ts=90ms.
    h.feed("{\"timestamp_ms\":100,\"available\":true,\"sensors\":{"
           "\"accelerometer\":{\"present\":true,\"values\":[1,2,3],\"accuracy\":3,\"timestamp_ns\":90000000}}}",
           100 * kMs);
    assert(h.engine.batch(1, 20 * kMs));
    assert(h.engine.activate(1, true, 100 * kMs));
    // First emission after activate preserves fresh host timestamp (90ms <= 100ms).
    assert(h.collect(100 * kMs) == 1);
    assert(h.events[0].timestamp == 90 * kMs);

    // Held repeat (same host timestamp_ns) uses now (120ms).
    assert(h.collect(120 * kMs) == 1);
    assert(h.events[0].timestamp == 120 * kMs);

    // Fresh sample with future host timestamp falls back to now (140ms).
    h.feed("{\"timestamp_ms\":140,\"available\":true,\"sensors\":{"
           "\"accelerometer\":{\"present\":true,\"values\":[4,5,6],\"accuracy\":3,\"timestamp_ns\":200000000}}}",
           140 * kMs);
    assert(h.collect(140 * kMs) == 1);
    assert(h.events[0].timestamp == 140 * kMs);

    // Fresh sample with valid host timestamp > last (140ms) and <= now (160ms) preserves host ts (155ms).
    h.feed("{\"timestamp_ms\":160,\"available\":true,\"sensors\":{"
           "\"accelerometer\":{\"present\":true,\"values\":[7,8,9],\"accuracy\":3,\"timestamp_ns\":155000000}}}",
           160 * kMs);
    assert(h.collect(160 * kMs) == 1);
    assert(h.events[0].timestamp == 155 * kMs);
    assert(h.events[0].value.vec3.x == 7.0f && h.events[0].value.vec3.z == 9.0f);
}

void test_rotation_vector_and_vec4() {
    Harness h;
    h.feed("{\"timestamp_ms\":1,\"available\":true,\"sensors\":{"
           "\"rotation_vector\":{\"present\":true,\"values\":[0.1,0.2,0.3,0.9,0.05],"
           "\"accuracy\":3,\"timestamp_ns\":1000000000}}}",
           1000 * kMs);
    assert(h.engine.batch(kSensorTypeRotationVector, 20 * kMs));
    assert(h.engine.activate(kSensorTypeRotationVector, true, 1000 * kMs));
    assert(h.collect(1000 * kMs) == 1);
    const EventFrame& e = h.events[0];
    assert(e.sensor_type == kSensorTypeRotationVector);
    assert(e.tag == PayloadTag::kData);
    assert(e.timestamp == 1000 * kMs);
    assert(e.value.data.values[0] == 0.1f && e.value.data.values[1] == 0.2f &&
           e.value.data.values[2] == 0.3f && e.value.data.values[3] == 0.9f &&
           e.value.data.values[4] == 0.05f);
}

void fill_shm_checksums(ShmHeader* hdr, ShmSlot* slots, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        slots[i].checksum = compute_slot_checksum(slots[i]);
        slots[i].reserved = 0;
    }
    hdr->checksum = compute_header_checksum(*hdr, slots, count);
    hdr->reserved = 0;
}

void test_shm_decode_and_mmap() {
    uint8_t buf[kShmTotalSize]{};
    auto* hdr = reinterpret_cast<ShmHeader*>(buf);
    hdr->magic = kShmMagic;
    hdr->version = kShmVersion;
    hdr->seq = 2;
    hdr->slot_count = kShmSlotCount;
    hdr->timestamp_ns = 5000 * kMs;
    hdr->slot_stride = kShmSlotStride;
    hdr->flags = kShmHeaderFlagAvailable;

    auto* slots = reinterpret_cast<ShmSlot*>(buf + kShmHeaderSize);
    slots[0].type = kSensorTypeAccelerometer;
    slots[0].accuracy = 3;
    slots[0].flags = kShmSlotFlagPresent | kShmSlotFlagHasSample;
    slots[0].value_count = 3;
    slots[0].timestamp_ns = 4990 * kMs;
    slots[0].values[0] = 0.5f;
    slots[0].values[1] = -0.5f;
    slots[0].values[2] = 9.81f;
    slots[0].sample_seq = 1;

    slots[1].type = kSensorTypeRotationVector;
    slots[1].accuracy = 2;
    slots[1].flags = kShmSlotFlagPresent | kShmSlotFlagHasSample;
    slots[1].value_count = 4;
    slots[1].timestamp_ns = 4995 * kMs;
    slots[1].values[0] = 0.0f;
    slots[1].values[1] = 0.0f;
    slots[1].values[2] = 0.707f;
    slots[1].values[3] = 0.707f;
    slots[1].sample_seq = 1;

    fill_shm_checksums(hdr, slots, kShmSlotCount);

    SensorsSnapshot snap;
    uint32_t seq = 0;
    assert(decode_shm_buffer(buf, sizeof(buf), snap, seq));
    assert(seq == 2 && snap.available && snap.timestamp_ms == 5000);
    assert(snap.sensors.size() == 2);
    assert(snap.sensors[0].type == kSensorTypeAccelerometer && snap.sensors[0].values.size() == 3);
    assert(snap.sensors[0].timestamp_ns == 4990 * kMs);
    assert(snap.sensors[1].type == kSensorTypeRotationVector && snap.sensors[1].values.size() == 4);
    assert(snap.sensors[1].values[3] == 0.707f);

    // Odd sequence number (writer in progress) must be rejected.
    hdr->seq = 3;
    assert(!decode_shm_buffer(buf, sizeof(buf), snap, seq, 2));
    hdr->seq = 4;
    assert(decode_shm_buffer(buf, sizeof(buf), snap, seq));
    assert(seq == 4);

    // Torn write case 1: slot payload mutated while seq stays even and unchanged.
    const float orig_x = slots[0].values[0];
    slots[0].values[0] = 99.0f;
    assert(!decode_shm_buffer(buf, sizeof(buf), snap, seq));
    slots[0].values[0] = orig_x;
    assert(decode_shm_buffer(buf, sizeof(buf), snap, seq));

    // Torn write case 2: slot updated with valid slot checksum, but header checksum is stale
    // (simulates cross-slot / header-vs-slot tear with matching even seq1 == seq2).
    slots[0].values[0] = 12.34f;
    slots[0].checksum = compute_slot_checksum(slots[0]);
    assert(!decode_shm_buffer(buf, sizeof(buf), snap, seq));
    slots[0].values[0] = orig_x;
    slots[0].checksum = compute_slot_checksum(slots[0]);
    assert(decode_shm_buffer(buf, sizeof(buf), snap, seq));

    // Torn write case 3: header timestamp mutated while seq stays even and unchanged.
    const int64_t orig_ts = hdr->timestamp_ns;
    hdr->timestamp_ns = 9999 * kMs;
    assert(!decode_shm_buffer(buf, sizeof(buf), snap, seq));
    hdr->timestamp_ns = orig_ts;
    assert(decode_shm_buffer(buf, sizeof(buf), snap, seq));

    // Old v1 header version must be rejected.
    hdr->version = 1u;
    assert(!decode_shm_buffer(buf, sizeof(buf), snap, seq));
    hdr->version = kShmVersion;

    // Bad magic or truncated buffer must be rejected.
    hdr->magic = 0x12345678u;
    assert(!decode_shm_buffer(buf, sizeof(buf), snap, seq));
    hdr->magic = kShmMagic;
    assert(!decode_shm_buffer(buf, kShmTotalSize - 1, snap, seq));

    // Real file mmap via ShmReader.
    char tmpl[] = "/tmp/vine_sensors_shm_XXXXXX";
    const int fd = mkstemp(tmpl);
    assert(fd >= 0);
    assert(::write(fd, buf, sizeof(buf)) == static_cast<ssize_t>(sizeof(buf)));
    ::close(fd);

    ShmReader reader;
    assert(reader.open(tmpl));
    assert(reader.peek_seq() == 4);
    assert(reader.read_snapshot(snap, seq) && seq == 4);
    reader.close();
    ::unlink(tmpl);
}

void test_demand_format_and_atomic_write() {
    Harness h;
    h.feed(json(1, 0.0f, 10.0f, 1), 0);
    assert(h.engine.batch(1, 20 * kMs));
    assert(h.engine.activate(1, true, 0));
    const auto demand = h.engine.active_demand();
    assert(demand.size() == 1 && demand[0].first == 1 && demand[0].second == 20000);

    const std::string formatted = format_sensor_demand(123456, demand);
    assert(formatted == "v1 123456\n1 20000\n");

    char dir_tmpl[] = "/tmp/vine_sensors_dir_XXXXXX";
    char* dir = mkdtemp(dir_tmpl);
    assert(dir != nullptr);
    const std::string path = join_dir_file(dir, kSensorsDemandFileName);
    assert(write_sensor_demand_atomic(path, formatted));
    std::ifstream ifs(path);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    assert(oss.str() == formatted);
    ::unlink(path.c_str());
    ::rmdir(dir);
}

}  // namespace

int main() {
    test_ring_bytes();
    test_ring_full_and_wrap();
    test_map_rejects_bad_descriptors();
    test_continuous();
    test_on_change();
    test_flush_and_reset();
    test_continuous_preserves_fresh_host_timestamp();
    test_rotation_vector_and_vec4();
    test_shm_decode_and_mmap();
    test_demand_format_and_atomic_write();
    std::puts("sensors HAL unit tests passed");
    return 0;
}
