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
class OperatorInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string alphaLong;
  std::string alphaShort;
  std::string operatorNumeric;
  int32_t status = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const OperatorInfo& _rhs) const {
    return std::tie(alphaLong, alphaShort, operatorNumeric, status) == std::tie(_rhs.alphaLong, _rhs.alphaShort, _rhs.operatorNumeric, _rhs.status);
  }
  inline bool operator<(const OperatorInfo& _rhs) const {
    return std::tie(alphaLong, alphaShort, operatorNumeric, status) < std::tie(_rhs.alphaLong, _rhs.alphaShort, _rhs.operatorNumeric, _rhs.status);
  }
  inline bool operator!=(const OperatorInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const OperatorInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const OperatorInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const OperatorInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { STATUS_UNKNOWN = 0 };
  enum : int32_t { STATUS_AVAILABLE = 1 };
  enum : int32_t { STATUS_CURRENT = 2 };
  enum : int32_t { STATUS_FORBIDDEN = 3 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "OperatorInfo{";
    _aidl_os << "alphaLong: " << ::android::internal::ToString(alphaLong);
    _aidl_os << ", alphaShort: " << ::android::internal::ToString(alphaShort);
    _aidl_os << ", operatorNumeric: " << ::android::internal::ToString(operatorNumeric);
    _aidl_os << ", status: " << ::android::internal::ToString(status);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
