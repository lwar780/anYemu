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
class CellIdentityGsm {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string mcc;
  std::string mnc;
  int32_t lac = 0;
  int32_t cid = 0;
  int32_t arfcn = 0;
  int8_t bsic = 0;
  ::aidl::android::hardware::radio::network::OperatorInfo operatorNames;
  std::vector<std::string> additionalPlmns;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CellIdentityGsm& _rhs) const {
    return std::tie(mcc, mnc, lac, cid, arfcn, bsic, operatorNames, additionalPlmns) == std::tie(_rhs.mcc, _rhs.mnc, _rhs.lac, _rhs.cid, _rhs.arfcn, _rhs.bsic, _rhs.operatorNames, _rhs.additionalPlmns);
  }
  inline bool operator<(const CellIdentityGsm& _rhs) const {
    return std::tie(mcc, mnc, lac, cid, arfcn, bsic, operatorNames, additionalPlmns) < std::tie(_rhs.mcc, _rhs.mnc, _rhs.lac, _rhs.cid, _rhs.arfcn, _rhs.bsic, _rhs.operatorNames, _rhs.additionalPlmns);
  }
  inline bool operator!=(const CellIdentityGsm& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CellIdentityGsm& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CellIdentityGsm& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CellIdentityGsm& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CellIdentityGsm{";
    _aidl_os << "mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << ", lac: " << ::android::internal::ToString(lac);
    _aidl_os << ", cid: " << ::android::internal::ToString(cid);
    _aidl_os << ", arfcn: " << ::android::internal::ToString(arfcn);
    _aidl_os << ", bsic: " << ::android::internal::ToString(bsic);
    _aidl_os << ", operatorNames: " << ::android::internal::ToString(operatorNames);
    _aidl_os << ", additionalPlmns: " << ::android::internal::ToString(additionalPlmns);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
