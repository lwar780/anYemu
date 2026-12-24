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
class LteVopsInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  bool isVopsSupported = false;
  bool isEmcBearerSupported = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const LteVopsInfo& _rhs) const {
    return std::tie(isVopsSupported, isEmcBearerSupported) == std::tie(_rhs.isVopsSupported, _rhs.isEmcBearerSupported);
  }
  inline bool operator<(const LteVopsInfo& _rhs) const {
    return std::tie(isVopsSupported, isEmcBearerSupported) < std::tie(_rhs.isVopsSupported, _rhs.isEmcBearerSupported);
  }
  inline bool operator!=(const LteVopsInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const LteVopsInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const LteVopsInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const LteVopsInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "LteVopsInfo{";
    _aidl_os << "isVopsSupported: " << ::android::internal::ToString(isVopsSupported);
    _aidl_os << ", isEmcBearerSupported: " << ::android::internal::ToString(isEmcBearerSupported);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
