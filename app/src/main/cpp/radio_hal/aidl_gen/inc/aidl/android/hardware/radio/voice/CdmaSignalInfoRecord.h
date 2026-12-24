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
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaSignalInfoRecord {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) isPresent = false;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) signalType = 0;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) alertPitch = 0;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) signal = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaSignalInfoRecord& _rhs) const {
    return std::tie(isPresent, signalType, alertPitch, signal) == std::tie(_rhs.isPresent, _rhs.signalType, _rhs.alertPitch, _rhs.signal);
  }
  inline bool operator<(const CdmaSignalInfoRecord& _rhs) const {
    return std::tie(isPresent, signalType, alertPitch, signal) < std::tie(_rhs.isPresent, _rhs.signalType, _rhs.alertPitch, _rhs.signal);
  }
  inline bool operator!=(const CdmaSignalInfoRecord& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaSignalInfoRecord& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaSignalInfoRecord& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaSignalInfoRecord& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaSignalInfoRecord{";
    _aidl_os << "isPresent: " << ::android::internal::ToString(isPresent);
    _aidl_os << ", signalType: " << ::android::internal::ToString(signalType);
    _aidl_os << ", alertPitch: " << ::android::internal::ToString(alertPitch);
    _aidl_os << ", signal: " << ::android::internal::ToString(signal);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace voice
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
