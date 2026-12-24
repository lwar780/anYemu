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
#include <aidl/android/hardware/radio/network/OperatorInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class OperatorInfo;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CellIdentityCdma {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) networkId = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) systemId = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) baseStationId = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) longitude = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) latitude = 0;
  ::aidl::android::hardware::radio::network::OperatorInfo __attribute__((deprecated("Legacy CDMA is unsupported."))) operatorNames;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellIdentityCdma& _rhs) const {
    return std::tie(networkId, systemId, baseStationId, longitude, latitude, operatorNames) == std::tie(_rhs.networkId, _rhs.systemId, _rhs.baseStationId, _rhs.longitude, _rhs.latitude, _rhs.operatorNames);
  }
  inline bool operator<(const CellIdentityCdma& _rhs) const {
    return std::tie(networkId, systemId, baseStationId, longitude, latitude, operatorNames) < std::tie(_rhs.networkId, _rhs.systemId, _rhs.baseStationId, _rhs.longitude, _rhs.latitude, _rhs.operatorNames);
  }
  inline bool operator!=(const CellIdentityCdma& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellIdentityCdma& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellIdentityCdma& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellIdentityCdma& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellIdentityCdma{";
    _aidl_os << "networkId: " << ::android::internal::ToString(networkId);
    _aidl_os << ", systemId: " << ::android::internal::ToString(systemId);
    _aidl_os << ", baseStationId: " << ::android::internal::ToString(baseStationId);
    _aidl_os << ", longitude: " << ::android::internal::ToString(longitude);
    _aidl_os << ", latitude: " << ::android::internal::ToString(latitude);
    _aidl_os << ", operatorNames: " << ::android::internal::ToString(operatorNames);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
