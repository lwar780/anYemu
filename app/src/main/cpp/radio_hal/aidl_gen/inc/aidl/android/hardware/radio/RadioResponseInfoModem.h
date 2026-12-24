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
#include <aidl/android/hardware/radio/RadioResponseType.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
class RadioResponseInfoModem {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::RadioResponseType type = ::aidl::android::hardware::radio::RadioResponseType::SOLICITED;
  int32_t serial = 0;
  ::aidl::android::hardware::radio::RadioError error = ::aidl::android::hardware::radio::RadioError::NONE;
  bool isEnabled = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const RadioResponseInfoModem& _rhs) const {
    return std::tie(type, serial, error, isEnabled) == std::tie(_rhs.type, _rhs.serial, _rhs.error, _rhs.isEnabled);
  }
  inline bool operator<(const RadioResponseInfoModem& _rhs) const {
    return std::tie(type, serial, error, isEnabled) < std::tie(_rhs.type, _rhs.serial, _rhs.error, _rhs.isEnabled);
  }
  inline bool operator!=(const RadioResponseInfoModem& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const RadioResponseInfoModem& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const RadioResponseInfoModem& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const RadioResponseInfoModem& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "RadioResponseInfoModem{";
    _aidl_os << "type: " << ::android::internal::ToString(type);
    _aidl_os << ", serial: " << ::android::internal::ToString(serial);
    _aidl_os << ", error: " << ::android::internal::ToString(error);
    _aidl_os << ", isEnabled: " << ::android::internal::ToString(isEnabled);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
