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
namespace data {
enum class DataNetworkState : int32_t {
  UNKNOWN = -1,
  DISCONNECTED = 0,
  CONNECTING = 1,
  CONNECTED = 2,
  DISCONNECTING = 4,
};

}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
[[nodiscard]] static inline std::string toString(DataNetworkState val) {
  switch(val) {
  case DataNetworkState::UNKNOWN:
    return "UNKNOWN";
  case DataNetworkState::DISCONNECTED:
    return "DISCONNECTED";
  case DataNetworkState::CONNECTING:
    return "CONNECTING";
  case DataNetworkState::CONNECTED:
    return "CONNECTED";
  case DataNetworkState::DISCONNECTING:
    return "DISCONNECTING";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::radio::data::DataNetworkState, 5> enum_values<aidl::android::hardware::radio::data::DataNetworkState> = {
  aidl::android::hardware::radio::data::DataNetworkState::UNKNOWN,
  aidl::android::hardware::radio::data::DataNetworkState::DISCONNECTED,
  aidl::android::hardware::radio::data::DataNetworkState::CONNECTING,
  aidl::android::hardware::radio::data::DataNetworkState::CONNECTED,
  aidl::android::hardware::radio::data::DataNetworkState::DISCONNECTING,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
