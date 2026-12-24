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
#include <aidl/android/hardware/radio/RadioTechnology.h>
#include <aidl/android/hardware/radio/network/CellConnectionStatus.h>
#include <aidl/android/hardware/radio/network/PhysicalChannelConfigBand.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class PhysicalChannelConfig {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::CellConnectionStatus status = ::aidl::android::hardware::radio::network::CellConnectionStatus::NONE;
  ::aidl::android::hardware::radio::RadioTechnology rat = ::aidl::android::hardware::radio::RadioTechnology::UNKNOWN;
  int32_t downlinkChannelNumber = 0;
  int32_t uplinkChannelNumber = 0;
  int32_t cellBandwidthDownlinkKhz = 0;
  int32_t cellBandwidthUplinkKhz = 0;
  std::vector<int32_t> contextIds;
  int32_t physicalCellId = 0;
  ::aidl::android::hardware::radio::network::PhysicalChannelConfigBand band;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const PhysicalChannelConfig& _rhs) const {
    return std::tie(status, rat, downlinkChannelNumber, uplinkChannelNumber, cellBandwidthDownlinkKhz, cellBandwidthUplinkKhz, contextIds, physicalCellId, band) == std::tie(_rhs.status, _rhs.rat, _rhs.downlinkChannelNumber, _rhs.uplinkChannelNumber, _rhs.cellBandwidthDownlinkKhz, _rhs.cellBandwidthUplinkKhz, _rhs.contextIds, _rhs.physicalCellId, _rhs.band);
  }
  inline bool operator<(const PhysicalChannelConfig& _rhs) const {
    return std::tie(status, rat, downlinkChannelNumber, uplinkChannelNumber, cellBandwidthDownlinkKhz, cellBandwidthUplinkKhz, contextIds, physicalCellId, band) < std::tie(_rhs.status, _rhs.rat, _rhs.downlinkChannelNumber, _rhs.uplinkChannelNumber, _rhs.cellBandwidthDownlinkKhz, _rhs.cellBandwidthUplinkKhz, _rhs.contextIds, _rhs.physicalCellId, _rhs.band);
  }
  inline bool operator!=(const PhysicalChannelConfig& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const PhysicalChannelConfig& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const PhysicalChannelConfig& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const PhysicalChannelConfig& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "PhysicalChannelConfig{";
    _aidl_os << "status: " << ::android::internal::ToString(status);
    _aidl_os << ", rat: " << ::android::internal::ToString(rat);
    _aidl_os << ", downlinkChannelNumber: " << ::android::internal::ToString(downlinkChannelNumber);
    _aidl_os << ", uplinkChannelNumber: " << ::android::internal::ToString(uplinkChannelNumber);
    _aidl_os << ", cellBandwidthDownlinkKhz: " << ::android::internal::ToString(cellBandwidthDownlinkKhz);
    _aidl_os << ", cellBandwidthUplinkKhz: " << ::android::internal::ToString(cellBandwidthUplinkKhz);
    _aidl_os << ", contextIds: " << ::android::internal::ToString(contextIds);
    _aidl_os << ", physicalCellId: " << ::android::internal::ToString(physicalCellId);
    _aidl_os << ", band: " << ::android::internal::ToString(band);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
