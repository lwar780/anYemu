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
#include <aidl/android/hardware/radio/voice/CallForwardInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::voice {
class CallForwardInfo;
}  // namespace aidl::android::hardware::radio::voice
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace voice {
class CfData {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<::aidl::android::hardware::radio::voice::CallForwardInfo> cfInfo;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CfData& _rhs) const {
    return std::tie(cfInfo) == std::tie(_rhs.cfInfo);
  }
  inline bool operator<(const CfData& _rhs) const {
    return std::tie(cfInfo) < std::tie(_rhs.cfInfo);
  }
  inline bool operator!=(const CfData& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CfData& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CfData& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CfData& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { NUM_SERVICE_CLASSES = 7 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CfData{";
    _aidl_os << "cfInfo: " << ::android::internal::ToString(cfInfo);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace voice
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
