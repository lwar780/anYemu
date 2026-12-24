/*
 * torch_control.cpp — Atomic torch request file writer.
 */
#include "torch_control.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <unistd.h>

namespace vine::camera {

bool write_torch_req_atomic(const std::string& path,
                            const std::string& line,
                            std::string* err) {
    if (path.empty()) {
        if (err) *err = "torch request path is empty";
        return false;
    }
    const std::string tmp_path = path + ".tmp." + std::to_string(static_cast<long>(::getpid()));
    const int fd = ::open(tmp_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        if (err) *err = std::string("open(") + tmp_path + ") failed: " + std::strerror(errno);
        return false;
    }

    std::string data = line;
    if (data.empty() || data.back() != '\n') {
        data.push_back('\n');
    }

    size_t written = 0;
    while (written < data.size()) {
        const ssize_t n = ::write(fd, data.data() + written, data.size() - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            const int saved = errno;
            ::close(fd);
            ::unlink(tmp_path.c_str());
            if (err) *err = std::string("write(") + tmp_path + ") failed: " + std::strerror(saved);
            return false;
        }
        written += static_cast<size_t>(n);
    }

    if (::fsync(fd) != 0) {
        const int saved = errno;
        ::close(fd);
        ::unlink(tmp_path.c_str());
        if (err) *err = std::string("fsync(") + tmp_path + ") failed: " + std::strerror(saved);
        return false;
    }

    if (::close(fd) != 0) {
        const int saved = errno;
        ::unlink(tmp_path.c_str());
        if (err) *err = std::string("close(") + tmp_path + ") failed: " + std::strerror(saved);
        return false;
    }

    if (::rename(tmp_path.c_str(), path.c_str()) != 0) {
        const int saved = errno;
        ::unlink(tmp_path.c_str());
        if (err) *err = std::string("rename(") + tmp_path + " -> " + path + ") failed: " + std::strerror(saved);
        return false;
    }

    return true;
}

bool torch_set_mode(const std::string& path, bool enabled, std::string* err) {
    return write_torch_req_atomic(path, enabled ? "on" : "off", err);
}

bool torch_set_strength(const std::string& path, int32_t level, std::string* err) {
    if (level <= 0) {
        if (err) *err = "torch strength level must be positive";
        return false;
    }
    return write_torch_req_atomic(path, "on " + std::to_string(level), err);
}

}  // namespace vine::camera
