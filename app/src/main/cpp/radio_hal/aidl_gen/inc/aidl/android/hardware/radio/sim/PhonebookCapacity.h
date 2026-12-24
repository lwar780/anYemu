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
class PhonebookCapacity {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t maxAdnRecords = 0;
  int32_t usedAdnRecords = 0;
  int32_t maxEmailRecords = 0;
  int32_t usedEmailRecords = 0;
  int32_t maxAdditionalNumberRecords = 0;
  int32_t usedAdditionalNumberRecords = 0;
  int32_t maxNameLen = 0;
  int32_t maxNumberLen = 0;
  int32_t maxEmailLen = 0;
  int32_t maxAdditionalNumberLen = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const PhonebookCapacity& _rhs) const {
    return std::tie(maxAdnRecords, usedAdnRecords, maxEmailRecords, usedEmailRecords, maxAdditionalNumberRecords, usedAdditionalNumberRecords, maxNameLen, maxNumberLen, maxEmailLen, maxAdditionalNumberLen) == std::tie(_rhs.maxAdnRecords, _rhs.usedAdnRecords, _rhs.maxEmailRecords, _rhs.usedEmailRecords, _rhs.maxAdditionalNumberRecords, _rhs.usedAdditionalNumberRecords, _rhs.maxNameLen, _rhs.maxNumberLen, _rhs.maxEmailLen, _rhs.maxAdditionalNumberLen);
  }
  inline bool operator<(const PhonebookCapacity& _rhs) const {
    return std::tie(maxAdnRecords, usedAdnRecords, maxEmailRecords, usedEmailRecords, maxAdditionalNumberRecords, usedAdditionalNumberRecords, maxNameLen, maxNumberLen, maxEmailLen, maxAdditionalNumberLen) < std::tie(_rhs.maxAdnRecords, _rhs.usedAdnRecords, _rhs.maxEmailRecords, _rhs.usedEmailRecords, _rhs.maxAdditionalNumberRecords, _rhs.usedAdditionalNumberRecords, _rhs.maxNameLen, _rhs.maxNumberLen, _rhs.maxEmailLen, _rhs.maxAdditionalNumberLen);
  }
  inline bool operator!=(const PhonebookCapacity& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const PhonebookCapacity& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const PhonebookCapacity& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const PhonebookCapacity& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "PhonebookCapacity{";
    _aidl_os << "maxAdnRecords: " << ::android::internal::ToString(maxAdnRecords);
    _aidl_os << ", usedAdnRecords: " << ::android::internal::ToString(usedAdnRecords);
    _aidl_os << ", maxEmailRecords: " << ::android::internal::ToString(maxEmailRecords);
    _aidl_os << ", usedEmailRecords: " << ::android::internal::ToString(usedEmailRecords);
    _aidl_os << ", maxAdditionalNumberRecords: " << ::android::internal::ToString(maxAdditionalNumberRecords);
    _aidl_os << ", usedAdditionalNumberRecords: " << ::android::internal::ToString(usedAdditionalNumberRecords);
    _aidl_os << ", maxNameLen: " << ::android::internal::ToString(maxNameLen);
    _aidl_os << ", maxNumberLen: " << ::android::internal::ToString(maxNumberLen);
    _aidl_os << ", maxEmailLen: " << ::android::internal::ToString(maxEmailLen);
    _aidl_os << ", maxAdditionalNumberLen: " << ::android::internal::ToString(maxAdditionalNumberLen);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
