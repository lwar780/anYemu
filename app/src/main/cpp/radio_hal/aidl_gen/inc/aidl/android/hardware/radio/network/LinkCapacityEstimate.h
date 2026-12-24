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
namespace network {
class LinkCapacityEstimate {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t downlinkCapacityKbps = 0;
  int32_t uplinkCapacityKbps = 0;
  int32_t secondaryDownlinkCapacityKbps = 0;
  int32_t secondaryUplinkCapacityKbps = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const LinkCapacityEstimate& _rhs) const {
    return std::tie(downlinkCapacityKbps, uplinkCapacityKbps, secondaryDownlinkCapacityKbps, secondaryUplinkCapacityKbps) == std::tie(_rhs.downlinkCapacityKbps, _rhs.uplinkCapacityKbps, _rhs.secondaryDownlinkCapacityKbps, _rhs.secondaryUplinkCapacityKbps);
  }
  inline bool operator<(const LinkCapacityEstimate& _rhs) const {
    return std::tie(downlinkCapacityKbps, uplinkCapacityKbps, secondaryDownlinkCapacityKbps, secondaryUplinkCapacityKbps) < std::tie(_rhs.downlinkCapacityKbps, _rhs.uplinkCapacityKbps, _rhs.secondaryDownlinkCapacityKbps, _rhs.secondaryUplinkCapacityKbps);
  }
  inline bool operator!=(const LinkCapacityEstimate& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const LinkCapacityEstimate& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const LinkCapacityEstimate& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const LinkCapacityEstimate& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "LinkCapacityEstimate{";
    _aidl_os << "downlinkCapacityKbps: " << ::android::internal::ToString(downlinkCapacityKbps);
    _aidl_os << ", uplinkCapacityKbps: " << ::android::internal::ToString(uplinkCapacityKbps);
    _aidl_os << ", secondaryDownlinkCapacityKbps: " << ::android::internal::ToString(secondaryDownlinkCapacityKbps);
    _aidl_os << ", secondaryUplinkCapacityKbps: " << ::android::internal::ToString(secondaryUplinkCapacityKbps);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
