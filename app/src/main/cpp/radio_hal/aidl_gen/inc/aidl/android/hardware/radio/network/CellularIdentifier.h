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
enum class CellularIdentifier : int32_t {
  UNKNOWN = 0,
  IMSI = 1,
  IMEI = 2,
  SUCI = 3,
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
[[nodiscard]] static inline std::string toString(CellularIdentifier val) {
  switch(val) {
  case CellularIdentifier::UNKNOWN:
    return "UNKNOWN";
  case CellularIdentifier::IMSI:
    return "IMSI";
  case CellularIdentifier::IMEI:
    return "IMEI";
  case CellularIdentifier::SUCI:
    return "SUCI";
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
constexpr inline std::array<aidl::android::hardware::radio::network::CellularIdentifier, 4> enum_values<aidl::android::hardware::radio::network::CellularIdentifier> = {
  aidl::android::hardware::radio::network::CellularIdentifier::UNKNOWN,
  aidl::android::hardware::radio::network::CellularIdentifier::IMSI,
  aidl::android::hardware::radio::network::CellularIdentifier::IMEI,
  aidl::android::hardware::radio::network::CellularIdentifier::SUCI,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
