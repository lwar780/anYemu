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
#include <aidl/android/hardware/radio/network/CellIdentityTdscdma.h>
#include <aidl/android/hardware/radio/network/TdscdmaSignalStrength.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class CellIdentityTdscdma;
class TdscdmaSignalStrength;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class CellInfoTdscdma {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::CellIdentityTdscdma cellIdentityTdscdma;
  ::aidl::android::hardware::radio::network::TdscdmaSignalStrength signalStrengthTdscdma;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellInfoTdscdma& _rhs) const {
    return std::tie(cellIdentityTdscdma, signalStrengthTdscdma) == std::tie(_rhs.cellIdentityTdscdma, _rhs.signalStrengthTdscdma);
  }
  inline bool operator<(const CellInfoTdscdma& _rhs) const {
    return std::tie(cellIdentityTdscdma, signalStrengthTdscdma) < std::tie(_rhs.cellIdentityTdscdma, _rhs.signalStrengthTdscdma);
  }
  inline bool operator!=(const CellInfoTdscdma& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellInfoTdscdma& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellInfoTdscdma& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellInfoTdscdma& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellInfoTdscdma{";
    _aidl_os << "cellIdentityTdscdma: " << ::android::internal::ToString(cellIdentityTdscdma);
    _aidl_os << ", signalStrengthTdscdma: " << ::android::internal::ToString(signalStrengthTdscdma);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
