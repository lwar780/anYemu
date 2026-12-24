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
#include <aidl/android/hardware/radio/voice/CdmaNumberInfoRecord.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::voice {
class CdmaNumberInfoRecord;
}  // namespace aidl::android::hardware::radio::voice
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace voice {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaRedirectingNumberInfoRecord {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::voice::CdmaNumberInfoRecord __attribute__((deprecated("Legacy CDMA is unsupported."))) redirectingNumber;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) redirectingReason = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaRedirectingNumberInfoRecord& _rhs) const {
    return std::tie(redirectingNumber, redirectingReason) == std::tie(_rhs.redirectingNumber, _rhs.redirectingReason);
  }
  inline bool operator<(const CdmaRedirectingNumberInfoRecord& _rhs) const {
    return std::tie(redirectingNumber, redirectingReason) < std::tie(_rhs.redirectingNumber, _rhs.redirectingReason);
  }
  inline bool operator!=(const CdmaRedirectingNumberInfoRecord& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaRedirectingNumberInfoRecord& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaRedirectingNumberInfoRecord& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaRedirectingNumberInfoRecord& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { REDIRECTING_REASON_UNKNOWN __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { REDIRECTING_REASON_CALL_FORWARDING_BUSY __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { REDIRECTING_REASON_CALL_FORWARDING_NO_REPLY __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { REDIRECTING_REASON_CALLED_DTE_OUT_OF_ORDER __attribute__((deprecated("Legacy CDMA is unsupported."))) = 9 };
  enum : int32_t { REDIRECTING_REASON_CALL_FORWARDING_BY_THE_CALLED_DTE __attribute__((deprecated("Legacy CDMA is unsupported."))) = 10 };
  enum : int32_t { REDIRECTING_REASON_CALL_FORWARDING_UNCONDITIONAL __attribute__((deprecated("Legacy CDMA is unsupported."))) = 15 };
  enum : int32_t { REDIRECTING_REASON_RESERVED __attribute__((deprecated("Legacy CDMA is unsupported."))) = 16 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaRedirectingNumberInfoRecord{";
    _aidl_os << "redirectingNumber: " << ::android::internal::ToString(redirectingNumber);
    _aidl_os << ", redirectingReason: " << ::android::internal::ToString(redirectingReason);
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
