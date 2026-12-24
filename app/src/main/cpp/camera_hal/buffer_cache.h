/*
 * buffer_cache.h — Reference-counted fd cache for Camera3 StreamBuffer NativeHandles.
 *
 * Uses shared_ptr<int> with a closing deleter so that eviction, replacement, or
 * session close never closes a buffer fd while another thread is copying into it.
 * Stores every fd of a multi-fd NativeHandle keyed by (stream_id, buffer_id).
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <unistd.h>
#include <utility>
#include <vector>

namespace vine::camera {

struct FdCloser {
    void operator()(int* p) const noexcept {
        if (p) {
            if (*p >= 0) ::close(*p);
            delete p;
        }
    }
};

using SharedFd = std::shared_ptr<int>;
using SharedFdList = std::vector<SharedFd>;
using BufferCacheKey = std::pair<int32_t, int64_t>;

inline SharedFd make_shared_fd(int fd) {
    if (fd < 0) return {};
    return SharedFd(new int(fd), FdCloser{});
}

inline int shared_fd_get(const SharedFd& sfd) noexcept {
    return sfd ? *sfd : -1;
}

class BufferCache {
public:
    void put(int32_t stream_id, int64_t buffer_id, SharedFdList fds) {
        entries_[BufferCacheKey{stream_id, buffer_id}] = std::move(fds);
    }

    SharedFdList get(int32_t stream_id, int64_t buffer_id) const {
        const auto it = entries_.find(BufferCacheKey{stream_id, buffer_id});
        if (it == entries_.end()) return {};
        return it->second;
    }

    bool erase(int32_t stream_id, int64_t buffer_id) {
        return entries_.erase(BufferCacheKey{stream_id, buffer_id}) > 0;
    }

    void clear() { entries_.clear(); }

    size_t size() const noexcept { return entries_.size(); }

    bool empty() const noexcept { return entries_.empty(); }

private:
    std::map<BufferCacheKey, SharedFdList> entries_;
};

}  // namespace vine::camera
