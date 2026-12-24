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
#include <aidl/android/hardware/radio/network/ConnectionEvent.h>
#include <aidl/android/hardware/radio/network/SecurityAlgorithm.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class SecurityAlgorithmUpdate {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::ConnectionEvent connectionEvent = ::aidl::android::hardware::radio::network::ConnectionEvent::CS_SIGNALLING_GSM;
  ::aidl::android::hardware::radio::network::SecurityAlgorithm encryption = ::aidl::android::hardware::radio::network::SecurityAlgorithm::A50;
  ::aidl::android::hardware::radio::network::SecurityAlgorithm integrity = ::aidl::android::hardware::radio::network::SecurityAlgorithm::A50;
  bool isUnprotectedEmergency = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SecurityAlgorithmUpdate& _rhs) const {
    return std::tie(connectionEvent, encryption, integrity, isUnprotectedEmergency) == std::tie(_rhs.connectionEvent, _rhs.encryption, _rhs.integrity, _rhs.isUnprotectedEmergency);
  }
  inline bool operator<(const SecurityAlgorithmUpdate& _rhs) const {
    return std::tie(connectionEvent, encryption, integrity, isUnprotectedEmergency) < std::tie(_rhs.connectionEvent, _rhs.encryption, _rhs.integrity, _rhs.isUnprotectedEmergency);
  }
  inline bool operator!=(const SecurityAlgorithmUpdate& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SecurityAlgorithmUpdate& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SecurityAlgorithmUpdate& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SecurityAlgorithmUpdate& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SecurityAlgorithmUpdate{";
    _aidl_os << "connectionEvent: " << ::android::internal::ToString(connectionEvent);
    _aidl_os << ", encryption: " << ::android::internal::ToString(encryption);
    _aidl_os << ", integrity: " << ::android::internal::ToString(integrity);
    _aidl_os << ", isUnprotectedEmergency: " << ::android::internal::ToString(isUnprotectedEmergency);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
