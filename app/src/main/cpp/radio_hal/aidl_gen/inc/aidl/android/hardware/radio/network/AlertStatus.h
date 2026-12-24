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
enum class AlertStatus : int32_t {
  UNSPECIFIED = 0,
  NOT_DETECTED = 1,
  DETECTED = 2,
  MITIGATED_CELL_BARRED = 3,
  MITIGATED_CELL_DEPRIORITIZED = 4,
  MITIGATED_UNSPECIFIED = 5,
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
[[nodiscard]] static inline std::string toString(AlertStatus val) {
  switch(val) {
  case AlertStatus::UNSPECIFIED:
    return "UNSPECIFIED";
  case AlertStatus::NOT_DETECTED:
    return "NOT_DETECTED";
  case AlertStatus::DETECTED:
    return "DETECTED";
  case AlertStatus::MITIGATED_CELL_BARRED:
    return "MITIGATED_CELL_BARRED";
  case AlertStatus::MITIGATED_CELL_DEPRIORITIZED:
    return "MITIGATED_CELL_DEPRIORITIZED";
  case AlertStatus::MITIGATED_UNSPECIFIED:
    return "MITIGATED_UNSPECIFIED";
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
constexpr inline std::array<aidl::android::hardware::radio::network::AlertStatus, 6> enum_values<aidl::android::hardware::radio::network::AlertStatus> = {
  aidl::android::hardware::radio::network::AlertStatus::UNSPECIFIED,
  aidl::android::hardware::radio::network::AlertStatus::NOT_DETECTED,
  aidl::android::hardware::radio::network::AlertStatus::DETECTED,
  aidl::android::hardware::radio::network::AlertStatus::MITIGATED_CELL_BARRED,
  aidl::android::hardware::radio::network::AlertStatus::MITIGATED_CELL_DEPRIORITIZED,
  aidl::android::hardware::radio::network::AlertStatus::MITIGATED_UNSPECIFIED,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
