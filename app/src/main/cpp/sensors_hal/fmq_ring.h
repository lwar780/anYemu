#pragma once

// Minimal peer for a libfmq SynchronizedReadWrite queue created by another
// process. Mirrors system/libfmq MessageQueueBase.h (mapGrantorDescr,
// beginWrite/commitWrite, beginRead/commitRead) and EventFlag.cpp (wake).
//
// Grantors, in order: read counter (u64), write counter (u64), data ring,
// event-flag word (u32). Counters are free-running byte counts, not indices.

#include <atomic>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/futex.h>
#include <sys/syscall.h>
#endif

namespace vine::sensors {

struct QueueGrantor {
    int32_t fd_index = 0;
    int32_t offset = 0;
    int64_t extent = 0;
};

struct QueueDescriptor {
    std::vector<QueueGrantor> grantors;
    std::vector<int> fds;  // borrowed; mappings outlive them
    int32_t quantum = 0;
};

enum GrantorIndex : size_t { kReadCounter = 0, kWriteCounter, kData, kEventFlag, kGrantorCount };

template <typename T>
class FmqRing {
public:
    FmqRing() = default;
    FmqRing(const FmqRing&) = delete;
    FmqRing& operator=(const FmqRing&) = delete;
    ~FmqRing() { unmap(); }

    // Maps the queue and, like the AOSP HAL, resets both counters to zero.
    bool map(const QueueDescriptor& desc, std::string& error) {
        unmap();
        if (desc.quantum != static_cast<int32_t>(sizeof(T))) {
            error = "quantum " + std::to_string(desc.quantum) + ", expected " +
                    std::to_string(sizeof(T));
            return false;
        }
        if (desc.grantors.size() < kGrantorCount) {
            error = "only " + std::to_string(desc.grantors.size()) + " grantors";
            return false;
        }
        static constexpr int64_t kMinExtent[kGrantorCount] = {
            sizeof(uint64_t), sizeof(uint64_t), sizeof(T), sizeof(uint32_t)};
        const int64_t page = sysconf(_SC_PAGESIZE);
        for (size_t i = 0; i < kGrantorCount; ++i) {
            const QueueGrantor& g = desc.grantors[i];
            if (g.fd_index < 0 || static_cast<size_t>(g.fd_index) >= desc.fds.size() ||
                g.offset < 0 || g.offset % 8 != 0 || g.extent < kMinExtent[i] ||
                g.extent > INT_MAX - page) {
                error = "bad grantor " + std::to_string(i);
                unmap();
                return false;
            }
            const int64_t map_offset = g.offset / page * page;
            const size_t length = static_cast<size_t>(g.offset - map_offset + g.extent);
            void* base = mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED,
                              desc.fds[static_cast<size_t>(g.fd_index)], map_offset);
            if (base == MAP_FAILED) {
                error = "mmap of grantor " + std::to_string(i) + " failed: " + std::strerror(errno);
                unmap();
                return false;
            }
            maps_[i] = {base, length, static_cast<uint8_t*>(base) + (g.offset - map_offset)};
        }
        size_ = static_cast<uint64_t>(desc.grantors[kData].extent);
        if (size_ % sizeof(T) != 0) {
            error = "ring size is not a multiple of the quantum";
            unmap();
            return false;
        }
        read_counter()->store(0, std::memory_order_release);
        write_counter()->store(0, std::memory_order_release);
        return true;
    }

    void unmap() {
        for (Mapping& m : maps_) {
            if (m.base) munmap(m.base, m.length);
            m = {};
        }
        size_ = 0;
    }

    bool mapped() const { return size_ != 0; }
    size_t capacity() const { return size_ / sizeof(T); }

    size_t available_to_read() const {
        if (!mapped()) return 0;
        const uint64_t w = write_counter()->load(std::memory_order_acquire);
        const uint64_t r = read_counter()->load(std::memory_order_acquire);
        // A bad counter means the peer corrupted the queue; libfmq reports 0 too.
        return (w < r || w - r > size_) ? 0 : (w - r) / sizeof(T);
    }

    // False when the ring is full, unmapped or corrupted.
    bool write(const T& item) {
        if (!mapped()) return false;
        const uint64_t w = write_counter()->load(std::memory_order_relaxed);
        const uint64_t r = read_counter()->load(std::memory_order_acquire);
        if (w < r || w - r > size_ - sizeof(T) || w % sizeof(T) != 0) return false;
        std::memcpy(maps_[kData].address + w % size_, &item, sizeof(T));
        write_counter()->store(w + sizeof(T), std::memory_order_release);
        return true;
    }

    bool read(T& item) {
        if (available_to_read() == 0) return false;
        const uint64_t r = read_counter()->load(std::memory_order_relaxed);
        if (r % sizeof(T) != 0) return false;
        std::memcpy(&item, maps_[kData].address + r % size_, sizeof(T));
        read_counter()->store(r + sizeof(T), std::memory_order_release);
        return true;
    }

    // EventFlag::wake(): set the bits, then futex-wake waiters if any was clear.
    // The futex is process-shared, so no FUTEX_PRIVATE_FLAG.
    void wake(uint32_t bits) {
        if (!mapped()) return;
        auto* word = reinterpret_cast<std::atomic<uint32_t>*>(maps_[kEventFlag].address);
        const uint32_t old = word->fetch_or(bits);
        if ((~old & bits) == 0) return;
#ifdef __linux__
        syscall(__NR_futex, word, FUTEX_WAKE_BITSET, INT_MAX, nullptr, nullptr, bits);
#endif
    }

private:
    struct Mapping {
        void* base = nullptr;
        size_t length = 0;
        uint8_t* address = nullptr;
    };

    std::atomic<uint64_t>* read_counter() const {
        return reinterpret_cast<std::atomic<uint64_t>*>(maps_[kReadCounter].address);
    }
    std::atomic<uint64_t>* write_counter() const {
        return reinterpret_cast<std::atomic<uint64_t>*>(maps_[kWriteCounter].address);
    }

    Mapping maps_[kGrantorCount];
    uint64_t size_ = 0;
};

static_assert(std::atomic<uint64_t>::is_always_lock_free);
static_assert(sizeof(std::atomic<uint64_t>) == 8 && sizeof(std::atomic<uint32_t>) == 4);

}  // namespace vine::sensors
