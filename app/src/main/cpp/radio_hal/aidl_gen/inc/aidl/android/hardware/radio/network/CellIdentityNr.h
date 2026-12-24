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
#include <aidl/android/hardware/radio/network/NgranBands.h>
#include <aidl/android/hardware/radio/network/OperatorInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::network {
class OperatorInfo;
}  // namespace aidl::android::hardware::radio::network
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class CellIdentityNr {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string mcc;
  std::string mnc;
  int64_t nci = 0L;
  int32_t pci = 0;
  int32_t tac = 0;
  int32_t nrarfcn = 0;
  ::aidl::android::hardware::radio::network::OperatorInfo operatorNames;
  std::vector<std::string> additionalPlmns;
  std::vector<::aidl::android::hardware::radio::network::NgranBands> bands;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellIdentityNr& _rhs) const {
    return std::tie(mcc, mnc, nci, pci, tac, nrarfcn, operatorNames, additionalPlmns, bands) == std::tie(_rhs.mcc, _rhs.mnc, _rhs.nci, _rhs.pci, _rhs.tac, _rhs.nrarfcn, _rhs.operatorNames, _rhs.additionalPlmns, _rhs.bands);
  }
  inline bool operator<(const CellIdentityNr& _rhs) const {
    return std::tie(mcc, mnc, nci, pci, tac, nrarfcn, operatorNames, additionalPlmns, bands) < std::tie(_rhs.mcc, _rhs.mnc, _rhs.nci, _rhs.pci, _rhs.tac, _rhs.nrarfcn, _rhs.operatorNames, _rhs.additionalPlmns, _rhs.bands);
  }
  inline bool operator!=(const CellIdentityNr& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellIdentityNr& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellIdentityNr& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellIdentityNr& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellIdentityNr{";
    _aidl_os << "mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << ", nci: " << ::android::internal::ToString(nci);
    _aidl_os << ", pci: " << ::android::internal::ToString(pci);
    _aidl_os << ", tac: " << ::android::internal::ToString(tac);
    _aidl_os << ", nrarfcn: " << ::android::internal::ToString(nrarfcn);
    _aidl_os << ", operatorNames: " << ::android::internal::ToString(operatorNames);
    _aidl_os << ", additionalPlmns: " << ::android::internal::ToString(additionalPlmns);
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
