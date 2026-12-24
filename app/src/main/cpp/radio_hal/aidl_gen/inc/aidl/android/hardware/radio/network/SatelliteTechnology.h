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
enum class SatelliteTechnology : int32_t {
  SAT_TECH_NONE = 0,
  SAT_TECH_NB_IOT_NTN = 1,
  SAT_TECH_DTC = 2,
  SAT_TECH_3GPP_NTN = 3,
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
[[nodiscard]] static inline std::string toString(SatelliteTechnology val) {
  switch(val) {
  case SatelliteTechnology::SAT_TECH_NONE:
    return "SAT_TECH_NONE";
  case SatelliteTechnology::SAT_TECH_NB_IOT_NTN:
    return "SAT_TECH_NB_IOT_NTN";
  case SatelliteTechnology::SAT_TECH_DTC:
    return "SAT_TECH_DTC";
  case SatelliteTechnology::SAT_TECH_3GPP_NTN:
    return "SAT_TECH_3GPP_NTN";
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
constexpr inline std::array<aidl::android::hardware::radio::network::SatelliteTechnology, 4> enum_values<aidl::android::hardware::radio::network::SatelliteTechnology> = {
  aidl::android::hardware::radio::network::SatelliteTechnology::SAT_TECH_NONE,
  aidl::android::hardware::radio::network::SatelliteTechnology::SAT_TECH_NB_IOT_NTN,
  aidl::android::hardware::radio::network::SatelliteTechnology::SAT_TECH_DTC,
  aidl::android::hardware::radio::network::SatelliteTechnology::SAT_TECH_3GPP_NTN,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
