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
#include <aidl/android/hardware/radio/sim/Plmn.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::sim {
class Plmn;
}  // namespace aidl::android::hardware::radio::sim
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace sim {
class CarrierInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  std::string mcc;
  std::string mnc;
  std::optional<std::string> spn;
  std::optional<std::string> gid1;
  std::optional<std::string> gid2;
  std::optional<std::string> imsiPrefix;
  std::optional<std::vector<std::optional<::aidl::android::hardware::radio::sim::Plmn>>> ehplmn;
  std::optional<std::string> iccid;
  std::optional<std::string> impi;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CarrierInfo& _rhs) const {
    return std::tie(mcc, mnc, spn, gid1, gid2, imsiPrefix, ehplmn, iccid, impi) == std::tie(_rhs.mcc, _rhs.mnc, _rhs.spn, _rhs.gid1, _rhs.gid2, _rhs.imsiPrefix, _rhs.ehplmn, _rhs.iccid, _rhs.impi);
  }
  inline bool operator<(const CarrierInfo& _rhs) const {
    return std::tie(mcc, mnc, spn, gid1, gid2, imsiPrefix, ehplmn, iccid, impi) < std::tie(_rhs.mcc, _rhs.mnc, _rhs.spn, _rhs.gid1, _rhs.gid2, _rhs.imsiPrefix, _rhs.ehplmn, _rhs.iccid, _rhs.impi);
  }
  inline bool operator!=(const CarrierInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CarrierInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CarrierInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CarrierInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CarrierInfo{";
    _aidl_os << "mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << ", spn: " << ::android::internal::ToString(spn);
    _aidl_os << ", gid1: " << ::android::internal::ToString(gid1);
    _aidl_os << ", gid2: " << ::android::internal::ToString(gid2);
    _aidl_os << ", imsiPrefix: " << ::android::internal::ToString(imsiPrefix);
    _aidl_os << ", ehplmn: " << ::android::internal::ToString(ehplmn);
    _aidl_os << ", iccid: " << ::android::internal::ToString(iccid);
    _aidl_os << ", impi: " << ::android::internal::ToString(impi);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
