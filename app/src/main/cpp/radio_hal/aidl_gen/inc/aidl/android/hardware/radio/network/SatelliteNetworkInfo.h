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
#include <aidl/android/hardware/radio/network/NetworkInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class NetworkInfo;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class SatelliteNetworkInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<::aidl::android::hardware::radio::network::NetworkInfo> allowedPlmns;
  std::vector<::aidl::android::hardware::radio::network::NetworkInfo> disallowedPlmns;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SatelliteNetworkInfo& _rhs) const {
    return std::tie(allowedPlmns, disallowedPlmns) == std::tie(_rhs.allowedPlmns, _rhs.disallowedPlmns);
  }
  inline bool operator<(const SatelliteNetworkInfo& _rhs) const {
    return std::tie(allowedPlmns, disallowedPlmns) < std::tie(_rhs.allowedPlmns, _rhs.disallowedPlmns);
  }
  inline bool operator!=(const SatelliteNetworkInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SatelliteNetworkInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SatelliteNetworkInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SatelliteNetworkInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SatelliteNetworkInfo{";
    _aidl_os << "allowedPlmns: " << ::android::internal::ToString(allowedPlmns);
    _aidl_os << ", disallowedPlmns: " << ::android::internal::ToString(disallowedPlmns);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
