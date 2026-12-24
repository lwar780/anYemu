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
class CdmaSmsSubaddress {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) subaddressType = 0;
  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) odd = false;
  std::vector<uint8_t> __attribute__((deprecated("Legacy CDMA is unsupported."))) digits;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaSmsSubaddress& _rhs) const {
    return std::tie(subaddressType, odd, digits) == std::tie(_rhs.subaddressType, _rhs.odd, _rhs.digits);
  }
  inline bool operator<(const CdmaSmsSubaddress& _rhs) const {
    return std::tie(subaddressType, odd, digits) < std::tie(_rhs.subaddressType, _rhs.odd, _rhs.digits);
  }
  inline bool operator!=(const CdmaSmsSubaddress& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaSmsSubaddress& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaSmsSubaddress& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaSmsSubaddress& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { SUBADDRESS_TYPE_NSAP __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { SUBADDRESS_TYPE_USER_SPECIFIED __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaSmsSubaddress{";
    _aidl_os << "subaddressType: " << ::android::internal::ToString(subaddressType);
    _aidl_os << ", odd: " << ::android::internal::ToString(odd);
    _aidl_os << ", digits: " << ::android::internal::ToString(digits);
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
