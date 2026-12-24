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
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class LteSignalStrength {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t signalStrength = 0;
  int32_t rsrp = 0;
  int32_t rsrq = 0;
  int32_t rssnr = 0;
  int32_t cqi = 0;
  int32_t timingAdvance = 0;
  int32_t cqiTableIndex = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const LteSignalStrength& _rhs) const {
    return std::tie(signalStrength, rsrp, rsrq, rssnr, cqi, timingAdvance, cqiTableIndex) == std::tie(_rhs.signalStrength, _rhs.rsrp, _rhs.rsrq, _rhs.rssnr, _rhs.cqi, _rhs.timingAdvance, _rhs.cqiTableIndex);
  }
  inline bool operator<(const LteSignalStrength& _rhs) const {
    return std::tie(signalStrength, rsrp, rsrq, rssnr, cqi, timingAdvance, cqiTableIndex) < std::tie(_rhs.signalStrength, _rhs.rsrp, _rhs.rsrq, _rhs.rssnr, _rhs.cqi, _rhs.timingAdvance, _rhs.cqiTableIndex);
  }
  inline bool operator!=(const LteSignalStrength& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const LteSignalStrength& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const LteSignalStrength& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const LteSignalStrength& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "LteSignalStrength{";
    _aidl_os << "signalStrength: " << ::android::internal::ToString(signalStrength);
    _aidl_os << ", rsrp: " << ::android::internal::ToString(rsrp);
    _aidl_os << ", rsrq: " << ::android::internal::ToString(rsrq);
    _aidl_os << ", rssnr: " << ::android::internal::ToString(rssnr);
    _aidl_os << ", cqi: " << ::android::internal::ToString(cqi);
    _aidl_os << ", timingAdvance: " << ::android::internal::ToString(timingAdvance);
    _aidl_os << ", cqiTableIndex: " << ::android::internal::ToString(cqiTableIndex);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
