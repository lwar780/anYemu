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
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#include <aidl/android/hardware/radio/data/OsAppId.h>
#include <aidl/android/hardware/radio/data/TrafficDescriptor.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class OsAppId;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class TrafficDescriptor {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  enum class ConnectionCapability : int8_t {
    UNKNOWN = 0,
    IMS = 1,
    MMS = 2,
    SUPL = 4,
    INTERNET = 8,
    LCS_USER_PLANE_POSITIONING = 16,
    IOT_DELAY_TOLERANT = -95,
    IOT_NON_DELAY_TOLERANT = -94,
    DOWNLINK_STREAMING = -93,
    UPLINK_STREAMING = -92,
    VEHICULAR_COMMUNICATIONS = -91,
    REAL_TIME_INTERACTIVE = -90,
    UNIFIED_COMMUNICATIONS = -89,
    BACKGROUND = -88,
    MISSION_CRITICAL_COMMUNICATIONS = -87,
    TIME_CRITICAL_COMMUNICATIONS = -86,
    LOW_LATENCY_LOSS_TOLERANT_UNACK = -85,
  };

  std::optional<std::string> dnn;
  std::optional<::aidl::android::hardware::radio::data::OsAppId> osAppId;
  ::aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability connectionCapability = ::aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::UNKNOWN;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const TrafficDescriptor& _rhs) const {
    return std::tie(dnn, osAppId, connectionCapability) == std::tie(_rhs.dnn, _rhs.osAppId, _rhs.connectionCapability);
  }
  inline bool operator<(const TrafficDescriptor& _rhs) const {
    return std::tie(dnn, osAppId, connectionCapability) < std::tie(_rhs.dnn, _rhs.osAppId, _rhs.connectionCapability);
  }
  inline bool operator!=(const TrafficDescriptor& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const TrafficDescriptor& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const TrafficDescriptor& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const TrafficDescriptor& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "TrafficDescriptor{";
    _aidl_os << "dnn: " << ::android::internal::ToString(dnn);
    _aidl_os << ", osAppId: " << ::android::internal::ToString(osAppId);
    _aidl_os << ", connectionCapability: " << ::android::internal::ToString(connectionCapability);
    _aidl_os << "}";
    return _aidl_os.str();
  }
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
[[nodiscard]] static inline std::string toString(TrafficDescriptor::ConnectionCapability val) {
  switch(val) {
  case TrafficDescriptor::ConnectionCapability::UNKNOWN:
    return "UNKNOWN";
  case TrafficDescriptor::ConnectionCapability::IMS:
    return "IMS";
  case TrafficDescriptor::ConnectionCapability::MMS:
    return "MMS";
  case TrafficDescriptor::ConnectionCapability::SUPL:
    return "SUPL";
  case TrafficDescriptor::ConnectionCapability::INTERNET:
    return "INTERNET";
  case TrafficDescriptor::ConnectionCapability::LCS_USER_PLANE_POSITIONING:
    return "LCS_USER_PLANE_POSITIONING";
  case TrafficDescriptor::ConnectionCapability::IOT_DELAY_TOLERANT:
    return "IOT_DELAY_TOLERANT";
  case TrafficDescriptor::ConnectionCapability::IOT_NON_DELAY_TOLERANT:
    return "IOT_NON_DELAY_TOLERANT";
  case TrafficDescriptor::ConnectionCapability::DOWNLINK_STREAMING:
    return "DOWNLINK_STREAMING";
  case TrafficDescriptor::ConnectionCapability::UPLINK_STREAMING:
    return "UPLINK_STREAMING";
  case TrafficDescriptor::ConnectionCapability::VEHICULAR_COMMUNICATIONS:
    return "VEHICULAR_COMMUNICATIONS";
  case TrafficDescriptor::ConnectionCapability::REAL_TIME_INTERACTIVE:
    return "REAL_TIME_INTERACTIVE";
  case TrafficDescriptor::ConnectionCapability::UNIFIED_COMMUNICATIONS:
    return "UNIFIED_COMMUNICATIONS";
  case TrafficDescriptor::ConnectionCapability::BACKGROUND:
    return "BACKGROUND";
  case TrafficDescriptor::ConnectionCapability::MISSION_CRITICAL_COMMUNICATIONS:
    return "MISSION_CRITICAL_COMMUNICATIONS";
  case TrafficDescriptor::ConnectionCapability::TIME_CRITICAL_COMMUNICATIONS:
    return "TIME_CRITICAL_COMMUNICATIONS";
  case TrafficDescriptor::ConnectionCapability::LOW_LATENCY_LOSS_TOLERANT_UNACK:
    return "LOW_LATENCY_LOSS_TOLERANT_UNACK";
  default:
    return std::to_string(static_cast<int8_t>(val));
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
constexpr inline std::array<aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability, 17> enum_values<aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability> = {
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::UNKNOWN,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::IMS,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::MMS,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::SUPL,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::INTERNET,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::LCS_USER_PLANE_POSITIONING,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::IOT_DELAY_TOLERANT,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::IOT_NON_DELAY_TOLERANT,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::DOWNLINK_STREAMING,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::UPLINK_STREAMING,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::VEHICULAR_COMMUNICATIONS,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::REAL_TIME_INTERACTIVE,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::UNIFIED_COMMUNICATIONS,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::BACKGROUND,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::MISSION_CRITICAL_COMMUNICATIONS,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::TIME_CRITICAL_COMMUNICATIONS,
  aidl::android::hardware::radio::data::TrafficDescriptor::ConnectionCapability::LOW_LATENCY_LOSS_TOLERANT_UNACK,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
