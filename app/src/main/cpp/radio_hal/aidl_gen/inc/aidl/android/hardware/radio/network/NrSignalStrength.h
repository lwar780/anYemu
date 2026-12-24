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
#include <aidl/android/hardware/radio/RadioConst.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio {
class RadioConst;
}  // namespace aidl::android::hardware::radio
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class NrSignalStrength {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t ssRsrp = 0;
  int32_t ssRsrq = 0;
  int32_t ssSinr = 0;
  int32_t csiRsrp = 0;
  int32_t csiRsrq = 0;
  int32_t csiSinr = 0;
  int32_t csiCqiTableIndex = 0;
  std::vector<uint8_t> csiCqiReport;
  int32_t timingAdvance = 2147483647;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const NrSignalStrength& _rhs) const {
    return std::tie(ssRsrp, ssRsrq, ssSinr, csiRsrp, csiRsrq, csiSinr, csiCqiTableIndex, csiCqiReport, timingAdvance) == std::tie(_rhs.ssRsrp, _rhs.ssRsrq, _rhs.ssSinr, _rhs.csiRsrp, _rhs.csiRsrq, _rhs.csiSinr, _rhs.csiCqiTableIndex, _rhs.csiCqiReport, _rhs.timingAdvance);
  }
  inline bool operator<(const NrSignalStrength& _rhs) const {
    return std::tie(ssRsrp, ssRsrq, ssSinr, csiRsrp, csiRsrq, csiSinr, csiCqiTableIndex, csiCqiReport, timingAdvance) < std::tie(_rhs.ssRsrp, _rhs.ssRsrq, _rhs.ssSinr, _rhs.csiRsrp, _rhs.csiRsrq, _rhs.csiSinr, _rhs.csiCqiTableIndex, _rhs.csiCqiReport, _rhs.timingAdvance);
  }
  inline bool operator!=(const NrSignalStrength& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const NrSignalStrength& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const NrSignalStrength& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const NrSignalStrength& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "NrSignalStrength{";
    _aidl_os << "ssRsrp: " << ::android::internal::ToString(ssRsrp);
    _aidl_os << ", ssRsrq: " << ::android::internal::ToString(ssRsrq);
    _aidl_os << ", ssSinr: " << ::android::internal::ToString(ssSinr);
    _aidl_os << ", csiRsrp: " << ::android::internal::ToString(csiRsrp);
    _aidl_os << ", csiRsrq: " << ::android::internal::ToString(csiRsrq);
    _aidl_os << ", csiSinr: " << ::android::internal::ToString(csiSinr);
    _aidl_os << ", csiCqiTableIndex: " << ::android::internal::ToString(csiCqiTableIndex);
    _aidl_os << ", csiCqiReport: " << ::android::internal::ToString(csiCqiReport);
    _aidl_os << ", timingAdvance: " << ::android::internal::ToString(timingAdvance);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
