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
#include <aidl/android/hardware/radio/messaging/CdmaSmsAddress.h>
#include <aidl/android/hardware/radio/messaging/CdmaSmsSubaddress.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::messaging {
class CdmaSmsAddress;
class CdmaSmsSubaddress;
}  // namespace aidl::android::hardware::radio::messaging
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace messaging {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CdmaSmsMessage {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) teleserviceId = 0;
  bool __attribute__((deprecated("Legacy CDMA is unsupported."))) isServicePresent = false;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) serviceCategory = 0;
  ::aidl::android::hardware::radio::messaging::CdmaSmsAddress __attribute__((deprecated("Legacy CDMA is unsupported."))) address;
  ::aidl::android::hardware::radio::messaging::CdmaSmsSubaddress __attribute__((deprecated("Legacy CDMA is unsupported."))) subAddress;
  std::vector<uint8_t> __attribute__((deprecated("Legacy CDMA is unsupported."))) bearerData;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CdmaSmsMessage& _rhs) const {
    return std::tie(teleserviceId, isServicePresent, serviceCategory, address, subAddress, bearerData) == std::tie(_rhs.teleserviceId, _rhs.isServicePresent, _rhs.serviceCategory, _rhs.address, _rhs.subAddress, _rhs.bearerData);
  }
  inline bool operator<(const CdmaSmsMessage& _rhs) const {
    return std::tie(teleserviceId, isServicePresent, serviceCategory, address, subAddress, bearerData) < std::tie(_rhs.teleserviceId, _rhs.isServicePresent, _rhs.serviceCategory, _rhs.address, _rhs.subAddress, _rhs.bearerData);
  }
  inline bool operator!=(const CdmaSmsMessage& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CdmaSmsMessage& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CdmaSmsMessage& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CdmaSmsMessage& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CdmaSmsMessage{";
    _aidl_os << "teleserviceId: " << ::android::internal::ToString(teleserviceId);
    _aidl_os << ", isServicePresent: " << ::android::internal::ToString(isServicePresent);
    _aidl_os << ", serviceCategory: " << ::android::internal::ToString(serviceCategory);
    _aidl_os << ", address: " << ::android::internal::ToString(address);
    _aidl_os << ", subAddress: " << ::android::internal::ToString(subAddress);
    _aidl_os << ", bearerData: " << ::android::internal::ToString(bearerData);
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
