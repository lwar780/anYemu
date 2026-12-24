/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: radio_hal/regen.py
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_enums.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace config {
enum class SimType : int32_t {
  UNKNOWN = 0,
  PHYSICAL = 1,
  ESIM = 2,
};

}  // namespace config
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace config {
[[nodiscard]] static inline std::string toString(SimType val) {
  switch(val) {
  case SimType::UNKNOWN:
    return "UNKNOWN";
  case SimType::PHYSICAL:
    return "PHYSICAL";
  case SimType::ESIM:
    return "ESIM";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace config
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::radio::config::SimType, 3> enum_values<aidl::android::hardware::radio::config::SimType> = {
  aidl::android::hardware::radio::config::SimType::UNKNOWN,
  aidl::android::hardware::radio::config::SimType::PHYSICAL,
  aidl::android::hardware::radio::config::SimType::ESIM,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
