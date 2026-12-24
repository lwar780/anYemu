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
#include <aidl/android/hardware/radio/RadioError.h>
#include <aidl/android/hardware/radio/network/CellInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class CellInfo;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class NetworkScanResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t status = 0;
  ::aidl::android::hardware::radio::RadioError error = ::aidl::android::hardware::radio::RadioError::NONE;
  std::vector<::aidl::android::hardware::radio::network::CellInfo> networkInfos;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const NetworkScanResult& _rhs) const {
    return std::tie(status, error, networkInfos) == std::tie(_rhs.status, _rhs.error, _rhs.networkInfos);
  }
  inline bool operator<(const NetworkScanResult& _rhs) const {
    return std::tie(status, error, networkInfos) < std::tie(_rhs.status, _rhs.error, _rhs.networkInfos);
  }
  inline bool operator!=(const NetworkScanResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const NetworkScanResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const NetworkScanResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const NetworkScanResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { SCAN_STATUS_PARTIAL = 1 };
  enum : int32_t { SCAN_STATUS_COMPLETE = 2 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "NetworkScanResult{";
    _aidl_os << "status: " << ::android::internal::ToString(status);
    _aidl_os << ", error: " << ::android::internal::ToString(error);
    _aidl_os << ", networkInfos: " << ::android::internal::ToString(networkInfos);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
