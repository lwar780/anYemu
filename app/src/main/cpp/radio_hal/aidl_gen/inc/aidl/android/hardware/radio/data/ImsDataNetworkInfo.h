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
#include <aidl/android/hardware/radio/data/DataNetworkState.h>
#include <aidl/android/hardware/radio/data/TransportType.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class ImsDataNetworkInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::AccessNetwork accessNetwork = ::aidl::android::hardware::radio::AccessNetwork::UNKNOWN;
  ::aidl::android::hardware::radio::data::DataNetworkState dataNetworkState = ::aidl::android::hardware::radio::data::DataNetworkState::UNKNOWN;
  ::aidl::android::hardware::radio::data::TransportType physicalTransportType = ::aidl::android::hardware::radio::data::TransportType::WWAN;
  int32_t physicalNetworkModemId = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ImsDataNetworkInfo& _rhs) const {
    return std::tie(accessNetwork, dataNetworkState, physicalTransportType, physicalNetworkModemId) == std::tie(_rhs.accessNetwork, _rhs.dataNetworkState, _rhs.physicalTransportType, _rhs.physicalNetworkModemId);
  }
  inline bool operator<(const ImsDataNetworkInfo& _rhs) const {
    return std::tie(accessNetwork, dataNetworkState, physicalTransportType, physicalNetworkModemId) < std::tie(_rhs.accessNetwork, _rhs.dataNetworkState, _rhs.physicalTransportType, _rhs.physicalNetworkModemId);
  }
  inline bool operator!=(const ImsDataNetworkInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ImsDataNetworkInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ImsDataNetworkInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ImsDataNetworkInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ImsDataNetworkInfo{";
    _aidl_os << "accessNetwork: " << ::android::internal::ToString(accessNetwork);
    _aidl_os << ", dataNetworkState: " << ::android::internal::ToString(dataNetworkState);
    _aidl_os << ", physicalTransportType: " << ::android::internal::ToString(physicalTransportType);
    _aidl_os << ", physicalNetworkModemId: " << ::android::internal::ToString(physicalNetworkModemId);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
