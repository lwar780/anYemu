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
namespace sim {
class IccIoResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t sw1 = 0;
  int32_t sw2 = 0;
  std::string simResponse;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const IccIoResult& _rhs) const {
    return std::tie(sw1, sw2, simResponse) == std::tie(_rhs.sw1, _rhs.sw2, _rhs.simResponse);
  }
  inline bool operator<(const IccIoResult& _rhs) const {
    return std::tie(sw1, sw2, simResponse) < std::tie(_rhs.sw1, _rhs.sw2, _rhs.simResponse);
  }
  inline bool operator!=(const IccIoResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const IccIoResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const IccIoResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const IccIoResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "IccIoResult{";
    _aidl_os << "sw1: " << ::android::internal::ToString(sw1);
    _aidl_os << ", sw2: " << ::android::internal::ToString(sw2);
    _aidl_os << ", simResponse: " << ::android::internal::ToString(simResponse);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
