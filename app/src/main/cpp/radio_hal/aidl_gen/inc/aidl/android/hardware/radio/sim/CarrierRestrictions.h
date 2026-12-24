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
#include <aidl/android/hardware/radio/sim/Carrier.h>
#include <aidl/android/hardware/radio/sim/CarrierInfo.h>
#include <aidl/android/hardware/radio/sim/CarrierRestrictions.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::sim {
class Carrier;
class CarrierInfo;
}  // namespace aidl::android::hardware::radio::sim
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace sim {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CarrierRestrictions {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  enum class CarrierRestrictionStatus : int32_t {
    UNKNOWN = 0,
    NOT_RESTRICTED = 1,
    RESTRICTED = 2,
  };

  std::vector<::aidl::android::hardware::radio::sim::Carrier> __attribute__((deprecated("use @List<CarrierInfo> allowedCarrierInfoList"))) allowedCarriers;
  std::vector<::aidl::android::hardware::radio::sim::Carrier> __attribute__((deprecated("use @List<CarrierInfo> excludedCarrierInfoList"))) excludedCarriers;
  bool allowedCarriersPrioritized = false;
  ::aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus status = ::aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus::UNKNOWN;
  std::vector<::aidl::android::hardware::radio::sim::CarrierInfo> allowedCarrierInfoList = {};
  std::vector<::aidl::android::hardware::radio::sim::CarrierInfo> excludedCarrierInfoList = {};

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CarrierRestrictions& _rhs) const {
    return std::tie(allowedCarriers, excludedCarriers, allowedCarriersPrioritized, status, allowedCarrierInfoList, excludedCarrierInfoList) == std::tie(_rhs.allowedCarriers, _rhs.excludedCarriers, _rhs.allowedCarriersPrioritized, _rhs.status, _rhs.allowedCarrierInfoList, _rhs.excludedCarrierInfoList);
  }
  inline bool operator<(const CarrierRestrictions& _rhs) const {
    return std::tie(allowedCarriers, excludedCarriers, allowedCarriersPrioritized, status, allowedCarrierInfoList, excludedCarrierInfoList) < std::tie(_rhs.allowedCarriers, _rhs.excludedCarriers, _rhs.allowedCarriersPrioritized, _rhs.status, _rhs.allowedCarrierInfoList, _rhs.excludedCarrierInfoList);
  }
  inline bool operator!=(const CarrierRestrictions& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CarrierRestrictions& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CarrierRestrictions& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CarrierRestrictions& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CarrierRestrictions{";
    _aidl_os << "allowedCarriers: " << ::android::internal::ToString(allowedCarriers);
    _aidl_os << ", excludedCarriers: " << ::android::internal::ToString(excludedCarriers);
    _aidl_os << ", allowedCarriersPrioritized: " << ::android::internal::ToString(allowedCarriersPrioritized);
    _aidl_os << ", status: " << ::android::internal::ToString(status);
    _aidl_os << ", allowedCarrierInfoList: " << ::android::internal::ToString(allowedCarrierInfoList);
    _aidl_os << ", excludedCarrierInfoList: " << ::android::internal::ToString(excludedCarrierInfoList);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace sim {
[[nodiscard]] static inline std::string toString(CarrierRestrictions::CarrierRestrictionStatus val) {
  switch(val) {
  case CarrierRestrictions::CarrierRestrictionStatus::UNKNOWN:
    return "UNKNOWN";
  case CarrierRestrictions::CarrierRestrictionStatus::NOT_RESTRICTED:
    return "NOT_RESTRICTED";
  case CarrierRestrictions::CarrierRestrictionStatus::RESTRICTED:
    return "RESTRICTED";
  default:
    return std::to_string(static_cast<int32_t>(val));
  }
}
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
namespace ndk {
namespace internal {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++17-extensions"
template <>
constexpr inline std::array<aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus, 3> enum_values<aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus> = {
  aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus::UNKNOWN,
  aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus::NOT_RESTRICTED,
  aidl::android::hardware::radio::sim::CarrierRestrictions::CarrierRestrictionStatus::RESTRICTED,
};
#pragma clang diagnostic pop
}  // namespace internal
}  // namespace ndk
