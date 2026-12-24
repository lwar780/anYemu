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
class SuppSvcNotification {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  bool isMT = false;
  int32_t code = 0;
  int32_t index = 0;
  int32_t type = 0;
  std::string number;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SuppSvcNotification& _rhs) const {
    return std::tie(isMT, code, index, type, number) == std::tie(_rhs.isMT, _rhs.code, _rhs.index, _rhs.type, _rhs.number);
  }
  inline bool operator<(const SuppSvcNotification& _rhs) const {
    return std::tie(isMT, code, index, type, number) < std::tie(_rhs.isMT, _rhs.code, _rhs.index, _rhs.type, _rhs.number);
  }
  inline bool operator!=(const SuppSvcNotification& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SuppSvcNotification& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SuppSvcNotification& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SuppSvcNotification& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SuppSvcNotification{";
    _aidl_os << "isMT: " << ::android::internal::ToString(isMT);
    _aidl_os << ", code: " << ::android::internal::ToString(code);
    _aidl_os << ", index: " << ::android::internal::ToString(index);
    _aidl_os << ", type: " << ::android::internal::ToString(type);
    _aidl_os << ", number: " << ::android::internal::ToString(number);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
