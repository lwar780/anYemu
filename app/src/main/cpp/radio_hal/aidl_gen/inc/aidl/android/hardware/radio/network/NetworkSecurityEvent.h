/*
 * This file is auto-generated.  DO NOT MODIFY.
 * Using: radio_hal/regen.py
 *
 * DO NOT CHECK THIS FILE INTO A CODE TREE (e.g. git, etc..).
 * ALWAYS GENERATE THIS FILE FROM UPDATED AIDL COMPILER
 * AS A BUILD INTERMEDIATE ONLY. THIS IS NOT SOURCE CODE.
 */
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <android/binder_interface_utils.h>
#include <android/binder_parcelable_utils.h>
#include <android/binder_to_string.h>
#include <aidl/android/hardware/radio/RadioTechnology.h>
#include <aidl/android/hardware/radio/network/AlertCategory.h>
#include <aidl/android/hardware/radio/network/AlertStatus.h>
#include <aidl/android/hardware/radio/network/ReasonCode.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class NetworkSecurityEvent {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::AlertCategory alertCategory = ::aidl::android::hardware::radio::network::AlertCategory::UNSPECIFIED;
  ::aidl::android::hardware::radio::network::AlertStatus alertStatus = ::aidl::android::hardware::radio::network::AlertStatus::UNSPECIFIED;
  std::vector<::aidl::android::hardware::radio::network::ReasonCode> reasonCodes;
  int64_t cellId = 0L;
  int32_t physicalCellId = 0;
  int32_t arfcn = 0;
  std::string plmn;
  ::aidl::android::hardware::radio::RadioTechnology rat = ::aidl::android::hardware::radio::RadioTechnology::UNKNOWN;
  bool isEmergency = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const NetworkSecurityEvent& _rhs) const {
    return std::tie(alertCategory, alertStatus, reasonCodes, cellId, physicalCellId, arfcn, plmn, rat, isEmergency) == std::tie(_rhs.alertCategory, _rhs.alertStatus, _rhs.reasonCodes, _rhs.cellId, _rhs.physicalCellId, _rhs.arfcn, _rhs.plmn, _rhs.rat, _rhs.isEmergency);
  }
  inline bool operator<(const NetworkSecurityEvent& _rhs) const {
    return std::tie(alertCategory, alertStatus, reasonCodes, cellId, physicalCellId, arfcn, plmn, rat, isEmergency) < std::tie(_rhs.alertCategory, _rhs.alertStatus, _rhs.reasonCodes, _rhs.cellId, _rhs.physicalCellId, _rhs.arfcn, _rhs.plmn, _rhs.rat, _rhs.isEmergency);
  }
  inline bool operator!=(const NetworkSecurityEvent& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const NetworkSecurityEvent& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const NetworkSecurityEvent& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const NetworkSecurityEvent& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "NetworkSecurityEvent{";
    _aidl_os << "alertCategory: " << ::android::internal::ToString(alertCategory);
    _aidl_os << ", alertStatus: " << ::android::internal::ToString(alertStatus);
    _aidl_os << ", reasonCodes: " << ::android::internal::ToString(reasonCodes);
    _aidl_os << ", cellId: " << ::android::internal::ToString(cellId);
    _aidl_os << ", physicalCellId: " << ::android::internal::ToString(physicalCellId);
    _aidl_os << ", arfcn: " << ::android::internal::ToString(arfcn);
    _aidl_os << ", plmn: " << ::android::internal::ToString(plmn);
    _aidl_os << ", rat: " << ::android::internal::ToString(rat);
    _aidl_os << ", isEmergency: " << ::android::internal::ToString(isEmergency);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
