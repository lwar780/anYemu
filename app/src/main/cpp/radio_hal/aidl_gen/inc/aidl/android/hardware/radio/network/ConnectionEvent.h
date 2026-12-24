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
enum class ConnectionEvent : int32_t {
  CS_SIGNALLING_GSM = 0,
  PS_SIGNALLING_GPRS = 1,
  CS_SIGNALLING_3G = 2,
  PS_SIGNALLING_3G = 3,
  NAS_SIGNALLING_LTE = 4,
  AS_SIGNALLING_LTE __attribute__((deprecated("For signalling reporting, used only prior to radio hal version 5.0"))) = 5,
  AS_SIGNALLING_LTE_DRB = 16,
  AS_SIGNALLING_LTE_NON_DRB = 17,
  VOLTE_SIP = 6,
  VOLTE_SIP_SOS = 7,
  VOLTE_RTP = 8,
  VOLTE_RTP_SOS = 9,
  NAS_SIGNALLING_5G = 10,
  AS_SIGNALLING_5G __attribute__((deprecated("For signalling reporting, used only prior to radio hal version 5.0"))) = 11,
  AS_SIGNALLING_5G_DRB = 18,
  AS_SIGNALLING_5G_NON_DRB = 19,
  VONR_SIP = 12,
  VONR_SIP_SOS = 13,
  VONR_RTP = 14,
  VONR_RTP_SOS = 15,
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
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
[[nodiscard]] static inline std::string toString(ConnectionEvent val) {
  switch(val) {
  case ConnectionEvent::CS_SIGNALLING_GSM:
    return "CS_SIGNALLING_GSM";
  case ConnectionEvent::PS_SIGNALLING_GPRS:
    return "PS_SIGNALLING_GPRS";
  case ConnectionEvent::CS_SIGNALLING_3G:
    return "CS_SIGNALLING_3G";
  case ConnectionEvent::PS_SIGNALLING_3G:
    return "PS_SIGNALLING_3G";
  case ConnectionEvent::NAS_SIGNALLING_LTE:
    return "NAS_SIGNALLING_LTE";
  case ConnectionEvent::AS_SIGNALLING_LTE:
    return "AS_SIGNALLING_LTE";
  case ConnectionEvent::AS_SIGNALLING_LTE_DRB:
    return "AS_SIGNALLING_LTE_DRB";
  case ConnectionEvent::AS_SIGNALLING_LTE_NON_DRB:
    return "AS_SIGNALLING_LTE_NON_DRB";
  case ConnectionEvent::VOLTE_SIP:
    return "VOLTE_SIP";
  case ConnectionEvent::VOLTE_SIP_SOS:
    return "VOLTE_SIP_SOS";
  case ConnectionEvent::VOLTE_RTP:
    return "VOLTE_RTP";
  case ConnectionEvent::VOLTE_RTP_SOS:
    return "VOLTE_RTP_SOS";
  case ConnectionEvent::NAS_SIGNALLING_5G:
    return "NAS_SIGNALLING_5G";
  case ConnectionEvent::AS_SIGNALLING_5G:
    return "AS_SIGNALLING_5G";
  case ConnectionEvent::AS_SIGNALLING_5G_DRB:
    return "AS_SIGNALLING_5G_DRB";
  case ConnectionEvent::AS_SIGNALLING_5G_NON_DRB:
    return "AS_SIGNALLING_5G_NON_DRB";
  case ConnectionEvent::VONR_SIP:
    return "VONR_SIP";
  case ConnectionEvent::VONR_SIP_SOS:
    return "VONR_SIP_SOS";
  case ConnectionEvent::VONR_RTP:
    return "VONR_RTP";
  case ConnectionEvent::VONR_RTP_SOS:
    return "VONR_RTP_SOS";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
#pragma clang diagnostic pop
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
template <>
constexpr inline std::array<aidl::android::hardware::radio::network::ConnectionEvent, 20> enum_values<aidl::android::hardware::radio::network::ConnectionEvent> = {
  aidl::android::hardware::radio::network::ConnectionEvent::CS_SIGNALLING_GSM,
  aidl::android::hardware::radio::network::ConnectionEvent::PS_SIGNALLING_GPRS,
  aidl::android::hardware::radio::network::ConnectionEvent::CS_SIGNALLING_3G,
  aidl::android::hardware::radio::network::ConnectionEvent::PS_SIGNALLING_3G,
  aidl::android::hardware::radio::network::ConnectionEvent::NAS_SIGNALLING_LTE,
  aidl::android::hardware::radio::network::ConnectionEvent::AS_SIGNALLING_LTE,
  aidl::android::hardware::radio::network::ConnectionEvent::AS_SIGNALLING_LTE_DRB,
  aidl::android::hardware::radio::network::ConnectionEvent::AS_SIGNALLING_LTE_NON_DRB,
  aidl::android::hardware::radio::network::ConnectionEvent::VOLTE_SIP,
  aidl::android::hardware::radio::network::ConnectionEvent::VOLTE_SIP_SOS,
  aidl::android::hardware::radio::network::ConnectionEvent::VOLTE_RTP,
  aidl::android::hardware::radio::network::ConnectionEvent::VOLTE_RTP_SOS,
  aidl::android::hardware::radio::network::ConnectionEvent::NAS_SIGNALLING_5G,
  aidl::android::hardware::radio::network::ConnectionEvent::AS_SIGNALLING_5G,
  aidl::android::hardware::radio::network::ConnectionEvent::AS_SIGNALLING_5G_DRB,
  aidl::android::hardware::radio::network::ConnectionEvent::AS_SIGNALLING_5G_NON_DRB,
  aidl::android::hardware::radio::network::ConnectionEvent::VONR_SIP,
  aidl::android::hardware::radio::network::ConnectionEvent::VONR_SIP_SOS,
  aidl::android::hardware::radio::network::ConnectionEvent::VONR_RTP,
  aidl::android::hardware::radio::network::ConnectionEvent::VONR_RTP_SOS,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
