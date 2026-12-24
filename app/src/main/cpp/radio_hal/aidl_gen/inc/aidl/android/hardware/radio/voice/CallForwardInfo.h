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
namespace voice {
class CallForwardInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t status = 0;
  int32_t reason = 0;
  int32_t serviceClass = 0;
  int32_t toa = 0;
  std::string number;
  int32_t timeSeconds = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CallForwardInfo& _rhs) const {
    return std::tie(status, reason, serviceClass, toa, number, timeSeconds) == std::tie(_rhs.status, _rhs.reason, _rhs.serviceClass, _rhs.toa, _rhs.number, _rhs.timeSeconds);
  }
  inline bool operator<(const CallForwardInfo& _rhs) const {
    return std::tie(status, reason, serviceClass, toa, number, timeSeconds) < std::tie(_rhs.status, _rhs.reason, _rhs.serviceClass, _rhs.toa, _rhs.number, _rhs.timeSeconds);
  }
  inline bool operator!=(const CallForwardInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CallForwardInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CallForwardInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CallForwardInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { STATUS_DISABLE = 0 };
  enum : int32_t { STATUS_ENABLE = 1 };
  enum : int32_t { STATUS_INTERROGATE = 2 };
  enum : int32_t { STATUS_REGISTRATION = 3 };
  enum : int32_t { STATUS_ERASURE = 4 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CallForwardInfo{";
    _aidl_os << "status: " << ::android::internal::ToString(status);
    _aidl_os << ", reason: " << ::android::internal::ToString(reason);
    _aidl_os << ", serviceClass: " << ::android::internal::ToString(serviceClass);
    _aidl_os << ", toa: " << ::android::internal::ToString(toa);
    _aidl_os << ", number: " << ::android::internal::ToString(number);
    _aidl_os << ", timeSeconds: " << ::android::internal::ToString(timeSeconds);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace voice
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
