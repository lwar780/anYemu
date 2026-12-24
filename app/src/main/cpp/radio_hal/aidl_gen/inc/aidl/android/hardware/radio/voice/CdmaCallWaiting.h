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
#include <aidl/android/hardware/radio/voice/CdmaSignalInfoRecord.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::voice {
class CdmaSignalInfoRecord;
}  // namespace aidl::android::hardware::radio::voice
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace voice {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaCallWaiting {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string __attribute__((deprecated("Legacy CDMA is unsupported."))) number;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberPresentation = 0;
  std::string __attribute__((deprecated("Legacy CDMA is unsupported."))) name;
  ::aidl::android::hardware::radio::voice::CdmaSignalInfoRecord __attribute__((deprecated("Legacy CDMA is unsupported."))) signalInfoRecord;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberType = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberPlan = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaCallWaiting& _rhs) const {
    return std::tie(number, numberPresentation, name, signalInfoRecord, numberType, numberPlan) == std::tie(_rhs.number, _rhs.numberPresentation, _rhs.name, _rhs.signalInfoRecord, _rhs.numberType, _rhs.numberPlan);
  }
  inline bool operator<(const CdmaCallWaiting& _rhs) const {
    return std::tie(number, numberPresentation, name, signalInfoRecord, numberType, numberPlan) < std::tie(_rhs.number, _rhs.numberPresentation, _rhs.name, _rhs.signalInfoRecord, _rhs.numberType, _rhs.numberPlan);
  }
  inline bool operator!=(const CdmaCallWaiting& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaCallWaiting& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaCallWaiting& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaCallWaiting& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { NUMBER_PLAN_UNKNOWN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { NUMBER_PLAN_ISDN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NUMBER_PLAN_DATA __attribute__((deprecated("Legacy CDMA is unsupported."))) = 3 };
  enum : int32_t { NUMBER_PLAN_TELEX __attribute__((deprecated("Legacy CDMA is unsupported."))) = 4 };
  enum : int32_t { NUMBER_PLAN_NATIONAL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 8 };
  enum : int32_t { NUMBER_PLAN_PRIVATE __attribute__((deprecated("Legacy CDMA is unsupported."))) = 9 };
  enum : int32_t { NUMBER_PRESENTATION_ALLOWED __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { NUMBER_PRESENTATION_RESTRICTED __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NUMBER_PRESENTATION_UNKNOWN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { NUMBER_TYPE_UNKNOWN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { NUMBER_TYPE_INTERNATIONAL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NUMBER_TYPE_NATIONAL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { NUMBER_TYPE_NETWORK_SPECIFIC __attribute__((deprecated("Legacy CDMA is unsupported."))) = 3 };
  enum : int32_t { NUMBER_TYPE_SUBSCRIBER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 4 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaCallWaiting{";
    _aidl_os << "number: " << ::android::internal::ToString(number);
    _aidl_os << ", numberPresentation: " << ::android::internal::ToString(numberPresentation);
    _aidl_os << ", name: " << ::android::internal::ToString(name);
    _aidl_os << ", signalInfoRecord: " << ::android::internal::ToString(signalInfoRecord);
    _aidl_os << ", numberType: " << ::android::internal::ToString(numberType);
    _aidl_os << ", numberPlan: " << ::android::internal::ToString(numberPlan);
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
