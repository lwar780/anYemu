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
namespace sim {
class SelectUiccSub {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t slot = 0;
  int32_t appIndex = 0;
  int32_t subType = 0;
  int32_t actStatus = 0;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const SelectUiccSub& _rhs) const {
    return std::tie(slot, appIndex, subType, actStatus) == std::tie(_rhs.slot, _rhs.appIndex, _rhs.subType, _rhs.actStatus);
  }
  inline bool operator<(const SelectUiccSub& _rhs) const {
    return std::tie(slot, appIndex, subType, actStatus) < std::tie(_rhs.slot, _rhs.appIndex, _rhs.subType, _rhs.actStatus);
  }
  inline bool operator!=(const SelectUiccSub& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const SelectUiccSub& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const SelectUiccSub& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const SelectUiccSub& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { SUBSCRIPTION_TYPE_1 = 0 };
  enum : int32_t { SUBSCRIPTION_TYPE_2 = 1 };
  enum : int32_t { SUBSCRIPTION_TYPE_3 = 2 };
  enum : int32_t { ACT_STATUS_DEACTIVATE = 0 };
  enum : int32_t { ACT_STATUS_ACTIVATE = 1 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "SelectUiccSub{";
    _aidl_os << "slot: " << ::android::internal::ToString(slot);
    _aidl_os << ", appIndex: " << ::android::internal::ToString(appIndex);
    _aidl_os << ", subType: " << ::android::internal::ToString(subType);
    _aidl_os << ", actStatus: " << ::android::internal::ToString(actStatus);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
