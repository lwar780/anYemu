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
class SendSmsResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) messageRef = 0;
  std::string __attribute__((deprecated("Legacy CDMA is unsupported."))) ackPDU;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) errorCode = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SendSmsResult& _rhs) const {
    return std::tie(messageRef, ackPDU, errorCode) == std::tie(_rhs.messageRef, _rhs.ackPDU, _rhs.errorCode);
  }
  inline bool operator<(const SendSmsResult& _rhs) const {
    return std::tie(messageRef, ackPDU, errorCode) < std::tie(_rhs.messageRef, _rhs.ackPDU, _rhs.errorCode);
  }
  inline bool operator!=(const SendSmsResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SendSmsResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SendSmsResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SendSmsResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SendSmsResult{";
    _aidl_os << "messageRef: " << ::android::internal::ToString(messageRef);
    _aidl_os << ", ackPDU: " << ::android::internal::ToString(ackPDU);
    _aidl_os << ", errorCode: " << ::android::internal::ToString(errorCode);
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
