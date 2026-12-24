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
class GsmSmsMessage {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string smscPdu;
  std::string pdu;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const GsmSmsMessage& _rhs) const {
    return std::tie(smscPdu, pdu) == std::tie(_rhs.smscPdu, _rhs.pdu);
  }
  inline bool operator<(const GsmSmsMessage& _rhs) const {
    return std::tie(smscPdu, pdu) < std::tie(_rhs.smscPdu, _rhs.pdu);
  }
  inline bool operator!=(const GsmSmsMessage& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const GsmSmsMessage& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const GsmSmsMessage& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const GsmSmsMessage& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "GsmSmsMessage{";
    _aidl_os << "smscPdu: " << ::android::internal::ToString(smscPdu);
    _aidl_os << ", pdu: " << ::android::internal::ToString(pdu);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace messaging
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
