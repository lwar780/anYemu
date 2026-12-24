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
#include <aidl/android/hardware/radio/config/MultipleEnabledProfilesMode.h>
#include <aidl/android/hardware/radio/config/SlotPortMapping.h>
#include <aidl/android/hardware/radio/sim/AppStatus.h>
#include <aidl/android/hardware/radio/sim/PinState.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl::android::hardware::radio::config {
class SlotPortMapping;
}  // namespace aidl::android::hardware::radio::config
namespace aidl::android::hardware::radio::sim {
class AppStatus;
}  // namespace aidl::android::hardware::radio::sim
namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace sim {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
class CardStatus {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  int32_t cardState = 0;
  ::aidl::android::hardware::radio::sim::PinState universalPinState = ::aidl::android::hardware::radio::sim::PinState::UNKNOWN;
  int32_t gsmUmtsSubscriptionAppIndex = 0;
  int32_t __attribute__((deprecated("Legacy CDMA is unsupported."))) cdmaSubscriptionAppIndex = 0;
  int32_t imsSubscriptionAppIndex = 0;
  std::vector<::aidl::android::hardware::radio::sim::AppStatus> applications;
  std::string atr;
  std::string iccid;
  std::string eid;
  ::aidl::android::hardware::radio::config::SlotPortMapping slotMap;
  ::aidl::android::hardware::radio::config::MultipleEnabledProfilesMode supportedMepMode = ::aidl::android::hardware::radio::config::MultipleEnabledProfilesMode::NONE;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const CardStatus& _rhs) const {
    return std::tie(cardState, universalPinState, gsmUmtsSubscriptionAppIndex, cdmaSubscriptionAppIndex, imsSubscriptionAppIndex, applications, atr, iccid, eid, slotMap, supportedMepMode) == std::tie(_rhs.cardState, _rhs.universalPinState, _rhs.gsmUmtsSubscriptionAppIndex, _rhs.cdmaSubscriptionAppIndex, _rhs.imsSubscriptionAppIndex, _rhs.applications, _rhs.atr, _rhs.iccid, _rhs.eid, _rhs.slotMap, _rhs.supportedMepMode);
  }
  inline bool operator<(const CardStatus& _rhs) const {
    return std::tie(cardState, universalPinState, gsmUmtsSubscriptionAppIndex, cdmaSubscriptionAppIndex, imsSubscriptionAppIndex, applications, atr, iccid, eid, slotMap, supportedMepMode) < std::tie(_rhs.cardState, _rhs.universalPinState, _rhs.gsmUmtsSubscriptionAppIndex, _rhs.cdmaSubscriptionAppIndex, _rhs.imsSubscriptionAppIndex, _rhs.applications, _rhs.atr, _rhs.iccid, _rhs.eid, _rhs.slotMap, _rhs.supportedMepMode);
  }
  inline bool operator!=(const CardStatus& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const CardStatus& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const CardStatus& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const CardStatus& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  enum : int32_t { STATE_ABSENT = 0 };
  enum : int32_t { STATE_PRESENT = 1 };
  enum : int32_t { STATE_ERROR = 2 };
  enum : int32_t { STATE_RESTRICTED = 3 };
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "CardStatus{";
    _aidl_os << "cardState: " << ::android::internal::ToString(cardState);
    _aidl_os << ", universalPinState: " << ::android::internal::ToString(universalPinState);
    _aidl_os << ", gsmUmtsSubscriptionAppIndex: " << ::android::internal::ToString(gsmUmtsSubscriptionAppIndex);
    _aidl_os << ", cdmaSubscriptionAppIndex: " << ::android::internal::ToString(cdmaSubscriptionAppIndex);
    _aidl_os << ", imsSubscriptionAppIndex: " << ::android::internal::ToString(imsSubscriptionAppIndex);
    _aidl_os << ", applications: " << ::android::internal::ToString(applications);
    _aidl_os << ", atr: " << ::android::internal::ToString(atr);
    _aidl_os << ", iccid: " << ::android::internal::ToString(iccid);
    _aidl_os << ", eid: " << ::android::internal::ToString(eid);
    _aidl_os << ", slotMap: " << ::android::internal::ToString(slotMap);
    _aidl_os << ", supportedMepMode: " << ::android::internal::ToString(supportedMepMode);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
#pragma clang diagnostic pop
}  // namespace sim
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
