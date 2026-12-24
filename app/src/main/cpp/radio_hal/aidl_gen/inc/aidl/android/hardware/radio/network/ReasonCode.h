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
enum class ReasonCode : int32_t {
  UNSPECIFIED = 0,
  DOWNGRADE_WEAK_CIPHER_SUITES_OFFERED = 1,
  DOWNGRADE_HIGHER_RAT_REJECTED = 2,
  DOWNGRADE_SIGNAL_STRENGTH_ANOMALY = 3,
  DOWNGRADE_FORCED_HANDOVER = 4,
  IMPRISONMENT_CELL_RESELECTION_FAILURE = 5,
  IMPRISONMENT_NEIGHBOR_LIST_EMPTY_OR_INVALID = 6,
  IMPRISONMENT_BARRING_OF_OTHER_CELLS = 7,
  IMPRISONMENT_REJECTED_FROM_NEIGHBORS = 8,
  DOS_EXCESSIVE_PAGING_RATE = 9,
  DOS_CONNECTION_SETUP_FAIL_LOOP = 10,
  DOS_AUTHENTICATION_REQUEST_FLOOD = 11,
  DOS_DETACH_ATTACH_CYCLE = 12,
  ATTRACTIVE_CELL_VERY_HIGH_RX_LEVEL = 13,
  ATTRACTIVE_CELL_UNEXPECTED_PLMN_ID = 14,
  ATTRACTIVE_CELL_MISSING_NEIGHBOR_INFO = 15,
  ATTRACTIVE_CELL_IMSI_CATCHER_PARAMETERS = 16,
  JAMMING_WIDEBAND_INTERFERENCE = 17,
  JAMMING_NARROWBAND_INTERFERENCE = 18,
  JAMMING_SNR_DEGRADATION = 19,
  LOCATION_FREQUENT_TRACKING_AREA_UPDATES = 20,
  LOCATION_SILENT_SMS_DETECTED = 21,
  LOCATION_PAGING_WITHOUT_FOLLOWUP = 22,
  UNAUTH_SMS_INTEGRITY_CHECK_FAILED = 23,
  UNAUTH_SMS_MISSING_SECURITY_HEADERS = 24,
  UNAUTH_SMS_UNTRUSTED_SME = 25,
  UNAUTH_SMS_KNOWN_SPOOFING_METHOD = 26,
  UNAUTH_EMERGENCY_SOURCE_CELL_NOT_AUTHENTICATED = 27,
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
[[nodiscard]] static inline std::string toString(ReasonCode val) {
  switch(val) {
  case ReasonCode::UNSPECIFIED:
    return "UNSPECIFIED";
  case ReasonCode::DOWNGRADE_WEAK_CIPHER_SUITES_OFFERED:
    return "DOWNGRADE_WEAK_CIPHER_SUITES_OFFERED";
  case ReasonCode::DOWNGRADE_HIGHER_RAT_REJECTED:
    return "DOWNGRADE_HIGHER_RAT_REJECTED";
  case ReasonCode::DOWNGRADE_SIGNAL_STRENGTH_ANOMALY:
    return "DOWNGRADE_SIGNAL_STRENGTH_ANOMALY";
  case ReasonCode::DOWNGRADE_FORCED_HANDOVER:
    return "DOWNGRADE_FORCED_HANDOVER";
  case ReasonCode::IMPRISONMENT_CELL_RESELECTION_FAILURE:
    return "IMPRISONMENT_CELL_RESELECTION_FAILURE";
  case ReasonCode::IMPRISONMENT_NEIGHBOR_LIST_EMPTY_OR_INVALID:
    return "IMPRISONMENT_NEIGHBOR_LIST_EMPTY_OR_INVALID";
  case ReasonCode::IMPRISONMENT_BARRING_OF_OTHER_CELLS:
    return "IMPRISONMENT_BARRING_OF_OTHER_CELLS";
  case ReasonCode::IMPRISONMENT_REJECTED_FROM_NEIGHBORS:
    return "IMPRISONMENT_REJECTED_FROM_NEIGHBORS";
  case ReasonCode::DOS_EXCESSIVE_PAGING_RATE:
    return "DOS_EXCESSIVE_PAGING_RATE";
  case ReasonCode::DOS_CONNECTION_SETUP_FAIL_LOOP:
    return "DOS_CONNECTION_SETUP_FAIL_LOOP";
  case ReasonCode::DOS_AUTHENTICATION_REQUEST_FLOOD:
    return "DOS_AUTHENTICATION_REQUEST_FLOOD";
  case ReasonCode::DOS_DETACH_ATTACH_CYCLE:
    return "DOS_DETACH_ATTACH_CYCLE";
  case ReasonCode::ATTRACTIVE_CELL_VERY_HIGH_RX_LEVEL:
    return "ATTRACTIVE_CELL_VERY_HIGH_RX_LEVEL";
  case ReasonCode::ATTRACTIVE_CELL_UNEXPECTED_PLMN_ID:
    return "ATTRACTIVE_CELL_UNEXPECTED_PLMN_ID";
  case ReasonCode::ATTRACTIVE_CELL_MISSING_NEIGHBOR_INFO:
    return "ATTRACTIVE_CELL_MISSING_NEIGHBOR_INFO";
  case ReasonCode::ATTRACTIVE_CELL_IMSI_CATCHER_PARAMETERS:
    return "ATTRACTIVE_CELL_IMSI_CATCHER_PARAMETERS";
  case ReasonCode::JAMMING_WIDEBAND_INTERFERENCE:
    return "JAMMING_WIDEBAND_INTERFERENCE";
  case ReasonCode::JAMMING_NARROWBAND_INTERFERENCE:
    return "JAMMING_NARROWBAND_INTERFERENCE";
  case ReasonCode::JAMMING_SNR_DEGRADATION:
    return "JAMMING_SNR_DEGRADATION";
  case ReasonCode::LOCATION_FREQUENT_TRACKING_AREA_UPDATES:
    return "LOCATION_FREQUENT_TRACKING_AREA_UPDATES";
  case ReasonCode::LOCATION_SILENT_SMS_DETECTED:
    return "LOCATION_SILENT_SMS_DETECTED";
  case ReasonCode::LOCATION_PAGING_WITHOUT_FOLLOWUP:
    return "LOCATION_PAGING_WITHOUT_FOLLOWUP";
  case ReasonCode::UNAUTH_SMS_INTEGRITY_CHECK_FAILED:
    return "UNAUTH_SMS_INTEGRITY_CHECK_FAILED";
  case ReasonCode::UNAUTH_SMS_MISSING_SECURITY_HEADERS:
    return "UNAUTH_SMS_MISSING_SECURITY_HEADERS";
  case ReasonCode::UNAUTH_SMS_UNTRUSTED_SME:
    return "UNAUTH_SMS_UNTRUSTED_SME";
  case ReasonCode::UNAUTH_SMS_KNOWN_SPOOFING_METHOD:
    return "UNAUTH_SMS_KNOWN_SPOOFING_METHOD";
  case ReasonCode::UNAUTH_EMERGENCY_SOURCE_CELL_NOT_AUTHENTICATED:
    return "UNAUTH_EMERGENCY_SOURCE_CELL_NOT_AUTHENTICATED";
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
constexpr inline std::array<aidl::android::hardware::radio::network::ReasonCode, 28> enum_values<aidl::android::hardware::radio::network::ReasonCode> = {
  aidl::android::hardware::radio::network::ReasonCode::UNSPECIFIED,
  aidl::android::hardware::radio::network::ReasonCode::DOWNGRADE_WEAK_CIPHER_SUITES_OFFERED,
  aidl::android::hardware::radio::network::ReasonCode::DOWNGRADE_HIGHER_RAT_REJECTED,
  aidl::android::hardware::radio::network::ReasonCode::DOWNGRADE_SIGNAL_STRENGTH_ANOMALY,
  aidl::android::hardware::radio::network::ReasonCode::DOWNGRADE_FORCED_HANDOVER,
  aidl::android::hardware::radio::network::ReasonCode::IMPRISONMENT_CELL_RESELECTION_FAILURE,
  aidl::android::hardware::radio::network::ReasonCode::IMPRISONMENT_NEIGHBOR_LIST_EMPTY_OR_INVALID,
  aidl::android::hardware::radio::network::ReasonCode::IMPRISONMENT_BARRING_OF_OTHER_CELLS,
  aidl::android::hardware::radio::network::ReasonCode::IMPRISONMENT_REJECTED_FROM_NEIGHBORS,
  aidl::android::hardware::radio::network::ReasonCode::DOS_EXCESSIVE_PAGING_RATE,
  aidl::android::hardware::radio::network::ReasonCode::DOS_CONNECTION_SETUP_FAIL_LOOP,
  aidl::android::hardware::radio::network::ReasonCode::DOS_AUTHENTICATION_REQUEST_FLOOD,
  aidl::android::hardware::radio::network::ReasonCode::DOS_DETACH_ATTACH_CYCLE,
  aidl::android::hardware::radio::network::ReasonCode::ATTRACTIVE_CELL_VERY_HIGH_RX_LEVEL,
  aidl::android::hardware::radio::network::ReasonCode::ATTRACTIVE_CELL_UNEXPECTED_PLMN_ID,
  aidl::android::hardware::radio::network::ReasonCode::ATTRACTIVE_CELL_MISSING_NEIGHBOR_INFO,
  aidl::android::hardware::radio::network::ReasonCode::ATTRACTIVE_CELL_IMSI_CATCHER_PARAMETERS,
  aidl::android::hardware::radio::network::ReasonCode::JAMMING_WIDEBAND_INTERFERENCE,
  aidl::android::hardware::radio::network::ReasonCode::JAMMING_NARROWBAND_INTERFERENCE,
  aidl::android::hardware::radio::network::ReasonCode::JAMMING_SNR_DEGRADATION,
  aidl::android::hardware::radio::network::ReasonCode::LOCATION_FREQUENT_TRACKING_AREA_UPDATES,
  aidl::android::hardware::radio::network::ReasonCode::LOCATION_SILENT_SMS_DETECTED,
  aidl::android::hardware::radio::network::ReasonCode::LOCATION_PAGING_WITHOUT_FOLLOWUP,
  aidl::android::hardware::radio::network::ReasonCode::UNAUTH_SMS_INTEGRITY_CHECK_FAILED,
  aidl::android::hardware::radio::network::ReasonCode::UNAUTH_SMS_MISSING_SECURITY_HEADERS,
  aidl::android::hardware::radio::network::ReasonCode::UNAUTH_SMS_UNTRUSTED_SME,
  aidl::android::hardware::radio::network::ReasonCode::UNAUTH_SMS_KNOWN_SPOOFING_METHOD,
  aidl::android::hardware::radio::network::ReasonCode::UNAUTH_EMERGENCY_SOURCE_CELL_NOT_AUTHENTICATED,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
