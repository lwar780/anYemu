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
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class Cdma2000RegistrationInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) cssSupported = false;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) roamingIndicator = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) systemIsInPrl = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) defaultRoamingIndicator = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const Cdma2000RegistrationInfo& _rhs) const {
    return std::tie(cssSupported, roamingIndicator, systemIsInPrl, defaultRoamingIndicator) == std::tie(_rhs.cssSupported, _rhs.roamingIndicator, _rhs.systemIsInPrl, _rhs.defaultRoamingIndicator);
  }
  inline bool operator<(const Cdma2000RegistrationInfo& _rhs) const {
    return std::tie(cssSupported, roamingIndicator, systemIsInPrl, defaultRoamingIndicator) < std::tie(_rhs.cssSupported, _rhs.roamingIndicator, _rhs.systemIsInPrl, _rhs.defaultRoamingIndicator);
  }
  inline bool operator!=(const Cdma2000RegistrationInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const Cdma2000RegistrationInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const Cdma2000RegistrationInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const Cdma2000RegistrationInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { PRL_INDICATOR_NOT_REGISTERED __attribute__((deprecated("Legacy CDMA is unsupported."))) = -1 };
  enum : int32_t { PRL_INDICATOR_NOT_IN_PRL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { PRL_INDICATOR_IN_PRL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "Cdma2000RegistrationInfo{";
    _aidl_os << "cssSupported: " << ::android::internal::ToString(cssSupported);
    _aidl_os << ", roamingIndicator: " << ::android::internal::ToString(roamingIndicator);
    _aidl_os << ", systemIsInPrl: " << ::android::internal::ToString(systemIsInPrl);
    _aidl_os << ", defaultRoamingIndicator: " << ::android::internal::ToString(defaultRoamingIndicator);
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
