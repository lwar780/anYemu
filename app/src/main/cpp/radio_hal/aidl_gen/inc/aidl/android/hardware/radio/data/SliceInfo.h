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
namespace data {
class SliceInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int8_t sliceServiceType = 0;
  int32_t sliceDifferentiator = 0;
  int8_t mappedHplmnSst = 0;
  int32_t mappedHplmnSd = 0;
  int8_t status = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SliceInfo& _rhs) const {
    return std::tie(sliceServiceType, sliceDifferentiator, mappedHplmnSst, mappedHplmnSd, status) == std::tie(_rhs.sliceServiceType, _rhs.sliceDifferentiator, _rhs.mappedHplmnSst, _rhs.mappedHplmnSd, _rhs.status);
  }
  inline bool operator<(const SliceInfo& _rhs) const {
    return std::tie(sliceServiceType, sliceDifferentiator, mappedHplmnSst, mappedHplmnSd, status) < std::tie(_rhs.sliceServiceType, _rhs.sliceDifferentiator, _rhs.mappedHplmnSst, _rhs.mappedHplmnSd, _rhs.status);
  }
  inline bool operator!=(const SliceInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SliceInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SliceInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SliceInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int8_t { SERVICE_TYPE_NONE = 0 };
  enum : int8_t { SERVICE_TYPE_EMBB = 1 };
  enum : int8_t { SERVICE_TYPE_URLLC = 2 };
  enum : int8_t { SERVICE_TYPE_MIOT = 3 };
  enum : int8_t { STATUS_UNKNOWN = 0 };
  enum : int8_t { STATUS_CONFIGURED = 1 };
  enum : int8_t { STATUS_ALLOWED = 2 };
  enum : int8_t { STATUS_REJECTED_NOT_AVAILABLE_IN_PLMN = 3 };
  enum : int8_t { STATUS_REJECTED_NOT_AVAILABLE_IN_REG_AREA = 4 };
  enum : int8_t { STATUS_DEFAULT_CONFIGURED = 5 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SliceInfo{";
    _aidl_os << "sliceServiceType: " << ::android::internal::ToString(sliceServiceType);
    _aidl_os << ", sliceDifferentiator: " << ::android::internal::ToString(sliceDifferentiator);
    _aidl_os << ", mappedHplmnSst: " << ::android::internal::ToString(mappedHplmnSst);
    _aidl_os << ", mappedHplmnSd: " << ::android::internal::ToString(mappedHplmnSd);
    _aidl_os << ", status: " << ::android::internal::ToString(status);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
