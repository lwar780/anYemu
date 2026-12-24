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
#include <aidl/android/hardware/radio/AccessNetwork.h>
#include <aidl/android/hardware/radio/network/EmergencyScanType.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class EmergencyNetworkScanTrigger {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<::aidl::android::hardware::radio::AccessNetwork> accessNetwork;
  ::aidl::android::hardware::radio::network::EmergencyScanType scanType = ::aidl::android::hardware::radio::network::EmergencyScanType::NO_PREFERENCE;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const EmergencyNetworkScanTrigger& _rhs) const {
    return std::tie(accessNetwork, scanType) == std::tie(_rhs.accessNetwork, _rhs.scanType);
  }
  inline bool operator<(const EmergencyNetworkScanTrigger& _rhs) const {
    return std::tie(accessNetwork, scanType) < std::tie(_rhs.accessNetwork, _rhs.scanType);
  }
  inline bool operator!=(const EmergencyNetworkScanTrigger& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const EmergencyNetworkScanTrigger& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const EmergencyNetworkScanTrigger& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const EmergencyNetworkScanTrigger& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "EmergencyNetworkScanTrigger{";
    _aidl_os << "accessNetwork: " << ::android::internal::ToString(accessNetwork);
    _aidl_os << ", scanType: " << ::android::internal::ToString(scanType);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
