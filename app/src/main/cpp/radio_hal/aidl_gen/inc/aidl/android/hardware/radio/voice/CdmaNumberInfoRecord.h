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
class CdmaNumberInfoRecord {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string __attribute__((deprecated("Legacy CDMA is unsupported."))) number;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberType = 0;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberPlan = 0;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) pi = 0;
  int8_t __attribute__((deprecated("Legacy CDMA is unsupported."))) si = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaNumberInfoRecord& _rhs) const {
    return std::tie(number, numberType, numberPlan, pi, si) == std::tie(_rhs.number, _rhs.numberType, _rhs.numberPlan, _rhs.pi, _rhs.si);
  }
  inline bool operator<(const CdmaNumberInfoRecord& _rhs) const {
    return std::tie(number, numberType, numberPlan, pi, si) < std::tie(_rhs.number, _rhs.numberType, _rhs.numberPlan, _rhs.pi, _rhs.si);
  }
  inline bool operator!=(const CdmaNumberInfoRecord& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaNumberInfoRecord& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaNumberInfoRecord& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaNumberInfoRecord& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { CDMA_NUMBER_INFO_BUFFER_LENGTH __attribute__((deprecated("Legacy CDMA is unsupported."))) = 81 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaNumberInfoRecord{";
    _aidl_os << "number: " << ::android::internal::ToString(number);
    _aidl_os << ", numberType: " << ::android::internal::ToString(numberType);
    _aidl_os << ", numberPlan: " << ::android::internal::ToString(numberPlan);
    _aidl_os << ", pi: " << ::android::internal::ToString(pi);
    _aidl_os << ", si: " << ::android::internal::ToString(si);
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
