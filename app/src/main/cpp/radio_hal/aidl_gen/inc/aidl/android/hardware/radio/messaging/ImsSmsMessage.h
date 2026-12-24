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
#include <aidl/android/hardware/radio/RadioTechnologyFamily.h>
#include <aidl/android/hardware/radio/messaging/CdmaSmsMessage.h>
#include <aidl/android/hardware/radio/messaging/GsmSmsMessage.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::messaging {
class CdmaSmsMessage;
class GsmSmsMessage;
}  // namespace aidl::android::hardware::radio::messaging
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace messaging {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class ImsSmsMessage {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::RadioTechnologyFamily tech = ::aidl::android::hardware::radio::RadioTechnologyFamily::THREE_GPP;
  bool retry = false;
  int32_t messageRef = 0;
  std::vector<::aidl::android::hardware::radio::messaging::CdmaSmsMessage> __attribute__((deprecated("Legacy CDMA is unsupported."))) cdmaMessage;
  std::vector<::aidl::android::hardware::radio::messaging::GsmSmsMessage> gsmMessage;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ImsSmsMessage& _rhs) const {
    return std::tie(tech, retry, messageRef, cdmaMessage, gsmMessage) == std::tie(_rhs.tech, _rhs.retry, _rhs.messageRef, _rhs.cdmaMessage, _rhs.gsmMessage);
  }
  inline bool operator<(const ImsSmsMessage& _rhs) const {
    return std::tie(tech, retry, messageRef, cdmaMessage, gsmMessage) < std::tie(_rhs.tech, _rhs.retry, _rhs.messageRef, _rhs.cdmaMessage, _rhs.gsmMessage);
  }
  inline bool operator!=(const ImsSmsMessage& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ImsSmsMessage& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ImsSmsMessage& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ImsSmsMessage& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ImsSmsMessage{";
    _aidl_os << "tech: " << ::android::internal::ToString(tech);
    _aidl_os << ", retry: " << ::android::internal::ToString(retry);
    _aidl_os << ", messageRef: " << ::android::internal::ToString(messageRef);
    _aidl_os << ", cdmaMessage: " << ::android::internal::ToString(cdmaMessage);
    _aidl_os << ", gsmMessage: " << ::android::internal::ToString(gsmMessage);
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
