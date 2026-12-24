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
#include <aidl/android/hardware/radio/network/ClosedSubscriberGroupInfo.h>
#include <aidl/android/hardware/radio/network/EutranBands.h>
#include <aidl/android/hardware/radio/network/OperatorInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class ClosedSubscriberGroupInfo;
class OperatorInfo;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class CellIdentityLte {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string mcc;
  std::string mnc;
  int32_t ci = 0;
  int32_t pci = 0;
  int32_t tac = 0;
  int32_t earfcn = 0;
  ::aidl::android::hardware::radio::network::OperatorInfo operatorNames;
  int32_t bandwidth = 0;
  std::vector<std::string> additionalPlmns;
  std::optional<::aidl::android::hardware::radio::network::ClosedSubscriberGroupInfo> csgInfo;
  std::vector<::aidl::android::hardware::radio::network::EutranBands> bands;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellIdentityLte& _rhs) const {
    return std::tie(mcc, mnc, ci, pci, tac, earfcn, operatorNames, bandwidth, additionalPlmns, csgInfo, bands) == std::tie(_rhs.mcc, _rhs.mnc, _rhs.ci, _rhs.pci, _rhs.tac, _rhs.earfcn, _rhs.operatorNames, _rhs.bandwidth, _rhs.additionalPlmns, _rhs.csgInfo, _rhs.bands);
  }
  inline bool operator<(const CellIdentityLte& _rhs) const {
    return std::tie(mcc, mnc, ci, pci, tac, earfcn, operatorNames, bandwidth, additionalPlmns, csgInfo, bands) < std::tie(_rhs.mcc, _rhs.mnc, _rhs.ci, _rhs.pci, _rhs.tac, _rhs.earfcn, _rhs.operatorNames, _rhs.bandwidth, _rhs.additionalPlmns, _rhs.csgInfo, _rhs.bands);
  }
  inline bool operator!=(const CellIdentityLte& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellIdentityLte& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellIdentityLte& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellIdentityLte& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellIdentityLte{";
    _aidl_os << "mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << ", ci: " << ::android::internal::ToString(ci);
    _aidl_os << ", pci: " << ::android::internal::ToString(pci);
    _aidl_os << ", tac: " << ::android::internal::ToString(tac);
    _aidl_os << ", earfcn: " << ::android::internal::ToString(earfcn);
    _aidl_os << ", operatorNames: " << ::android::internal::ToString(operatorNames);
    _aidl_os << ", bandwidth: " << ::android::internal::ToString(bandwidth);
    _aidl_os << ", additionalPlmns: " << ::android::internal::ToString(additionalPlmns);
    _aidl_os << ", csgInfo: " << ::android::internal::ToString(csgInfo);
    _aidl_os << ", bands: " << ::android::internal::ToString(bands);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
