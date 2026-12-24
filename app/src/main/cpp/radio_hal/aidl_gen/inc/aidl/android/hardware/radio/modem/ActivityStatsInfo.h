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
#include <aidl/android/hardware/radio/modem/ActivityStatsTechSpecificInfo.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::modem {
class ActivityStatsTechSpecificInfo;
}  // namespace aidl::android::hardware::radio::modem
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace modem {
class ActivityStatsInfo {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t sleepModeTimeMs = 0;
  int32_t idleModeTimeMs = 0;
  std::vector<::aidl::android::hardware::radio::modem::ActivityStatsTechSpecificInfo> techSpecificInfo;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const ActivityStatsInfo& _rhs) const {
    return std::tie(sleepModeTimeMs, idleModeTimeMs, techSpecificInfo) == std::tie(_rhs.sleepModeTimeMs, _rhs.idleModeTimeMs, _rhs.techSpecificInfo);
  }
  inline bool operator<(const ActivityStatsInfo& _rhs) const {
    return std::tie(sleepModeTimeMs, idleModeTimeMs, techSpecificInfo) < std::tie(_rhs.sleepModeTimeMs, _rhs.idleModeTimeMs, _rhs.techSpecificInfo);
  }
  inline bool operator!=(const ActivityStatsInfo& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const ActivityStatsInfo& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const ActivityStatsInfo& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const ActivityStatsInfo& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "ActivityStatsInfo{";
    _aidl_os << "sleepModeTimeMs: " << ::android::internal::ToString(sleepModeTimeMs);
    _aidl_os << ", idleModeTimeMs: " << ::android::internal::ToString(idleModeTimeMs);
    _aidl_os << ", techSpecificInfo: " << ::android::internal::ToString(techSpecificInfo);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace modem
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
