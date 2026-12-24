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
#include <aidl/android/hardware/radio/network/CellIdentityGsm.h>
#include <aidl/android/hardware/radio/network/GsmSignalStrength.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class CellIdentityGsm;
class GsmSignalStrength;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class CellInfoGsm {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::CellIdentityGsm cellIdentityGsm;
  ::aidl::android::hardware::radio::network::GsmSignalStrength signalStrengthGsm;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellInfoGsm& _rhs) const {
    return std::tie(cellIdentityGsm, signalStrengthGsm) == std::tie(_rhs.cellIdentityGsm, _rhs.signalStrengthGsm);
  }
  inline bool operator<(const CellInfoGsm& _rhs) const {
    return std::tie(cellIdentityGsm, signalStrengthGsm) < std::tie(_rhs.cellIdentityGsm, _rhs.signalStrengthGsm);
  }
  inline bool operator!=(const CellInfoGsm& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellInfoGsm& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellInfoGsm& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellInfoGsm& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellInfoGsm{";
    _aidl_os << "cellIdentityGsm: " << ::android::internal::ToString(cellIdentityGsm);
    _aidl_os << ", signalStrengthGsm: " << ::android::internal::ToString(signalStrengthGsm);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
