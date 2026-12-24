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
enum class NasProtocolMessage : int32_t {
  UNKNOWN = 0,
  ATTACH_REQUEST = 1,
  IDENTITY_RESPONSE = 2,
  DETACH_REQUEST = 3,
  TRACKING_AREA_UPDATE_REQUEST = 4,
  LOCATION_UPDATE_REQUEST = 5,
  AUTHENTICATION_AND_CIPHERING_RESPONSE = 6,
  REGISTRATION_REQUEST = 7,
  DEREGISTRATION_REQUEST = 8,
  CM_REESTABLISHMENT_REQUEST = 9,
  CM_SERVICE_REQUEST = 10,
  IMSI_DETACH_INDICATION = 11,
  THREAT_IDENTIFIER_FALSE = 12,
  THREAT_IDENTIFIER_TRUE = 13,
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
[[nodiscard]] static inline std::string toString(NasProtocolMessage val) {
  switch(val) {
  case NasProtocolMessage::UNKNOWN:
    return "UNKNOWN";
  case NasProtocolMessage::ATTACH_REQUEST:
    return "ATTACH_REQUEST";
  case NasProtocolMessage::IDENTITY_RESPONSE:
    return "IDENTITY_RESPONSE";
  case NasProtocolMessage::DETACH_REQUEST:
    return "DETACH_REQUEST";
  case NasProtocolMessage::TRACKING_AREA_UPDATE_REQUEST:
    return "TRACKING_AREA_UPDATE_REQUEST";
  case NasProtocolMessage::LOCATION_UPDATE_REQUEST:
    return "LOCATION_UPDATE_REQUEST";
  case NasProtocolMessage::AUTHENTICATION_AND_CIPHERING_RESPONSE:
    return "AUTHENTICATION_AND_CIPHERING_RESPONSE";
  case NasProtocolMessage::REGISTRATION_REQUEST:
    return "REGISTRATION_REQUEST";
  case NasProtocolMessage::DEREGISTRATION_REQUEST:
    return "DEREGISTRATION_REQUEST";
  case NasProtocolMessage::CM_REESTABLISHMENT_REQUEST:
    return "CM_REESTABLISHMENT_REQUEST";
  case NasProtocolMessage::CM_SERVICE_REQUEST:
    return "CM_SERVICE_REQUEST";
  case NasProtocolMessage::IMSI_DETACH_INDICATION:
    return "IMSI_DETACH_INDICATION";
  case NasProtocolMessage::THREAT_IDENTIFIER_FALSE:
    return "THREAT_IDENTIFIER_FALSE";
  case NasProtocolMessage::THREAT_IDENTIFIER_TRUE:
    return "THREAT_IDENTIFIER_TRUE";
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
constexpr inline std::array<aidl::android::hardware::radio::network::NasProtocolMessage, 14> enum_values<aidl::android::hardware::radio::network::NasProtocolMessage> = {
  aidl::android::hardware::radio::network::NasProtocolMessage::UNKNOWN,
  aidl::android::hardware::radio::network::NasProtocolMessage::ATTACH_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::IDENTITY_RESPONSE,
  aidl::android::hardware::radio::network::NasProtocolMessage::DETACH_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::TRACKING_AREA_UPDATE_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::LOCATION_UPDATE_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::AUTHENTICATION_AND_CIPHERING_RESPONSE,
  aidl::android::hardware::radio::network::NasProtocolMessage::REGISTRATION_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::DEREGISTRATION_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::CM_REESTABLISHMENT_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::CM_SERVICE_REQUEST,
  aidl::android::hardware::radio::network::NasProtocolMessage::IMSI_DETACH_INDICATION,
  aidl::android::hardware::radio::network::NasProtocolMessage::THREAT_IDENTIFIER_FALSE,
  aidl::android::hardware::radio::network::NasProtocolMessage::THREAT_IDENTIFIER_TRUE,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
