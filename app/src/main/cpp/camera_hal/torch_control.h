/*
 * torch_control.h — Atomic torch request file writer for /run/user/1000/torch.req.
 *
 * Writes one line atomically (temp file in same directory + fsync + rename):
 *   - "on\n"          for setTorchMode(true)
 *   - "on <level>\n"  for turnOnTorchWithStrengthLevel(level)
 *   - "off\n"         for setTorchMode(false)
 */
#pragma once

#include <cstdint>
#include <string>

namespace vine::camera {

constexpr const char* kDefaultTorchReqPath = "/run/user/1000/torch.req";

// Writes `content` + '\n' atomically to `path`. Returns true on success;
// on failure sets *err (if non-null) and returns false.
bool write_torch_req_atomic(const std::string& path,
                            const std::string& line,
                            std::string* err = nullptr);

bool torch_set_mode(const std::string& path, bool enabled, std::string* err = nullptr);
bool torch_set_strength(const std::string& path, int32_t level, std::string* err = nullptr);

}  // namespace vine::camera
