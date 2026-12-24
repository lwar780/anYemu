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
class PhonebookRecordInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t recordId = 0;
  std::string name;
  std::string number;
  std::vector<std::string> emails;
  std::vector<std::string> additionalNumbers;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const PhonebookRecordInfo& _rhs) const {
    return std::tie(recordId, name, number, emails, additionalNumbers) == std::tie(_rhs.recordId, _rhs.name, _rhs.number, _rhs.emails, _rhs.additionalNumbers);
  }
  inline bool operator<(const PhonebookRecordInfo& _rhs) const {
    return std::tie(recordId, name, number, emails, additionalNumbers) < std::tie(_rhs.recordId, _rhs.name, _rhs.number, _rhs.emails, _rhs.additionalNumbers);
  }
  inline bool operator!=(const PhonebookRecordInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const PhonebookRecordInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const PhonebookRecordInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const PhonebookRecordInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "PhonebookRecordInfo{";
    _aidl_os << "recordId: " << ::android::internal::ToString(recordId);
    _aidl_os << ", name: " << ::android::internal::ToString(name);
    _aidl_os << ", number: " << ::android::internal::ToString(number);
    _aidl_os << ", emails: " << ::android::internal::ToString(emails);
    _aidl_os << ", additionalNumbers: " << ::android::internal::ToString(additionalNumbers);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
