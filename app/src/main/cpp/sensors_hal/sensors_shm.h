#pragma once

// Fixed-size shared-memory layout and lock-free seqlock reader for high-rate
// host->guest sensor updates (/run/user/1000/sensors.shm), plus formatter and
// atomic writer for the guest->host sensor demand file (/run/user/1000/sensors.demand).
//
// Keep every field offset in sync with SensorsShmProtocol.kt.

#include "sensors_json_parser.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sstream>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace vine::sensors {

constexpr uint32_t kShmMagic = 0x534E5356u;  // "VSNS" little-endian
constexpr uint32_t kShmVersion = 1u;
constexpr uint32_t kShmHeaderSize = 32u;
constexpr uint32_t kShmSlotStride = 48u;
constexpr uint32_t kShmSlotCount = 6u;
constexpr uint32_t kShmTotalSize = kShmHeaderSize + kShmSlotCount * kShmSlotStride;
constexpr size_t kShmMaxValues = 5u;

constexpr uint32_t kShmHeaderFlagAvailable = 1u << 0;
constexpr uint32_t kShmSlotFlagPresent = 1u << 0;
constexpr uint32_t kShmSlotFlagHasSample = 1u << 1;

constexpr const char* kSensorsShmFileName = "sensors.shm";
constexpr const char* kSensorsDemandFileName = "sensors.demand";

struct ShmHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t seq;          // Seqlock: odd while writing, even when consistent.
    uint32_t slot_count;
    int64_t timestamp_ns;  // Host update timestamp (CLOCK_BOOTTIME ns or monotonic ns).
    uint32_t slot_stride;
    uint32_t flags;        // kShmHeaderFlagAvailable
};

struct ShmSlot {
    int32_t type;          // Android Sensor.TYPE_*
    int32_t accuracy;      // SensorManager.SENSOR_STATUS_*
    uint32_t flags;        // kShmSlotFlagPresent | kShmSlotFlagHasSample
    uint32_t value_count;  // Number of valid entries in values[0..4]
    int64_t timestamp_ns;  // Host SensorEvent.timestamp (CLOCK_BOOTTIME ns)
    float values[kShmMaxValues];
    uint32_t sample_seq;   // Incremented on each new host event for this slot.
};

static_assert(sizeof(ShmHeader) == kShmHeaderSize);
static_assert(offsetof(ShmHeader, magic) == 0);
static_assert(offsetof(ShmHeader, version) == 4);
static_assert(offsetof(ShmHeader, seq) == 8);
static_assert(offsetof(ShmHeader, slot_count) == 12);
static_assert(offsetof(ShmHeader, timestamp_ns) == 16);
static_assert(offsetof(ShmHeader, slot_stride) == 24);
static_assert(offsetof(ShmHeader, flags) == 28);

static_assert(sizeof(ShmSlot) == kShmSlotStride);
static_assert(offsetof(ShmSlot, type) == 0);
static_assert(offsetof(ShmSlot, accuracy) == 4);
static_assert(offsetof(ShmSlot, flags) == 8);
static_assert(offsetof(ShmSlot, value_count) == 12);
static_assert(offsetof(ShmSlot, timestamp_ns) == 16);
static_assert(offsetof(ShmSlot, values) == 24);
static_assert(offsetof(ShmSlot, sample_seq) == 44);

inline std::string dir_of_path(const std::string& path) {
    const size_t pos = path.find_last_of('/');
    if (pos == std::string::npos) return ".";
    if (pos == 0) return "/";
    return path.substr(0, pos);
}

inline std::string join_dir_file(const std::string& dir, const char* file) {
    if (dir.empty()) return file;
    if (dir.back() == '/') return dir + file;
    return dir + "/" + file;
}

// Decodes a validated ShmHeader + slot array into SensorsSnapshot.
inline bool decode_shm_buffer(const void* data, size_t size, SensorsSnapshot& out,
                              uint32_t& out_seq, int max_retries = 4) {
    if (!data || size < kShmTotalSize) return false;
    const auto* base = static_cast<const uint8_t*>(data);
    const auto* hdr = reinterpret_cast<const ShmHeader*>(base);

    for (int attempt = 0; attempt < max_retries; ++attempt) {
        const uint32_t seq1 = __atomic_load_n(&hdr->seq, __ATOMIC_ACQUIRE);
        if ((seq1 & 1u) != 0u) continue;

        ShmHeader h{};
        std::memcpy(&h, hdr, sizeof(h));
        if (h.magic != kShmMagic || h.version != kShmVersion ||
            h.slot_stride != kShmSlotStride || h.slot_count == 0 ||
            kShmHeaderSize + static_cast<size_t>(h.slot_count) * kShmSlotStride > size) {
            return false;
        }

        const uint32_t count = std::min<uint32_t>(h.slot_count, kShmSlotCount);
        ShmSlot slots[kShmSlotCount]{};
        for (uint32_t i = 0; i < count; ++i) {
            std::memcpy(&slots[i], base + kShmHeaderSize + i * kShmSlotStride, sizeof(ShmSlot));
        }

        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        const uint32_t seq2 = __atomic_load_n(&hdr->seq, __ATOMIC_ACQUIRE);
        if (seq1 != seq2) continue;

        SensorsSnapshot snap;
        snap.timestamp_ms = h.timestamp_ns / 1'000'000LL;
        snap.available = (h.flags & kShmHeaderFlagAvailable) != 0u;
        snap.sensors.reserve(count);

        for (uint32_t i = 0; i < count; ++i) {
            const ShmSlot& sl = slots[i];
            const char* key = sensor_key_from_type(sl.type);
            if (!key) continue;
            SensorSample s;
            s.type = sl.type;
            s.handle = sensor_handle_from_type(sl.type);
            s.key = key;
            s.present = (sl.flags & kShmSlotFlagPresent) != 0u;
            s.accuracy = sl.accuracy;
            s.timestamp_ns = sl.timestamp_ns;
            if ((sl.flags & kShmSlotFlagHasSample) != 0u && sl.value_count > 0u) {
                const size_t n = std::min<size_t>(sl.value_count, kShmMaxValues);
                s.values.assign(sl.values, sl.values + n);
            }
            snap.sensors.push_back(std::move(s));
        }

        out = std::move(snap);
        out_seq = seq1;
        return true;
    }
    return false;
}

class ShmReader {
public:
    ShmReader() = default;
    ~ShmReader() { close(); }

    ShmReader(const ShmReader&) = delete;
    ShmReader& operator=(const ShmReader&) = delete;

    bool is_open() const { return mapping_ != nullptr; }

    bool open(const std::string& path) {
        struct stat st{};
        if (stat(path.c_str(), &st) != 0) {
            close();
            return false;
        }
        if (mapping_ && st.st_ino == ino_ && st.st_size >= static_cast<off_t>(kShmTotalSize)) {
            return true;
        }
        close();
        if (st.st_size < static_cast<off_t>(kShmTotalSize)) return false;

        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;

        const size_t map_size = static_cast<size_t>(st.st_size);
        void* p = ::mmap(nullptr, map_size, PROT_READ, MAP_SHARED, fd, 0);
        ::close(fd);
        if (p == MAP_FAILED) return false;

        // Validate header before accepting mapping.
        const auto* hdr = static_cast<const ShmHeader*>(p);
        const uint32_t magic = __atomic_load_n(&hdr->magic, __ATOMIC_ACQUIRE);
        const uint32_t version = __atomic_load_n(&hdr->version, __ATOMIC_ACQUIRE);
        const uint32_t stride = __atomic_load_n(&hdr->slot_stride, __ATOMIC_ACQUIRE);
        if (magic != kShmMagic || version != kShmVersion || stride != kShmSlotStride) {
            ::munmap(p, map_size);
            return false;
        }

        mapping_ = p;
        size_ = map_size;
        ino_ = st.st_ino;
        path_ = path;
        return true;
    }

    void close() {
        if (mapping_) {
            ::munmap(mapping_, size_);
            mapping_ = nullptr;
            size_ = 0;
            ino_ = 0;
        }
    }

    bool read_snapshot(SensorsSnapshot& out, uint32_t& out_seq) const {
        if (!mapping_) return false;
        return decode_shm_buffer(mapping_, size_, out, out_seq);
    }

    // Re-opens if the host unlinked and replaced the file with a new inode.
    bool refresh_if_replaced(const std::string& path) {
        return open(path);
    }

    uint32_t peek_seq() const {
        if (!mapping_) return 0u;
        const auto* hdr = static_cast<const ShmHeader*>(mapping_);
        return __atomic_load_n(&hdr->seq, __ATOMIC_ACQUIRE);
    }

private:
    void* mapping_ = nullptr;
    size_t size_ = 0;
    ino_t ino_ = 0;
    std::string path_;
};

// Formats the guest->host sensor demand file:
//   v1 <boottime_ns>\n
//   <sensor_type> <period_us>\n
//   ...
inline std::string format_sensor_demand(
    int64_t boottime_ns,
    const std::vector<std::pair<int32_t, int32_t>>& active_type_period_us) {
    std::ostringstream oss;
    oss << "v1 " << boottime_ns << "\n";
    for (const auto& [type, period_us] : active_type_period_us) {
        oss << type << " " << period_us << "\n";
    }
    return oss.str();
}

inline bool write_sensor_demand_atomic(const std::string& path, const std::string& content) {
    const std::string tmp =
        join_dir_file(dir_of_path(path), ".sensors.demand.tmp.") + std::to_string(getpid());
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;

    const char* p = content.data();
    size_t remaining = content.size();
    while (remaining > 0) {
        const ssize_t n = ::write(fd, p, remaining);
        if (n <= 0) {
            ::close(fd);
            ::unlink(tmp.c_str());
            return false;
        }
        p += n;
        remaining -= static_cast<size_t>(n);
    }
    ::close(fd);
    if (::rename(tmp.c_str(), path.c_str()) != 0) {
        ::unlink(tmp.c_str());
        return false;
    }
    return true;
}

}  // namespace vine::sensors
