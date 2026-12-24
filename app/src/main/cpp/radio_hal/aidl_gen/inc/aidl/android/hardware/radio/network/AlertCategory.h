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
enum class AlertCategory : int32_t {
  UNSPECIFIED = 0,
  DOWNGRADE = 1,
  DOWNGRADE_2G = 2,
  DOWNGRADE_3G = 3,
  DOWNGRADE_4G = 4,
  IMPRISONMENT = 5,
  DOS_NETWORK = 6,
  ATTRACTIVE_CELL = 7,
  JAMMING = 8,
  LOCATION_TRACKING = 9,
  AUTH_PASSED = 10,
  UNAUTH_SMS = 11,
  UNAUTH_EMERGENCY_MSG = 12,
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
[[nodiscard]] static inline std::string toString(AlertCategory val) {
  switch(val) {
  case AlertCategory::UNSPECIFIED:
    return "UNSPECIFIED";
  case AlertCategory::DOWNGRADE:
    return "DOWNGRADE";
  case AlertCategory::DOWNGRADE_2G:
    return "DOWNGRADE_2G";
  case AlertCategory::DOWNGRADE_3G:
    return "DOWNGRADE_3G";
  case AlertCategory::DOWNGRADE_4G:
    return "DOWNGRADE_4G";
  case AlertCategory::IMPRISONMENT:
    return "IMPRISONMENT";
  case AlertCategory::DOS_NETWORK:
    return "DOS_NETWORK";
  case AlertCategory::ATTRACTIVE_CELL:
    return "ATTRACTIVE_CELL";
  case AlertCategory::JAMMING:
    return "JAMMING";
  case AlertCategory::LOCATION_TRACKING:
    return "LOCATION_TRACKING";
  case AlertCategory::AUTH_PASSED:
    return "AUTH_PASSED";
  case AlertCategory::UNAUTH_SMS:
    return "UNAUTH_SMS";
  case AlertCategory::UNAUTH_EMERGENCY_MSG:
    return "UNAUTH_EMERGENCY_MSG";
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
constexpr inline std::array<aidl::android::hardware::radio::network::AlertCategory, 13> enum_values<aidl::android::hardware::radio::network::AlertCategory> = {
  aidl::android::hardware::radio::network::AlertCategory::UNSPECIFIED,
  aidl::android::hardware::radio::network::AlertCategory::DOWNGRADE,
  aidl::android::hardware::radio::network::AlertCategory::DOWNGRADE_2G,
  aidl::android::hardware::radio::network::AlertCategory::DOWNGRADE_3G,
  aidl::android::hardware::radio::network::AlertCategory::DOWNGRADE_4G,
  aidl::android::hardware::radio::network::AlertCategory::IMPRISONMENT,
  aidl::android::hardware::radio::network::AlertCategory::DOS_NETWORK,
  aidl::android::hardware::radio::network::AlertCategory::ATTRACTIVE_CELL,
  aidl::android::hardware::radio::network::AlertCategory::JAMMING,
  aidl::android::hardware::radio::network::AlertCategory::LOCATION_TRACKING,
  aidl::android::hardware::radio::network::AlertCategory::AUTH_PASSED,
  aidl::android::hardware::radio::network::AlertCategory::UNAUTH_SMS,
  aidl::android::hardware::radio::network::AlertCategory::UNAUTH_EMERGENCY_MSG,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
