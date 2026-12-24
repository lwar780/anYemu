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
#include <aidl/android/hardware/radio/voice/LastCallFailCause.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace voice {
class LastCallFailCauseInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::voice::LastCallFailCause causeCode = ::aidl::android::hardware::radio::voice::LastCallFailCause::INVALID;
  std::string vendorCause;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const LastCallFailCauseInfo& _rhs) const {
    return std::tie(causeCode, vendorCause) == std::tie(_rhs.causeCode, _rhs.vendorCause);
  }
  inline bool operator<(const LastCallFailCauseInfo& _rhs) const {
    return std::tie(causeCode, vendorCause) < std::tie(_rhs.causeCode, _rhs.vendorCause);
  }
  inline bool operator!=(const LastCallFailCauseInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const LastCallFailCauseInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const LastCallFailCauseInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const LastCallFailCauseInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "LastCallFailCauseInfo{";
    _aidl_os << "causeCode: " << ::android::internal::ToString(causeCode);
    _aidl_os << ", vendorCause: " << ::android::internal::ToString(vendorCause);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace voice
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
