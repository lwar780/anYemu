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
#include <aidl/android/hardware/radio/network/AccessTechnologySpecificInfo.h>
#include <aidl/android/hardware/radio/network/CellIdentity.h>
#include <aidl/android/hardware/radio/network/RegState.h>
#include <aidl/android/hardware/radio/network/RegistrationFailCause.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class RegStateResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::network::RegState regState = ::aidl::android::hardware::radio::network::RegState::NOT_REG_MT_NOT_SEARCHING_OP;
  ::aidl::android::hardware::radio::RadioTechnology rat = ::aidl::android::hardware::radio::RadioTechnology::UNKNOWN;
  ::aidl::android::hardware::radio::network::RegistrationFailCause reasonForDenial = ::aidl::android::hardware::radio::network::RegistrationFailCause::NONE;
  ::aidl::android::hardware::radio::network::CellIdentity cellIdentity;
  std::string registeredPlmn;
  ::aidl::android::hardware::radio::network::AccessTechnologySpecificInfo accessTechnologySpecificInfo;

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const RegStateResult& _rhs) const {
    return std::tie(regState, rat, reasonForDenial, cellIdentity, registeredPlmn, accessTechnologySpecificInfo) == std::tie(_rhs.regState, _rhs.rat, _rhs.reasonForDenial, _rhs.cellIdentity, _rhs.registeredPlmn, _rhs.accessTechnologySpecificInfo);
  }
  inline bool operator<(const RegStateResult& _rhs) const {
    return std::tie(regState, rat, reasonForDenial, cellIdentity, registeredPlmn, accessTechnologySpecificInfo) < std::tie(_rhs.regState, _rhs.rat, _rhs.reasonForDenial, _rhs.cellIdentity, _rhs.registeredPlmn, _rhs.accessTechnologySpecificInfo);
  }
  inline bool operator!=(const RegStateResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const RegStateResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const RegStateResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const RegStateResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "RegStateResult{";
    _aidl_os << "regState: " << ::android::internal::ToString(regState);
    _aidl_os << ", rat: " << ::android::internal::ToString(rat);
    _aidl_os << ", reasonForDenial: " << ::android::internal::ToString(reasonForDenial);
    _aidl_os << ", cellIdentity: " << ::android::internal::ToString(cellIdentity);
    _aidl_os << ", registeredPlmn: " << ::android::internal::ToString(registeredPlmn);
    _aidl_os << ", accessTechnologySpecificInfo: " << ::android::internal::ToString(accessTechnologySpecificInfo);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
