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
#include <aidl/android/hardware/radio/network/Domain.h>
#include <aidl/android/hardware/radio/network/RegState.h>
#ifdef BINDER_STABILITY_SUPPORT
#include <android/binder_stability.h>
#endif  // BINDER_STABILITY_SUPPORT

namespace aidl {
namespace android {
namespace hardware {
namespace radio {
namespace network {
class EmergencyRegResult {
public:
  typedef std::false_type fixed_size;
  static const char* descriptor;

  ::aidl::android::hardware::radio::AccessNetwork accessNetwork = ::aidl::android::hardware::radio::AccessNetwork::UNKNOWN;
  ::aidl::android::hardware::radio::network::RegState regState = ::aidl::android::hardware::radio::network::RegState::NOT_REG_MT_NOT_SEARCHING_OP;
  ::aidl::android::hardware::radio::network::Domain emcDomain = ::aidl::android::hardware::radio::network::Domain::INVALID;
  bool isVopsSupported = false;
  bool isEmcBearerSupported = false;
  int8_t nwProvidedEmc = 0;
  int8_t nwProvidedEmf = 0;
  std::string mcc = "";
  std::string mnc = "";

  binder_status_t readFromParcel(const AParcel* parcel);
  binder_status_t writeToParcel(AParcel* parcel) const;

  inline bool operator==(const EmergencyRegResult& _rhs) const {
    return std::tie(accessNetwork, regState, emcDomain, isVopsSupported, isEmcBearerSupported, nwProvidedEmc, nwProvidedEmf, mcc, mnc) == std::tie(_rhs.accessNetwork, _rhs.regState, _rhs.emcDomain, _rhs.isVopsSupported, _rhs.isEmcBearerSupported, _rhs.nwProvidedEmc, _rhs.nwProvidedEmf, _rhs.mcc, _rhs.mnc);
  }
  inline bool operator<(const EmergencyRegResult& _rhs) const {
    return std::tie(accessNetwork, regState, emcDomain, isVopsSupported, isEmcBearerSupported, nwProvidedEmc, nwProvidedEmf, mcc, mnc) < std::tie(_rhs.accessNetwork, _rhs.regState, _rhs.emcDomain, _rhs.isVopsSupported, _rhs.isEmcBearerSupported, _rhs.nwProvidedEmc, _rhs.nwProvidedEmf, _rhs.mcc, _rhs.mnc);
  }
  inline bool operator!=(const EmergencyRegResult& _rhs) const {
    return !(*this == _rhs);
  }
  inline bool operator>(const EmergencyRegResult& _rhs) const {
    return _rhs < *this;
  }
  inline bool operator>=(const EmergencyRegResult& _rhs) const {
    return !(*this < _rhs);
  }
  inline bool operator<=(const EmergencyRegResult& _rhs) const {
    return !(_rhs < *this);
  }

  static const ::ndk::parcelable_stability_t _aidl_stability = ::ndk::STABILITY_VINTF;
  inline std::string toString() const {
    std::ostringstream _aidl_os;
    _aidl_os << "EmergencyRegResult{";
    _aidl_os << "accessNetwork: " << ::android::internal::ToString(accessNetwork);
    _aidl_os << ", regState: " << ::android::internal::ToString(regState);
    _aidl_os << ", emcDomain: " << ::android::internal::ToString(emcDomain);
    _aidl_os << ", isVopsSupported: " << ::android::internal::ToString(isVopsSupported);
    _aidl_os << ", isEmcBearerSupported: " << ::android::internal::ToString(isEmcBearerSupported);
    _aidl_os << ", nwProvidedEmc: " << ::android::internal::ToString(nwProvidedEmc);
    _aidl_os << ", nwProvidedEmf: " << ::android::internal::ToString(nwProvidedEmf);
    _aidl_os << ", mcc: " << ::android::internal::ToString(mcc);
    _aidl_os << ", mnc: " << ::android::internal::ToString(mnc);
    _aidl_os << "}";
    return _aidl_os.str();
  }
};
}  // namespace network
}  // namespace radio
}  // namespace hardware
}  // namespace android
}  // namespace aidl
