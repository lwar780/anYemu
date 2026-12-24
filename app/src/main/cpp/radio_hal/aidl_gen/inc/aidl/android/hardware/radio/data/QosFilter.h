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
#include <aidl/android/hardware/radio/data/PortRange.h>
#include <aidl/android/hardware/radio/data/QosFilterIpsecSpi.h>
#include <aidl/android/hardware/radio/data/QosFilterIpv6FlowLabel.h>
#include <aidl/android/hardware/radio/data/QosFilterTypeOfService.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::data {
class PortRange;
}  // namespace aidl::android::hardware::radio::data
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace data {
class QosFilter {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::vector<std::string> localAddresses;
  std::vector<std::string> remoteAddresses;
  std::optional<::aidl::android::hardware::radio::data::PortRange> localPort;
  std::optional<::aidl::android::hardware::radio::data::PortRange> remotePort;
  int8_t protocol = 0;
  ::aidl::android::hardware::radio::data::QosFilterTypeOfService tos;
  ::aidl::android::hardware::radio::data::QosFilterIpv6FlowLabel flowLabel;
  ::aidl::android::hardware::radio::data::QosFilterIpsecSpi spi;
  int8_t direction = 0;
  int32_t precedence = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const QosFilter& _rhs) const {
    return std::tie(localAddresses, remoteAddresses, localPort, remotePort, protocol, tos, flowLabel, spi, direction, precedence) == std::tie(_rhs.localAddresses, _rhs.remoteAddresses, _rhs.localPort, _rhs.remotePort, _rhs.protocol, _rhs.tos, _rhs.flowLabel, _rhs.spi, _rhs.direction, _rhs.precedence);
  }
  inline bool operator<(const QosFilter& _rhs) const {
    return std::tie(localAddresses, remoteAddresses, localPort, remotePort, protocol, tos, flowLabel, spi, direction, precedence) < std::tie(_rhs.localAddresses, _rhs.remoteAddresses, _rhs.localPort, _rhs.remotePort, _rhs.protocol, _rhs.tos, _rhs.flowLabel, _rhs.spi, _rhs.direction, _rhs.precedence);
  }
  inline bool operator!=(const QosFilter& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const QosFilter& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const QosFilter& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const QosFilter& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int8_t { DIRECTION_DOWNLINK = 0 };
  enum : int8_t { DIRECTION_UPLINK = 1 };
  enum : int8_t { DIRECTION_BIDIRECTIONAL = 2 };
  enum : int8_t { PROTOCOL_UNSPECIFIED = -1 };
  enum : int8_t { PROTOCOL_TCP = 6 };
  enum : int8_t { PROTOCOL_UDP = 17 };
  enum : int8_t { PROTOCOL_ESP = 50 };
  enum : int8_t { PROTOCOL_AH = 51 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "QosFilter{";
    _aidl_os << "localAddresses: " << ::android::internal::ToString(localAddresses);
    _aidl_os << ", remoteAddresses: " << ::android::internal::ToString(remoteAddresses);
    _aidl_os << ", localPort: " << ::android::internal::ToString(localPort);
    _aidl_os << ", remotePort: " << ::android::internal::ToString(remotePort);
    _aidl_os << ", protocol: " << ::android::internal::ToString(protocol);
    _aidl_os << ", tos: " << ::android::internal::ToString(tos);
    _aidl_os << ", flowLabel: " << ::android::internal::ToString(flowLabel);
    _aidl_os << ", spi: " << ::android::internal::ToString(spi);
    _aidl_os << ", direction: " << ::android::internal::ToString(direction);
    _aidl_os << ", precedence: " << ::android::internal::ToString(precedence);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace data
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
