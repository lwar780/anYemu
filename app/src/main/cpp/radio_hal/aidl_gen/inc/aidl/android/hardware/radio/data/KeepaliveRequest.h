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
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class KeepaliveRequest {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t type = 0;
  std::vector<uint8_t> sourceAddress;
  int32_t sourcePort = 0;
  std::vector<uint8_t> destinationAddress;
  int32_t destinationPort = 0;
  int32_t maxKeepaliveIntervalMillis = 0;
  int32_t cid = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const KeepaliveRequest& _rhs) const {
    return std::tie(type, sourceAddress, sourcePort, destinationAddress, destinationPort, maxKeepaliveIntervalMillis, cid) == std::tie(_rhs.type, _rhs.sourceAddress, _rhs.sourcePort, _rhs.destinationAddress, _rhs.destinationPort, _rhs.maxKeepaliveIntervalMillis, _rhs.cid);
  }
  inline bool operator<(const KeepaliveRequest& _rhs) const {
    return std::tie(type, sourceAddress, sourcePort, destinationAddress, destinationPort, maxKeepaliveIntervalMillis, cid) < std::tie(_rhs.type, _rhs.sourceAddress, _rhs.sourcePort, _rhs.destinationAddress, _rhs.destinationPort, _rhs.maxKeepaliveIntervalMillis, _rhs.cid);
  }
  inline bool operator!=(const KeepaliveRequest& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const KeepaliveRequest& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const KeepaliveRequest& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const KeepaliveRequest& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { TYPE_NATT_IPV4 = 0 };
  enum : int32_t { TYPE_NATT_IPV6 = 1 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "KeepaliveRequest{";
    _aidl_os << "type: " << ::android::internal::ToString(type);
    _aidl_os << ", sourceAddress: " << ::android::internal::ToString(sourceAddress);
    _aidl_os << ", sourcePort: " << ::android::internal::ToString(sourcePort);
    _aidl_os << ", destinationAddress: " << ::android::internal::ToString(destinationAddress);
    _aidl_os << ", destinationPort: " << ::android::internal::ToString(destinationPort);
    _aidl_os << ", maxKeepaliveIntervalMillis: " << ::android::internal::ToString(maxKeepaliveIntervalMillis);
    _aidl_os << ", cid: " << ::android::internal::ToString(cid);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
