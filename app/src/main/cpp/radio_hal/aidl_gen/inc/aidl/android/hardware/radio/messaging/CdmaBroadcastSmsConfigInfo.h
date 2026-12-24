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
namespace messaging {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaBroadcastSmsConfigInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) serviceCategory = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) language = 0;
  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) selected = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaBroadcastSmsConfigInfo& _rhs) const {
    return std::tie(serviceCategory, language, selected) == std::tie(_rhs.serviceCategory, _rhs.language, _rhs.selected);
  }
  inline bool operator<(const CdmaBroadcastSmsConfigInfo& _rhs) const {
    return std::tie(serviceCategory, language, selected) < std::tie(_rhs.serviceCategory, _rhs.language, _rhs.selected);
  }
  inline bool operator!=(const CdmaBroadcastSmsConfigInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaBroadcastSmsConfigInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaBroadcastSmsConfigInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaBroadcastSmsConfigInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaBroadcastSmsConfigInfo{";
    _aidl_os << "serviceCategory: " << ::android::internal::ToString(serviceCategory);
    _aidl_os << ", language: " << ::android::internal::ToString(language);
    _aidl_os << ", selected: " << ::android::internal::ToString(selected);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace messaging
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
