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
#include <aidl/android/hardware/radio/network/CdmaSignalStrength.h>
#include <aidl/android/hardware/radio/network/CellIdentityCdma.h>
#include <aidl/android/hardware/radio/network/EvdoSignalStrength.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class CdmaSignalStrength;
class CellIdentityCdma;
class EvdoSignalStrength;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CellInfoCdma {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::CellIdentityCdma __attribute__((deprecated("Legacy CDMA is unsupported."))) cellIdentityCdma;
  ::aidl::android::hardware::radio::network::CdmaSignalStrength __attribute__((deprecated("Legacy CDMA is unsupported."))) signalStrengthCdma;
  ::aidl::android::hardware::radio::network::EvdoSignalStrength __attribute__((deprecated("Legacy CDMA is unsupported."))) signalStrengthEvdo;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellInfoCdma& _rhs) const {
    return std::tie(cellIdentityCdma, signalStrengthCdma, signalStrengthEvdo) == std::tie(_rhs.cellIdentityCdma, _rhs.signalStrengthCdma, _rhs.signalStrengthEvdo);
  }
  inline bool operator<(const CellInfoCdma& _rhs) const {
    return std::tie(cellIdentityCdma, signalStrengthCdma, signalStrengthEvdo) < std::tie(_rhs.cellIdentityCdma, _rhs.signalStrengthCdma, _rhs.signalStrengthEvdo);
  }
  inline bool operator!=(const CellInfoCdma& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellInfoCdma& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellInfoCdma& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellInfoCdma& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellInfoCdma{";
    _aidl_os << "cellIdentityCdma: " << ::android::internal::ToString(cellIdentityCdma);
    _aidl_os << ", signalStrengthCdma: " << ::android::internal::ToString(signalStrengthCdma);
    _aidl_os << ", signalStrengthEvdo: " << ::android::internal::ToString(signalStrengthEvdo);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
