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
#include <aidl/android/hardware/radio/network/CellularIdentifier.h>
#include <aidl/android/hardware/radio/network/NasProtocolMessage.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class CellularIdentifierDisclosure {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string plmn;
  ::aidl::android::hardware::radio::network::CellularIdentifier identifier = ::aidl::android::hardware::radio::network::CellularIdentifier::UNKNOWN;
  ::aidl::android::hardware::radio::network::NasProtocolMessage protocolMessage = ::aidl::android::hardware::radio::network::NasProtocolMessage::UNKNOWN;
  bool isEmergency = false;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellularIdentifierDisclosure& _rhs) const {
    return std::tie(plmn, identifier, protocolMessage, isEmergency) == std::tie(_rhs.plmn, _rhs.identifier, _rhs.protocolMessage, _rhs.isEmergency);
  }
  inline bool operator<(const CellularIdentifierDisclosure& _rhs) const {
    return std::tie(plmn, identifier, protocolMessage, isEmergency) < std::tie(_rhs.plmn, _rhs.identifier, _rhs.protocolMessage, _rhs.isEmergency);
  }
  inline bool operator!=(const CellularIdentifierDisclosure& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellularIdentifierDisclosure& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellularIdentifierDisclosure& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellularIdentifierDisclosure& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellularIdentifierDisclosure{";
    _aidl_os << "plmn: " << ::android::internal::ToString(plmn);
    _aidl_os << ", identifier: " << ::android::internal::ToString(identifier);
    _aidl_os << ", protocolMessage: " << ::android::internal::ToString(protocolMessage);
    _aidl_os << ", isEmergency: " << ::android::internal::ToString(isEmergency);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
