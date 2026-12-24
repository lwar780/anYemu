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
#include <aidl/android/hardware/radio/RadioTechnology.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace modem {
class HardwareConfigModem {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t rilModel = 0;
  ::aidl::android::hardware::radio::RadioTechnology rat = ::aidl::android::hardware::radio::RadioTechnology::UNKNOWN;
  int32_t maxVoiceCalls = 0;
  int32_t maxDataCalls = 0;
  int32_t maxStandby = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const HardwareConfigModem& _rhs) const {
    return std::tie(rilModel, rat, maxVoiceCalls, maxDataCalls, maxStandby) == std::tie(_rhs.rilModel, _rhs.rat, _rhs.maxVoiceCalls, _rhs.maxDataCalls, _rhs.maxStandby);
  }
  inline bool operator<(const HardwareConfigModem& _rhs) const {
    return std::tie(rilModel, rat, maxVoiceCalls, maxDataCalls, maxStandby) < std::tie(_rhs.rilModel, _rhs.rat, _rhs.maxVoiceCalls, _rhs.maxDataCalls, _rhs.maxStandby);
  }
  inline bool operator!=(const HardwareConfigModem& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const HardwareConfigModem& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const HardwareConfigModem& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const HardwareConfigModem& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "HardwareConfigModem{";
    _aidl_os << "rilModel: " << ::android::internal::ToString(rilModel);
    _aidl_os << ", rat: " << ::android::internal::ToString(rat);
    _aidl_os << ", maxVoiceCalls: " << ::android::internal::ToString(maxVoiceCalls);
    _aidl_os << ", maxDataCalls: " << ::android::internal::ToString(maxDataCalls);
    _aidl_os << ", maxStandby: " << ::android::internal::ToString(maxStandby);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace modem
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
