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
#include <aidl/android/hardware/radio/messaging/CdmaSmsMessage.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::messaging {
class CdmaSmsMessage;
}  // namespace aidl::android::hardware::radio::messaging
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace messaging {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaSmsWriteArgs {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) status = 0;
  ::aidl::android::hardware::radio::messaging::CdmaSmsMessage __attribute__((deprecated("Legacy CDMA is unsupported."))) message;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaSmsWriteArgs& _rhs) const {
    return std::tie(status, message) == std::tie(_rhs.status, _rhs.message);
  }
  inline bool operator<(const CdmaSmsWriteArgs& _rhs) const {
    return std::tie(status, message) < std::tie(_rhs.status, _rhs.message);
  }
  inline bool operator!=(const CdmaSmsWriteArgs& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaSmsWriteArgs& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaSmsWriteArgs& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaSmsWriteArgs& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { STATUS_REC_UNREAD __attribute__((deprecated("Legacy CDMA is unsupported."))) = 0 };
  enum : int32_t { STATUS_REC_READ __attribute__((deprecated("Legacy CDMA is unsupported."))) = 1 };
  enum : int32_t { STATUS_STO_UNSENT __attribute__((deprecated("Legacy CDMA is unsupported."))) = 2 };
  enum : int32_t { STATUS_STO_SENT __attribute__((deprecated("Legacy CDMA is unsupported."))) = 3 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaSmsWriteArgs{";
    _aidl_os << "status: " << ::android::internal::ToString(status);
    _aidl_os << ", message: " << ::android::internal::ToString(message);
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
