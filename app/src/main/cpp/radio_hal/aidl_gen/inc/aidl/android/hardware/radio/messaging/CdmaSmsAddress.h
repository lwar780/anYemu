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
class CdmaSmsAddress {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) digitMode = 0;
  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) isNumberModeDataNetwork = false;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberType = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) numberPlan = 0;
  std::vector<uint8_t> __attribute__((deprecated("Legacy CDMA is unsupported."))) digits;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaSmsAddress& _rhs) const {
    return std::tie(digitMode, isNumberModeDataNetwork, numberType, numberPlan, digits) == std::tie(_rhs.digitMode, _rhs.isNumberModeDataNetwork, _rhs.numberType, _rhs.numberPlan, _rhs.digits);
  }
  inline bool operator<(const CdmaSmsAddress& _rhs) const {
    return std::tie(digitMode, isNumberModeDataNetwork, numberType, numberPlan, digits) < std::tie(_rhs.digitMode, _rhs.isNumberModeDataNetwork, _rhs.numberType, _rhs.numberPlan, _rhs.digits);
  }
  inline bool operator!=(const CdmaSmsAddress& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaSmsAddress& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaSmsAddress& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaSmsAddress& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { DIGIT_MODE_FOUR_BIT __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { DIGIT_MODE_EIGHT_BIT __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NUMBER_PLAN_UNKNOWN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { NUMBER_PLAN_TELEPHONY __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NUMBER_PLAN_RESERVED_2 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { NUMBER_PLAN_DATA __attribute__((deprecated("Legacy CDMA is unsupported."))) = 3 };
  enum : int32_t { NUMBER_PLAN_TELEX __attribute__((deprecated("Legacy CDMA is unsupported."))) = 4 };
  enum : int32_t { NUMBER_PLAN_RESERVED_5 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 5 };
  enum : int32_t { NUMBER_PLAN_RESERVED_6 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 6 };
  enum : int32_t { NUMBER_PLAN_RESERVED_7 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 7 };
  enum : int32_t { NUMBER_PLAN_RESERVED_8 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 8 };
  enum : int32_t { NUMBER_PLAN_PRIVATE __attribute__((deprecated("Legacy CDMA is unsupported."))) = 9 };
  enum : int32_t { NUMBER_PLAN_RESERVED_10 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 10 };
  enum : int32_t { NUMBER_PLAN_RESERVED_11 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 11 };
  enum : int32_t { NUMBER_PLAN_RESERVED_12 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 12 };
  enum : int32_t { NUMBER_PLAN_RESERVED_13 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 13 };
  enum : int32_t { NUMBER_PLAN_RESERVED_14 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 14 };
  enum : int32_t { NUMBER_PLAN_RESERVED_15 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 15 };
  enum : int32_t { NUMBER_TYPE_UNKNOWN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { NUMBER_TYPE_INTERNATIONAL_OR_DATA_IP __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { NUMBER_TYPE_NATIONAL_OR_INTERNET_MAIL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { NUMBER_TYPE_NETWORK __attribute__((deprecated("Legacy CDMA is unsupported."))) = 3 };
  enum : int32_t { NUMBER_TYPE_SUBSCRIBER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 4 };
  enum : int32_t { NUMBER_TYPE_ALPHANUMERIC __attribute__((deprecated("Legacy CDMA is unsupported."))) = 5 };
  enum : int32_t { NUMBER_TYPE_ABBREVIATED __attribute__((deprecated("Legacy CDMA is unsupported."))) = 6 };
  enum : int32_t { NUMBER_TYPE_RESERVED_7 __attribute__((deprecated("Legacy CDMA is unsupported."))) = 7 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaSmsAddress{";
    _aidl_os << "digitMode: " << ::android::internal::ToString(digitMode);
    _aidl_os << ", isNumberModeDataNetwork: " << ::android::internal::ToString(isNumberModeDataNetwork);
    _aidl_os << ", numberType: " << ::android::internal::ToString(numberType);
    _aidl_os << ", numberPlan: " << ::android::internal::ToString(numberPlan);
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
