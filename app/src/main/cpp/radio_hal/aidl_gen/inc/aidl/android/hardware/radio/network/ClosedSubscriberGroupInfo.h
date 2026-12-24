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
class ClosedSubscriberGroupInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  bool csgIndication = false;
  std::string homeNodebName;
  int32_t csgIdentity = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ClosedSubscriberGroupInfo& _rhs) const {
    return std::tie(csgIndication, homeNodebName, csgIdentity) == std::tie(_rhs.csgIndication, _rhs.homeNodebName, _rhs.csgIdentity);
  }
  inline bool operator<(const ClosedSubscriberGroupInfo& _rhs) const {
    return std::tie(csgIndication, homeNodebName, csgIdentity) < std::tie(_rhs.csgIndication, _rhs.homeNodebName, _rhs.csgIdentity);
  }
  inline bool operator!=(const ClosedSubscriberGroupInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ClosedSubscriberGroupInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ClosedSubscriberGroupInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ClosedSubscriberGroupInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ClosedSubscriberGroupInfo{";
    _aidl_os << "csgIndication: " << ::android::internal::ToString(csgIndication);
    _aidl_os << ", homeNodebName: " << ::android::internal::ToString(homeNodebName);
    _aidl_os << ", csgIdentity: " << ::android::internal::ToString(csgIdentity);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
