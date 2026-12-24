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
enum class SecurityAlgorithm : int32_t {
  A50 = 0,
  A51 = 1,
  A52 = 2,
  A53 = 3,
  A54 = 4,
  GEA0 = 14,
  GEA1 = 15,
  GEA2 = 16,
  GEA3 = 17,
  GEA4 = 18,
  GEA5 = 19,
  UEA0 = 29,
  UEA1 = 30,
  UEA2 = 31,
  EEA0 = 41,
  EEA1 = 42,
  EEA2 = 43,
  EEA3 = 44,
  NEA0 = 55,
  NEA1 = 56,
  NEA2 = 57,
  NEA3 = 58,
  SIP_NO_IPSEC_CONFIG = 66,
  IMS_NULL = 67,
  SIP_NULL = 68,
  AES_GCM = 69,
  AES_GMAC = 70,
  AES_CBC = 71,
  DES_EDE3_CBC = 72,
  AES_EDE3_CBC = 73,
  HMAC_SHA1_96 = 74,
  HMAC_MD5_96 = 75,
  RTP = 85,
  SRTP_NULL = 86,
  SRTP_AES_COUNTER = 87,
  SRTP_AES_F8 = 88,
  SRTP_HMAC_SHA1 = 89,
  ENCR_AES_GCM_16 = 99,
  ENCR_AES_CBC = 100,
  AUTH_HMAC_SHA2_256_128 = 101,
  UNKNOWN = 113,
  OTHER = 114,
  ORYX = 124,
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
[[nodiscard]] static inline std::string toString(SecurityAlgorithm val) {
  switch(val) {
  case SecurityAlgorithm::A50:
    return "A50";
  case SecurityAlgorithm::A51:
    return "A51";
  case SecurityAlgorithm::A52:
    return "A52";
  case SecurityAlgorithm::A53:
    return "A53";
  case SecurityAlgorithm::A54:
    return "A54";
  case SecurityAlgorithm::GEA0:
    return "GEA0";
  case SecurityAlgorithm::GEA1:
    return "GEA1";
  case SecurityAlgorithm::GEA2:
    return "GEA2";
  case SecurityAlgorithm::GEA3:
    return "GEA3";
  case SecurityAlgorithm::GEA4:
    return "GEA4";
  case SecurityAlgorithm::GEA5:
    return "GEA5";
  case SecurityAlgorithm::UEA0:
    return "UEA0";
  case SecurityAlgorithm::UEA1:
    return "UEA1";
  case SecurityAlgorithm::UEA2:
    return "UEA2";
  case SecurityAlgorithm::EEA0:
    return "EEA0";
  case SecurityAlgorithm::EEA1:
    return "EEA1";
  case SecurityAlgorithm::EEA2:
    return "EEA2";
  case SecurityAlgorithm::EEA3:
    return "EEA3";
  case SecurityAlgorithm::NEA0:
    return "NEA0";
  case SecurityAlgorithm::NEA1:
    return "NEA1";
  case SecurityAlgorithm::NEA2:
    return "NEA2";
  case SecurityAlgorithm::NEA3:
    return "NEA3";
  case SecurityAlgorithm::SIP_NO_IPSEC_CONFIG:
    return "SIP_NO_IPSEC_CONFIG";
  case SecurityAlgorithm::IMS_NULL:
    return "IMS_NULL";
  case SecurityAlgorithm::SIP_NULL:
    return "SIP_NULL";
  case SecurityAlgorithm::AES_GCM:
    return "AES_GCM";
  case SecurityAlgorithm::AES_GMAC:
    return "AES_GMAC";
  case SecurityAlgorithm::AES_CBC:
    return "AES_CBC";
  case SecurityAlgorithm::DES_EDE3_CBC:
    return "DES_EDE3_CBC";
  case SecurityAlgorithm::AES_EDE3_CBC:
    return "AES_EDE3_CBC";
  case SecurityAlgorithm::HMAC_SHA1_96:
    return "HMAC_SHA1_96";
  case SecurityAlgorithm::HMAC_MD5_96:
    return "HMAC_MD5_96";
  case SecurityAlgorithm::RTP:
    return "RTP";
  case SecurityAlgorithm::SRTP_NULL:
    return "SRTP_NULL";
  case SecurityAlgorithm::SRTP_AES_COUNTER:
    return "SRTP_AES_COUNTER";
  case SecurityAlgorithm::SRTP_AES_F8:
    return "SRTP_AES_F8";
  case SecurityAlgorithm::SRTP_HMAC_SHA1:
    return "SRTP_HMAC_SHA1";
  case SecurityAlgorithm::ENCR_AES_GCM_16:
    return "ENCR_AES_GCM_16";
  case SecurityAlgorithm::ENCR_AES_CBC:
    return "ENCR_AES_CBC";
  case SecurityAlgorithm::AUTH_HMAC_SHA2_256_128:
    return "AUTH_HMAC_SHA2_256_128";
  case SecurityAlgorithm::UNKNOWN:
    return "UNKNOWN";
  case SecurityAlgorithm::OTHER:
    return "OTHER";
  case SecurityAlgorithm::ORYX:
    return "ORYX";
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
constexpr inline std::array<aidl::android::hardware::radio::network::SecurityAlgorithm, 43> enum_values<aidl::android::hardware::radio::network::SecurityAlgorithm> = {
  aidl::android::hardware::radio::network::SecurityAlgorithm::A50,
  aidl::android::hardware::radio::network::SecurityAlgorithm::A51,
  aidl::android::hardware::radio::network::SecurityAlgorithm::A52,
  aidl::android::hardware::radio::network::SecurityAlgorithm::A53,
  aidl::android::hardware::radio::network::SecurityAlgorithm::A54,
  aidl::android::hardware::radio::network::SecurityAlgorithm::GEA0,
  aidl::android::hardware::radio::network::SecurityAlgorithm::GEA1,
  aidl::android::hardware::radio::network::SecurityAlgorithm::GEA2,
  aidl::android::hardware::radio::network::SecurityAlgorithm::GEA3,
  aidl::android::hardware::radio::network::SecurityAlgorithm::GEA4,
  aidl::android::hardware::radio::network::SecurityAlgorithm::GEA5,
  aidl::android::hardware::radio::network::SecurityAlgorithm::UEA0,
  aidl::android::hardware::radio::network::SecurityAlgorithm::UEA1,
  aidl::android::hardware::radio::network::SecurityAlgorithm::UEA2,
  aidl::android::hardware::radio::network::SecurityAlgorithm::EEA0,
  aidl::android::hardware::radio::network::SecurityAlgorithm::EEA1,
  aidl::android::hardware::radio::network::SecurityAlgorithm::EEA2,
  aidl::android::hardware::radio::network::SecurityAlgorithm::EEA3,
  aidl::android::hardware::radio::network::SecurityAlgorithm::NEA0,
  aidl::android::hardware::radio::network::SecurityAlgorithm::NEA1,
  aidl::android::hardware::radio::network::SecurityAlgorithm::NEA2,
  aidl::android::hardware::radio::network::SecurityAlgorithm::NEA3,
  aidl::android::hardware::radio::network::SecurityAlgorithm::SIP_NO_IPSEC_CONFIG,
  aidl::android::hardware::radio::network::SecurityAlgorithm::IMS_NULL,
  aidl::android::hardware::radio::network::SecurityAlgorithm::SIP_NULL,
  aidl::android::hardware::radio::network::SecurityAlgorithm::AES_GCM,
  aidl::android::hardware::radio::network::SecurityAlgorithm::AES_GMAC,
  aidl::android::hardware::radio::network::SecurityAlgorithm::AES_CBC,
  aidl::android::hardware::radio::network::SecurityAlgorithm::DES_EDE3_CBC,
  aidl::android::hardware::radio::network::SecurityAlgorithm::AES_EDE3_CBC,
  aidl::android::hardware::radio::network::SecurityAlgorithm::HMAC_SHA1_96,
  aidl::android::hardware::radio::network::SecurityAlgorithm::HMAC_MD5_96,
  aidl::android::hardware::radio::network::SecurityAlgorithm::RTP,
  aidl::android::hardware::radio::network::SecurityAlgorithm::SRTP_NULL,
  aidl::android::hardware::radio::network::SecurityAlgorithm::SRTP_AES_COUNTER,
  aidl::android::hardware::radio::network::SecurityAlgorithm::SRTP_AES_F8,
  aidl::android::hardware::radio::network::SecurityAlgorithm::SRTP_HMAC_SHA1,
  aidl::android::hardware::radio::network::SecurityAlgorithm::ENCR_AES_GCM_16,
  aidl::android::hardware::radio::network::SecurityAlgorithm::ENCR_AES_CBC,
  aidl::android::hardware::radio::network::SecurityAlgorithm::AUTH_HMAC_SHA2_256_128,
  aidl::android::hardware::radio::network::SecurityAlgorithm::UNKNOWN,
  aidl::android::hardware::radio::network::SecurityAlgorithm::OTHER,
  aidl::android::hardware::radio::network::SecurityAlgorithm::ORYX,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
