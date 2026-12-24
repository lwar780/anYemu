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
#include <aidl/android/hardware/radio/data/PdpProtocolType.h>
#include <aidl/android/hardware/radio/data/SliceInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class SliceInfo;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class RouteSelectionDescriptor {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int8_t precedence = 0;
  ::aidl::android::hardware::radio::data::PdpProtocolType sessionType = ::aidl::android::hardware::radio::data::PdpProtocolType::IP;
  int8_t sscMode = 0;
  std::vector<::aidl::android::hardware::radio::data::SliceInfo> sliceInfo;
  std::vector<std::string> dnn;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const RouteSelectionDescriptor& _rhs) const {
    return std::tie(precedence, sessionType, sscMode, sliceInfo, dnn) == std::tie(_rhs.precedence, _rhs.sessionType, _rhs.sscMode, _rhs.sliceInfo, _rhs.dnn);
  }
  inline bool operator<(const RouteSelectionDescriptor& _rhs) const {
    return std::tie(precedence, sessionType, sscMode, sliceInfo, dnn) < std::tie(_rhs.precedence, _rhs.sessionType, _rhs.sscMode, _rhs.sliceInfo, _rhs.dnn);
  }
  inline bool operator!=(const RouteSelectionDescriptor& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const RouteSelectionDescriptor& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const RouteSelectionDescriptor& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const RouteSelectionDescriptor& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int8_t { SSC_MODE_UNKNOWN = -1 };
  enum : int8_t { SSC_MODE_1 = 1 };
  enum : int8_t { SSC_MODE_2 = 2 };
  enum : int8_t { SSC_MODE_3 = 3 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "RouteSelectionDescriptor{";
    _aidl_os << "precedence: " << ::android::internal::ToString(precedence);
    _aidl_os << ", sessionType: " << ::android::internal::ToString(sessionType);
    _aidl_os << ", sscMode: " << ::android::internal::ToString(sscMode);
    _aidl_os << ", sliceInfo: " << ::android::internal::ToString(sliceInfo);
    _aidl_os << ", dnn: " << ::android::internal::ToString(dnn);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
