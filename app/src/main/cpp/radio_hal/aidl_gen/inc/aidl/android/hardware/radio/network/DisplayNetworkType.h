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
namespace network {
enum class DisplayNetworkType : int32_t {
  UNKNOWN = 0,
  NR_ADVANCED = 1,
};

}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
[[nodiscard]] static inline std::string toString(DisplayNetworkType val) {
  switch(val) {
  case DisplayNetworkType::UNKNOWN:
    return "UNKNOWN";
  case DisplayNetworkType::NR_ADVANCED:
    return "NR_ADVANCED";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::radio::network::DisplayNetworkType, 2> enum_values<aidl::android::hardware::radio::network::DisplayNetworkType> = {
  aidl::android::hardware::radio::network::DisplayNetworkType::UNKNOWN,
  aidl::android::hardware::radio::network::DisplayNetworkType::NR_ADVANCED,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
