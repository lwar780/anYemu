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
#include <aidl/android/hardware/radio/AccessNetwork.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class SignalThresholdInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t signalMeasurement = 0;
  int32_t hysteresisMs = 0;
  int32_t hysteresisDb = 0;
  std::vector<int32_t> thresholds;
  bool isEnabled = false;
  ::aidl::android::hardware::radio::AccessNetwork ran = ::aidl::android::hardware::radio::AccessNetwork::UNKNOWN;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SignalThresholdInfo& _rhs) const {
    return std::tie(signalMeasurement, hysteresisMs, hysteresisDb, thresholds, isEnabled, ran) == std::tie(_rhs.signalMeasurement, _rhs.hysteresisMs, _rhs.hysteresisDb, _rhs.thresholds, _rhs.isEnabled, _rhs.ran);
  }
  inline bool operator<(const SignalThresholdInfo& _rhs) const {
    return std::tie(signalMeasurement, hysteresisMs, hysteresisDb, thresholds, isEnabled, ran) < std::tie(_rhs.signalMeasurement, _rhs.hysteresisMs, _rhs.hysteresisDb, _rhs.thresholds, _rhs.isEnabled, _rhs.ran);
  }
  inline bool operator!=(const SignalThresholdInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SignalThresholdInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SignalThresholdInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SignalThresholdInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_RSSI = 1 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_RSCP = 2 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_RSRP = 3 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_RSRQ = 4 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_RSSNR = 5 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_SSRSRP = 6 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_SSRSRQ = 7 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_SSSINR = 8 };
  enum : int32_t { SIGNAL_MEASUREMENT_TYPE_ECNO = 9 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SignalThresholdInfo{";
    _aidl_os << "signalMeasurement: " << ::android::internal::ToString(signalMeasurement);
    _aidl_os << ", hysteresisMs: " << ::android::internal::ToString(hysteresisMs);
    _aidl_os << ", hysteresisDb: " << ::android::internal::ToString(hysteresisDb);
    _aidl_os << ", thresholds: " << ::android::internal::ToString(thresholds);
    _aidl_os << ", isEnabled: " << ::android::internal::ToString(isEnabled);
    _aidl_os << ", ran: " << ::android::internal::ToString(ran);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
